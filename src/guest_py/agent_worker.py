# agent_worker.py - the part of a small coding agent that lives in the box
#
# It prepares a repository with a bug and a test. Then, again and again, it
# waits for the file /action to appear, reads from it which change the agent
# outside wants ("old text|new text"), makes that change, and reports what
# git says about it and whether the test passes now. It creates the file
# /result whenever it has finished and is waiting again.
#
# Nothing in it knows about the box. It talks to the agent through those
# two files only.

import os
import subprocess
import sys

GIT = ["/usr/bin/git", "-C", "/repo",
       "-c", "user.name=agent", "-c", "user.email=agent@box"]


def run(*command, **options):
    return subprocess.run(list(command), capture_output=True, text=True,
                          **options)


os.makedirs("/repo")
run("/usr/bin/git", "init", "-q", "/repo")
with open("/repo/calc.py", "w") as source:
    source.write("def add(a, b):\n    return a - b\n")
with open("/repo/test_calc.py", "w") as test:
    test.write("import calc\nassert calc.add(2, 3) == 5\n")
run(*GIT, "add", ".")
run(*GIT, "commit", "-qm", "a bug to fix")
print("  worker: the repository is ready", flush=True)

while True:
    open("/result", "w").close()
    while not os.path.exists("/action"):
        os.sched_yield()
    old, new = open("/action").read().split("|")
    os.remove("/action")

    text = open("/repo/calc.py").read()
    with open("/repo/calc.py", "w") as source:
        source.write(text.replace(old, new))

    changed = run(*GIT, "--no-pager", "diff", "--stat").stdout.splitlines()
    result = run(sys.executable, "test_calc.py", cwd="/repo")
    verdict = "passed" if result.returncode == 0 else "FAILED"
    print(f"  worker: '{old}' -> '{new}': git says{changed[-1].rstrip()};"
          f" the test {verdict}", flush=True)
