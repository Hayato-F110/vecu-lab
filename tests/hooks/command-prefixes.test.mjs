// 前置き（timeout・nohup・sudo・nice など）やほかのシェルを通した書き方を、前置きのない書き方と同じに扱うか。
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { mkdtempSync, writeFileSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { findCommitRisk } from "../../.claude/hooks/guard-commit.mjs";
import { findDestructive } from "../../.claude/hooks/guard-delete.mjs";
import { findDrivePathRisk, findInlineBackslashRisk } from "../../.claude/hooks/guard-inline-backslash.mjs";
import { findCheckPipe, findEndlessWait, findLongForeground } from "../../.claude/hooks/guard-long-foreground.mjs";
import { isPrCreate, isPrPlaceUnknown, prFolder, prPlace } from "../../.claude/hooks/pr-command.mjs";
import { prBodyOf } from "../../.claude/hooks/review-before-pr.mjs";

const hookPath = (name) => fileURLToPath(new URL(`../../.claude/hooks/${name}.mjs`, import.meta.url));
const REVIEW = hookPath("review-before-pr");
const runLong = (command) => {
  const input = JSON.stringify({ tool_name: "Bash", tool_input: { command } });
  return spawnSync(process.execPath, [hookPath("guard-long-foreground")], { input, encoding: "utf8" });
};

for (const command of [
  "timeout 60 gh pr create --title x",
  "timeout -k 5 60 gh pr create --title x",
  "nohup gh pr create --title x",
  "/usr/bin/timeout 60 gh pr create --title x",
  "gh -R o/r pr create --title x",
  "gh --repo o/r pr create --title x",
  "gh --repo=o/r pr create --title x",
  "bash -c 'gh pr create --title x'",
  "gh pr new --title x",
  "gh pr -R o/r create --title x",
  "GH_PROMPT_DISABLED=1 gh pr create --title x",
  "git push && gh pr create --title x",
]) {
  test(`PR の作成とみなす：${command}`, () => assert.equal(isPrCreate(command), true));
}

for (const command of [
  "gh pr view 1",
  "gh -R o/r pr view 1",
  "timeout 60 gh pr checks 1",
  "echo gh pr create",
  "grep -rn 'gh pr create' docs",
  "git commit -m 'gh pr create の説明'",
  "cat > a.md <<'E'\ngh pr create\nE",
]) {
  test(`PR の作成とみなさない：${command.replace(/\n/g, "⏎")}`, () => assert.equal(isPrCreate(command, "Bash"), false));
}

test("ほかのシェルに渡した作成でも、場所とブランチを読む", () => {
  const found = prPlace("bash -c 'cd C:/work/b && gh pr create --head feature/x'", "C:/work/a", "Bash");
  assert.deepEqual(found, { dir: "c:/work/b", head: "feature/x" });
});

for (const command of [
  "timeout 900 uv run pytest",
  "nohup uv run pytest",
  "sudo docker compose build",
  "nice -n 5 make",
  "sudo -u me timeout 900 ctest",
  "timeout -k 5 -s KILL 900 make",
]) {
  test(`長い処理とみなす：${command}`, () => assert.notEqual(findLongForeground(command, undefined), null));
}
test("前置きの付いた検査も、パイプにつながせない", () =>
  assert.notEqual(findCheckPipe("timeout 900 uv run pytest | tail -3"), null));

for (const command of ["timeout 5 ls", "nohup node server.mjs", "echo timeout 900 uv run pytest", "git commit -m 'nohup uv run pytest'"]) {
  test(`長い処理とみなさない：${command}`, () => assert.equal(findLongForeground(command, undefined), null));
}

for (const shell of ["ksh", "mksh", "csh", "tcsh", "fish"]) {
  test(`終わらない待ちを、${shell} -c に渡しても止める`, () => {
    assert.equal(findEndlessWait(`${shell} -c 'while true; do sleep 5; done'`, "Bash"), true);
    assert.equal(findEndlessWait(`timeout 60 ${shell} -c 'while true; do sleep 5; done'`, "Bash"), false);
  });
}

for (const command of ["sudo python /c/a/b.py", "nice -n 5 node /c/a/b.mjs", "sudo -u me uv run /c/a", "nice uv run /c/a"]) {
  test(`Windows のプログラムとみなす：${command}`, () => assert.notEqual(findDrivePathRisk(command), null));
}
for (const command of ["sudo ls /c/a", "nice cat /c/a", "sudo python C:/a/b.py"]) {
  test(`止めない：${command}`, () => assert.equal(findDrivePathRisk(command), null));
}

test("xargs を通したコミットも見る", () => {
  assert.notEqual(findCommitRisk("git diff --name-only | xargs git add -A", "Bash"), null);
  assert.notEqual(findCommitRisk("uv run pytest; echo m | xargs git commit -m", "Bash"), null);
  assert.equal(findCommitRisk("git ls-files | xargs -n1 git status", "Bash"), null);
});

test("前置きの付いたインラインのコードも、バックスラッシュを見る", () => {
  assert.notEqual(findInlineBackslashRisk(String.raw`timeout 60 python -c "import re; re.sub(r'\d', '', s)"`), null);
  assert.notEqual(findInlineBackslashRisk(String.raw`sudo node -e "/\s/.test(x)"`), null);
  assert.equal(findInlineBackslashRisk(String.raw`timeout 60 python a.py "\d"`), null);
});

test("ほかのシェルに渡した作成でも、説明のファイルを読む", () => {
  const command = "bash -c 'cd C:/work/b && timeout 60 gh -R o/r pr create --body-file=tmp/a.md'";
  assert.equal(prBodyOf(command, prFolder(command, "C:/work/a", "Bash"), (f) => f, "Bash"), "C:/work/b/tmp/a.md");
});

for (const command of [
  'cd "$(git rev-parse --show-toplevel)" && gh pr create --title x',
  "cd $WORK && gh pr create --title x",
  "gh pr create --head `git branch --show-current`",
  "cd - && gh pr create --title x",
]) {
  test(`場所かブランチが分からない作成は、通さずに止める：${command}`, () => {
    assert.equal(isPrPlaceUnknown(command, "Bash"), true);
    const body = path.join(mkdtempSync(path.join(tmpdir(), "pr-")), "body.md");
    writeFileSync(body, "Jira の課題：[DTE-1]\n");
    const input = JSON.stringify({ tool_name: "Bash", tool_input: { command: `${command} --body-file '${body}'` } });
    const { status, stderr } = spawnSync(process.execPath, [REVIEW], { input, encoding: "utf8" });
    assert.equal(status, 2);
    assert.match(stderr, /実行するまで分からない/);
  });
}
test("場所もブランチも書いてあれば、分からないとみなさない", () => {
  assert.equal(isPrPlaceUnknown("cd C:/w/b && gh pr create --head feature/x --title \"$TITLE\"", "Bash"), false);
});

test("env -C・sudo -D の場所で、PR を確かめる", () => {
  assert.equal(prPlace("env -C C:/w/b gh pr create", "C:/w/a", "Bash").dir, "c:/w/b");
  assert.equal(prPlace("sudo --chdir=../b gh pr create", "C:/w/a", "Bash").dir, "c:/w/b");
});

test("timeout の付いた docker compose up は、終わらないものとみなさず、裏へ回す", () => {
  const { status, stdout } = runLong("timeout 60 docker compose up");
  assert.equal(status, 0);
  assert.equal(JSON.parse(stdout).hookSpecificOutput.updatedInput.run_in_background, true);
  assert.equal(runLong("sudo docker compose up").status, 2);
});

test("最後に & の付いた長い処理は、終わる前に通知が来るので止める", () => {
  assert.equal(runLong("nohup uv run pytest > tmp/a.txt 2>&1 &").status, 2);
  assert.equal(runLong("uv run pytest > tmp/a.txt 2>&1").status, 0);
});

test("command・xargs・sudo の指定を飛ばし、動く命令を見る", () => {
  assert.notEqual(findDrivePathRisk("command -p python /c/a/b.py"), null);
  assert.notEqual(findDestructive("command -p rm -rf x", "Bash"), null);
  assert.notEqual(findDestructive("ls | xargs --max-args 1 rm", "Bash"), null);
  assert.notEqual(findDestructive("sudo -T 5 rm -rf x", "Bash"), null);
  assert.equal(findDestructive("command -v rm", "Bash"), null);
  assert.equal(findLongForeground("command -v pytest", undefined), null);
  assert.notEqual(findInlineBackslashRisk(String.raw`sudo -H python -c "re.sub('\d')"`), null);
  assert.notEqual(findInlineBackslashRisk(String.raw`Python.exe -c "re.sub('\d')"`), null);
});

test("前置きの指定が長く続いても、遅くならない", () => {
  const started = performance.now();
  findLongForeground(`nice ${"-n 5 ".repeat(2000)}ls; ${"nice -n A=1 ".repeat(200)}ls`, undefined);
  assert.ok(performance.now() - started < 1000);
});

test("前置きとシェルの名前の一覧は、shell-commands.mjs の1か所だけ", () => {
  for (const name of ["guard-long-foreground", "guard-inline-backslash", "guard-delete", "pr-command"]) {
    const code = readFileSync(new URL(`../../.claude/hooks/${name}.mjs`, import.meta.url), "utf8");
    assert.doesNotMatch(code, /new Set\(\[[^\]]*"(?:bash|nohup|sudo)"/, name);
    assert.doesNotMatch(code, /XARGS_VALUES|\btime\|env\|command\b/, name);
  }
});

test("heredoc の始まりの行に続く作成も見つけ、コードの文字列の中の言葉は数えない", () => {
  assert.equal(isPrCreate("git commit -q -F - <<'EOF' && git push && gh pr create --title x\n要約\nEOF", "Bash"), true);
  assert.equal(isPrCreate(`node -e '\nrun("git commit -m x && gh pr create")'`, "Bash"), false);
});
