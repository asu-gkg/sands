# sands

给 AI agent 用的沙箱运行时。沙箱的全部状态（内存、文件、进程）是一份**存档**，
可以像 git 一样保存（commit）、恢复（checkout）、分叉（fork），每次不到 1 毫秒。

这是一个研究原型，还没有隔离保护，不要用来运行不可信的程序。

## 想法

agent 的大部分时间在等模型回答，这段时间沙箱开着却什么也不干。
在 sands 里，agent 拥有的不是一个沙箱进程，而是一份存档：

- 模型在想：agent 只是一份存档，不占进程。
- 模型回答到了：借一个进程，把存档换进来，执行一步，存回去，把进程让给下一个 agent。

所以少数几个进程可以轮流服务很多 agent。

## 怎么做到的

- 一个沙箱是一整块内存，放在固定地址上。里面的程序用的内存、文件系统、
  管道、进程和线程的状态全部在这块内存里，所以存下这块内存就存下了一切。
- 程序的系统调用被截获，由 sands 自己处理，不交给 Linux。
- 存档只保存上次存档之后改过的页。内容相同的页只存一份，所有存档共用。
- 每份存档有一棵索引树，恢复时只需换掉两份存档之间不同的页。

## 编译和测试

需要 x86-64、Linux 6.7 或更新的内核、gcc、make。不需要 root 权限。

```
make
build/maze            # 一个小例子：走迷宫，走错了就恢复到上一个存档
build/test_rollback   # 测试都是 build/test_*，成功时退出码为 0
```

部分测试要在沙箱里跑 Python，需要一个独立的 Python（例如 uv 安装的），
用环境变量指给它：

```
SANDS_PYTHON=/path/to/bin/python3.11 build/test_python_rollback
```

## 目录

| 目录 | 内容 |
|---|---|
| `src/inc/sands/` | 各模块的接口，从 `box.h` 看起 |
| `src/box/` | 沙箱：把下面各模块合在一起 |
| `src/memory/` | 那一整块内存，以及哪些页被改过 |
| `src/snap/` `src/store/` `src/shared/` | 存档、存页的仓库、多个进程共用的内存 |
| `src/thread/` `src/process/` | 沙箱里的线程和进程 |
| `src/syscall/` | 截获并处理系统调用 |
| `src/fs/` `src/pipe/` | 沙箱里的文件系统和管道 |
| `src/loader/` `src/import/` | 装入程序，把宿主机上的文件拷进沙箱 |
| `src/depot/` `src/remote/` | 通过网络在机器之间传存档 |
| `src/worker/` `src/channel/` | 在沙箱里运行 DeltaBox 论文的 worker |
| `src/apps/` | 例子和实验程序 |
| `src/tests/` | 测试 |
| `src/guest*/` | 测试用的、跑在沙箱里的小程序 |
| `tools/` | 实验用的脚本 |

## 实验

实验重放 DeltaBox 论文公开的 12 条 agent 轨迹。它们的代码和数据不在本仓库里：
需要把 DeltaBox 的开源代码放到 `refs/delta-box-ae`，并为每个任务准备一个目录，
里面有代码库 `repo/` 和轨迹 `schedule.txt`（由 `tools/deltabox/make_schedule.py`
从 DeltaBox 的轨迹文件生成）。

```
# 一个进程重放一条轨迹，报告每次存档和恢复的耗时
SANDS_PYTHON=... build/replay_deltabox refs/delta-box-ae/replay/guest 任务目录/repo 任务目录/schedule.txt

# 16 个进程服务 400 个 agent，按录制的时间等模型
SANDS_PYTHON=... build/serve_agents refs/delta-box-ae/replay/guest 400 16 任务目录...

# 对照组：每个 agent 一个容器
python3 tools/baseline/one_container_each.py PYTHON refs/delta-box-ae/replay/guest 任务目录 4 工作目录
```

目前的结果（AMD EPYC 7773X，Linux 6.12）：

- 12 个任务上，存档的中位耗时 0.45 到 1.2 毫秒，恢复 0.48 到 1.5 毫秒。
- 同一个任务：16 个进程服务 400 个 agent，一步平均多等不到 0.1 毫秒。
- 每多一个 agent 约占 5 MB 内存；每个 agent 一个容器时约 100 MB。

## 已知的限制

- 一个进程里只能有一个线程。
- 没有网络。
- fork 是靠存档模拟的：父子进程必须同时运行的情况不支持，遇到时会明确报错。
- 4 个任务里的 18 个 `run_tests` 动作因为缺少任务的运行环境而失败。
- 不同任务的 agent 之间切换很慢（约 65 毫秒，同一任务内约 1.5 毫秒）。
- 超过约 32 个进程后不再扩展，因为登记存档时有一把全局锁。
- 跨机器传存档只在小例子上验证过。

## 参考

设计上参考了 Shenango、Caladan、Junction（Adam Belay 等）、CHEX，
以及 DeltaBox（上海交通大学）。
