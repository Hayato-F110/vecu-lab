// Hook guard-long-foreground のテスト：長い命令は、止めずに裏へ回す（DTE-30 の H1）
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

const HOOK = fileURLToPath(new URL("../../.claude/hooks/guard-long-foreground.mjs", import.meta.url));
const run = (tool_name, tool_input) => {
  const r = spawnSync(process.execPath, [HOOK], { input: JSON.stringify({ tool_name, tool_input }), encoding: "utf8" });
  return { status: r.status, output: r.stdout === "" ? null : JSON.parse(r.stdout).hookSpecificOutput };
};

describe("guard-long-foreground：長い命令を裏へ回す", () => {
  test("止めずに run_in_background だけを足す。ほかの欄は変えない", () => {
    const input = { command: "uv run pytest > tmp/a.txt 2>&1", description: "テスト", timeout: 600000 };
    for (const tool of ["Bash", "PowerShell"]) {
      const r = run(tool, input);
      assert.equal(r.status, 0, tool);
      assert.equal(r.output?.hookEventName, "PreToolUse");
      assert.deepEqual(r.output.updatedInput, { ...input, run_in_background: true });
      assert.match(r.output.additionalContext, /裏/);
    }
  });
  test("前で流す指定（false）があっても、裏へ回す", () => {
    const r = run("Bash", { command: "docker compose run --rm dev sh tools/check.sh", run_in_background: false });
    assert.equal(r.output?.updatedInput.run_in_background, true);
  });
  test("許可は決めない（許可の確認・ほかの Hook の判断を飛ばさない）", () => {
    const r = run("Bash", { command: "cmake --build build" });
    assert.ok(r.output);
    assert.equal("permissionDecision" in r.output, false);
  });
  test("もう裏で動かす命令・短い命令には、何も出さない", () => {
    for (const input of [{ command: "uv run pytest", run_in_background: true }, { command: "git status" }]) {
      assert.deepEqual(run("Bash", input), { status: 0, output: null });
    }
  });
  test("あとに状態を変える git・gh があるものは、裏へ回さずに止める（あとから、別のブランチや変わった中身でコミットされる）", () => {
    for (const command of [
      'uv run pytest > tmp/a.txt 2>&1 && git add x.py && git commit -m "x"',
      "git switch -c feature/x && uv run pytest",
      "uv run pytest && git -c user.name=x commit -m x",
      "if uv run pytest; then git push; fi\nuv run pytest",
      "uv run pytest\ngit commit -F tmp/m.txt",
      "gh pr checks 3 --watch && gh pr merge 3 --merge",
      "docker compose run --rm dev sh tools/check.sh && gh pr create --body-file tmp/b.md",
      // 前に別の語が付く形・ほかの命令に渡す形（レビュー2回目）
      "uv run pytest && timeout 60 git commit -m x",
      "uv run pytest && ! git push",
      "uv run pytest && git.exe commit -m x",
      "uv run pytest; if git push; then echo ok; fi",
      "uv run pytest && echo x.py | xargs git add",
      "uv run pytest && cat <<EOF | git commit -F -\nx\nEOF",
      'uv run pytest && bash -c "cd x; git commit -m x"',
      'uv run pytest; echo "$(git push)"',
    ]) {
      for (const tool of ["Bash", "PowerShell"]) assert.deepEqual(run(tool, { command }), { status: 2, output: null }, command);
    }
  });
  test("止めるときは、結果で合格を確かめてからコミットするよう伝える", () => {
    const input = { tool_name: "Bash", tool_input: { command: "uv run pytest && git commit -m x" } };
    const r = spawnSync(process.execPath, [HOOK], { input: JSON.stringify(input), encoding: "utf8" });
    assert.match(r.stderr, /結果のファイルを読んで合格を確かめて/);
  });
  test("裏で動かす指定を、わざと付けたものは通す（前から同じ）", () => {
    const r = run("Bash", { command: "uv run pytest && git commit -m x", run_in_background: true });
    assert.deepEqual(r, { status: 0, output: null });
  });
  test("読むだけの git・gh と、文章の中の言葉では止めずに、裏へ回す", () => {
    for (const command of [
      "git rev-parse HEAD:bsw > tmp/h.txt; uv run pytest; git status --short",
      "uv run pytest; git diff --stat; git log -1",
      "gh pr checks 3 --watch",
      "gh run watch 5 && gh run view 5 --log-failed > tmp/l.txt",
      'uv run pytest -k "git commit"',
      "uv run pytest -k git",
      "uv run pytest > tmp/git.txt; cat docs/git.md",
    ]) {
      assert.equal(run("Bash", { command }).output?.updatedInput.run_in_background, true, command);
    }
  });
  test("終わらない docker compose up（-d なし）は止めて、-d を伝える", () => {
    const input = { tool_name: "Bash", tool_input: { command: "docker compose up" } };
    const r = spawnSync(process.execPath, [HOOK], { input: JSON.stringify(input), encoding: "utf8" });
    assert.equal(r.status, 2);
    assert.equal(r.stdout, "");
    assert.match(r.stderr, /-d を付けて/);
  });
  test("検査をパイプにつなぐ・sleep をくり返す待ちは、長い命令と一緒でも、今までどおり止める", () => {
    for (const command of [
      "uv run pytest | tail -3",
      "until docker info; do sleep 3; done",
      "until docker info; do sleep 3; done; docker compose run --rm dev sh tools/check.sh > tmp/a.txt",
    ]) {
      assert.deepEqual(run("Bash", { command }), { status: 2, output: null }, command);
    }
  });
});
