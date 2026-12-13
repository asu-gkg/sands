// sands 运行按钮：在 apps/ 和 tests/ 里每个 int main 旁边放一个绿色三角。
// 点击 = `make build/<名字>` 然后运行它；退出码为 0 显示绿勾，否则红叉。

const vscode = require('vscode');
const cp = require('child_process');
const path = require('path');

const HAS_MAIN = /^int main\s*\(/m;
const RUNNABLE_DIR = /\/(apps|tests)\/[^/]+\.c$/;

// 运行一条 shell 命令，把输出实时交给 onData，返回退出码
function sh(cmd, cwd, onData, token) {
	return new Promise((resolve) => {
		const p = cp.spawn('sh', ['-c', cmd + ' 2>&1'], { cwd });
		p.stdout.on('data', (d) => onData(d.toString()));
		p.on('close', (code) => resolve(code));
		token.onCancellationRequested(() => p.kill());
	});
}

function activate(ctx) {
	const ctrl = vscode.tests.createTestController('sands', 'sands');

	// 文件里有 main 就登记一个条目，位置在 main 那一行
	function scan(doc) {
		if (!RUNNABLE_DIR.test(doc.uri.path))
			return;
		const id = doc.uri.toString();
		const m = HAS_MAIN.exec(doc.getText());
		ctrl.items.delete(id);
		if (!m)
			return;
		const name = path.basename(doc.uri.fsPath, '.c');
		const item = ctrl.createTestItem(id, name, doc.uri);
		const pos = doc.positionAt(m.index);
		item.range = new vscode.Range(pos, pos);
		ctrl.items.add(item);
	}

	async function run(req, token) {
		const r = ctrl.createTestRun(req);
		const items = req.include || [];
		for (const item of items) {
			const root = vscode.workspace.getWorkspaceFolder(item.uri);
			const bin = `build/${item.label}`;
			const out = (s) => r.appendOutput(s.replace(/\r?\n/g, '\r\n'));
			r.started(item);
			const code = await sh(`make -s ${bin} && ./${bin}`,
					      root.uri.fsPath, out, token);
			if (code === 0)
				r.passed(item);
			else
				r.failed(item, new vscode.TestMessage(`退出码 ${code}`));
		}
		r.end();
	}

	// 调试：复用 .vscode/launch.json 里同名的配置思路，直接启动 lldb
	async function debug(req) {
		for (const item of req.include || []) {
			const root = vscode.workspace.getWorkspaceFolder(item.uri);
			await vscode.debug.startDebugging(root, {
				name: item.label, type: 'lldb', request: 'launch',
				program: `\${workspaceFolder}/build/${item.label}`,
				cwd: '${workspaceFolder}', preLaunchTask: 'build',
			});
		}
	}

	const Kind = vscode.TestRunProfileKind;
	ctrl.createRunProfile('运行', Kind.Run, run, true);
	ctrl.createRunProfile('调试', Kind.Debug, debug, true);

	vscode.workspace.textDocuments.forEach(scan);
	ctx.subscriptions.push(ctrl,
		vscode.workspace.onDidOpenTextDocument(scan),
		vscode.workspace.onDidChangeTextDocument((e) => scan(e.document)));
}

module.exports = { activate, deactivate() {} };
