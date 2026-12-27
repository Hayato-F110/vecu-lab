// ほかのシェルに渡す文・場所の移動・$( ) を、守りの Hook が読み違えないことのテスト（docs/test-plans/DTE-53.md の I）
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { findCommitRisk } from "../../.claude/hooks/guard-commit.mjs";
import { findDestructive } from "../../.claude/hooks/guard-delete.mjs";
import { findMerges } from "../../.claude/hooks/guard-merge-head.mjs";
import { findSkippedCheck } from "../../.claude/hooks/guard-no-verify.mjs";
import { findStash } from "../../.claude/hooks/guard-settings-stash.mjs";
import { commitPlace, switchPlaces } from "../../.claude/hooks/pr-command.mjs";

const BASH = "Bash";
const PS = "PowerShell";

describe("I-1 ほかのシェルに渡す文の中の、消す操作を見つける", () => {
  const rows = [
    ["bash -c \"$(cat <<'EOF'\nrm -rf x\nEOF\n)\""],
    ["eval \"$(cat <<'EOF'\nrm -rf x\nEOF\n)\""],
    ["(bash) <<'EOF'\nrm -rf x\nEOF"],
    ["{ bash; } <<'EOF'\nrm -rf x\nEOF"],
    ["while read l; do\nbash\ndone <<'EOF'\nrm -rf x\nEOF"],
    ['powershell -exec bypass -c "Remove-Item x"', PS],
    ['powershell -ExecutionPolicy Bypass -Command "Remove-Item x"', PS],
    ['pwsh -NoProfile -Com "Remove-Item x"'],
    ["cmd /c rmdir /s/q build"],
    ["cmd /c rd /q/s build", PS],
    ['cmd /d /c "rd /s /q x"', PS],
    ['cmd /s/c "rd /s /q x"', PS],
    ["trap 'kill $p; rm -rf \"$t\"' EXIT"],
    ['ssh h "cd x && rm -rf y"'],
    ["ssh -p 22 u@h rm -rf y"],
    ["$SHELL -c 'rm x'"],
    ["$m = @' \ndon't\n'@\nRemove-Item y", PS],
    ['git rebase -x "rm x" main'],
  ];
  for (const [command, tool = BASH] of rows) {
    test(`${tool}：${command.replace(/\n/g, "⏎")}`, () => assert.notEqual(findDestructive(command, tool), null));
  }
  test("シェルに渡さない文と、中身ごと消さない rmdir は、これからも通す", () => {
    for (const command of [
      "git commit -m \"$(cat <<'EOF'\nrm -rf x\nEOF\n)\"",
      "bash x.sh; cat > a.md <<'EOF'\nrm -rf x\nEOF",
      "(cat) <<'EOF'\nrm -rf x\nEOF",
      "cmd /c rmdir link",
      "ssh h ls",
      "trap - EXIT",
    ]) {
      assert.equal(findDestructive(command, BASH), null, command);
    }
  });
});

test("I-2 rebase -x に渡す文の中の、検査を飛ばす指定も止める", () => {
  for (const command of [
    'git rebase -x "git commit --amend --no-verify" main',
    'git rebase --exec "git commit --amend -n" main',
    'git rebase "--exec=git commit --amend -n" main',
  ]) {
    assert.notEqual(findSkippedCheck(command, BASH), null, command);
  }
  assert.equal(findSkippedCheck('git rebase -x "make test" main', BASH), null);
});

describe("I-3 場所の移動", () => {
  const stash = (command, tool = BASH) => {
    const { unknown, dirs } = findStash(command, tool);
    return unknown ? "分からない" : dirs[0];
  };
  test("分からない場所からの移動は、分からないまま。絶対の場所へ移れば分かる", () => {
    assert.equal(stash("cd -; cd sub; git stash"), "分からない");
    assert.equal(stash("popd; cd sub; git stash"), "分からない");
    assert.equal(stash("popd; pushd /x/a; popd; git stash"), "分からない");
    assert.equal(stash("popd; cd C:/x; git stash"), "C:/x");
    assert.equal(findMerges("popd; cd sub; gh pr merge 5")[0].lost, true);
  });
  test("制御の語のあとの移動も追う", () => {
    assert.equal(stash("if true; then cd ../o; git stash; fi"), "../o");
    assert.equal(stash("for d in a; do cd b; git stash; done"), "b");
    assert.equal(stash("command cd b; git stash"), "b");
  });
});

test("I-4 GH_REPO の設定は、設定したシェルの中だけで効く", () => {
  const repos = (command, tool = BASH) => findMerges(command, tool).map((m) => m.repo);
  assert.deepEqual(repos("bash -c 'export GH_REPO=cli/x; gh pr view 1'; gh pr merge 5"), [null]);
  assert.deepEqual(repos("(export GH_REPO=cli/x); gh pr merge 5"), [null]);
  assert.deepEqual(repos("bash -c 'export GH_REPO=cli/x; gh pr merge 1'; gh pr merge 5"), ["cli/x", null]);
  assert.deepEqual(repos("export GH_REPO=cli/x; bash -c 'gh pr merge 1'"), ["cli/x"]);
  assert.deepEqual(repos("export GH_REPO=cli/x; unset GH_REPO; gh pr merge 5"), [null]);
  assert.deepEqual(repos("if true; then export GH_REPO=cli/x; gh pr merge 5; fi"), ["cli/x"]);
  assert.deepEqual(repos("GH_REPO=cli/gh timeout 5 gh pr merge 5"), ["cli/gh"]);
});

describe("I-5 正しい操作を、誤って止めない・数えない", () => {
  test("コミットの引数の $( ) の中のつなぎを、検査とコミットの間のつなぎとみなさない", () => {
    assert.equal(findCommitRisk("uv run pytest && git commit -F $(ls tmp | tail -1)", BASH), null);
    assert.notEqual(findCommitRisk("uv run pytest; git commit -F $(ls tmp | tail -1)", BASH), null);
    assert.notEqual(findCommitRisk("uv run pytest | tail && git commit -m x", BASH), null);
    assert.notEqual(findCommitRisk("uv run pytest; x=$(git commit -m x)", BASH), null);
    assert.notEqual(findCommitRisk("x=$(uv run pytest); git commit -m x", BASH), null);
    assert.notEqual(findCommitRisk("x=$(uv run pytest; git commit -m x)", BASH), null);
    assert.equal(findCommitRisk("uv run pytest && x=$(git commit -m x)", BASH), null);
  });
  test("git commit・git switch という言葉を探しただけなら、コミット・切り替えに数えない", () => {
    assert.equal(commitPlace("grep -rn git commit docs", "C:/r", BASH), null);
    assert.deepEqual(switchPlaces("grep -rn git switch docs", "C:/r", BASH), []);
    assert.deepEqual(switchPlaces("grep -rn gh pr checkout docs", "C:/r", BASH), []);
    assert.equal(commitPlace("if timeout 60 git commit -m x; then a; fi", "C:/r", BASH), "c:/r");
    assert.deepEqual(switchPlaces("X=1 git switch main", "C:/r", BASH), ["c:/r"]);
  });
});

test("I-6 $( ) の中のシェルに渡す、終わりのない待ちも止める", () => {
  const hook = fileURLToPath(new URL("../../.claude/hooks/guard-long-foreground.mjs", import.meta.url));
  const wait = (command) =>
    spawnSync(process.execPath, [hook], {
      input: JSON.stringify({ tool_name: BASH, tool_input: { command, run_in_background: true } }),
    }).status;
  const body = "<<'EOF'\nwhile true; do sleep 1; done\nEOF\n";
  assert.equal(wait(`x=$(bash ${body})`), 2);
  assert.equal(wait(`bash ${body}`), 2);
  assert.equal(wait(`x=$(cat ${body})`), 0);
  assert.equal(wait(`x=$(timeout 60 bash ${body})`), 0);
});

test("I-7 同じコマンドは、2回目から読み直さない（長い会話の記録でも、Hook の時間の上限に近づかない）", () => {
  // review-before-pr は、記録の中の同じコマンドを何度も読む。毎回読み直すと、この量で8秒ほどかかる
  const command = `git log; ${"echo 'a b' \"c d\"; ".repeat(2_500)}`;
  const start = Date.now();
  for (let k = 0; k < 400; k += 1) {
    assert.equal(commitPlace(command, "C:/r", BASH), null);
    assert.deepEqual(switchPlaces(command, "C:/r", BASH), []);
  }
  assert.ok(Date.now() - start < 3_000, `${Date.now() - start} ms`);
});
