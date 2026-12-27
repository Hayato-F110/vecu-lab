// 元の場所（Hook が動く場所）が origin/main より古い版のときに警告する Hook（.claude/hooks/main-checkout-stale.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, rmSync, writeFileSync } from "node:fs";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { staleState } from "../../.claude/hooks/main-checkout-stale.mjs";

const staleWarning = (root) => staleState(root)?.warning ?? "";

const hook = (name) => fileURLToPath(new URL(`../../.claude/hooks/${name}`, import.meta.url));
const runHook = (name, input, env = {}) =>
  spawnSync(process.execPath, [hook(name)], {
    input: JSON.stringify(input),
    encoding: "utf8",
    env: { ...process.env, ...env },
  });

describe("main-checkout-stale：元の場所が古い版なら警告する", () => {
  const work = fileURLToPath(new URL(`../../tmp/hook-tests-stale-${process.pid}/`, import.meta.url));
  after(() => rmSync(work, { recursive: true, force: true }));
  const git = (...args) => {
    const r = spawnSync("git", ["-C", work, ...args], { encoding: "utf8" });
    assert.equal(r.status, 0, r.stderr);
    return r.stdout.trim();
  };
  // 古い版 old と新しい版 new を作り、origin/main を new に置く
  mkdirSync(work, { recursive: true });
  git("init", "-q");
  git("-c", "user.name=t", "-c", "user.email=t@example.com", "commit", "-q", "--allow-empty", "-m", "old");
  const oldCommit = git("rev-parse", "HEAD");
  writeFileSync(`${work}a.txt`, "x");
  git("add", "a.txt");
  git("-c", "user.name=t", "-c", "user.email=t@example.com", "commit", "-q", "-m", "new");
  const newCommit = git("rev-parse", "HEAD");
  git("update-ref", "refs/remotes/origin/main", newCommit);

  test("7：古い版を取り出した（ブランチなし）なら、警告の文（main に戻す）を返す", () => {
    git("checkout", "-q", "--detach", oldCommit);
    const w = staleWarning(work);
    assert.match(w, /古い/);
    assert.match(w, /Hook/);
    assert.match(w, new RegExp(oldCommit.slice(0, 7)));
    assert.match(w, /git switch main/);
  });
  test("7：main のブランチで origin/main より遅れていれば、最新にする文だけを返す", () => {
    git("checkout", "-q", "-B", "main", oldCommit);
    const w = staleWarning(work);
    assert.match(w, /git pull --ff-only/);
    assert.doesNotMatch(w, /git switch main/);
  });
  test("8：main 以外のブランチ（作業のブランチ）では、古くても何も返さない", () => {
    git("checkout", "-q", "-B", "feature/x", oldCommit);
    assert.equal(staleWarning(work), "");
  });
  test("8：HEAD が origin/main を含むなら何も返さない", () => {
    git("checkout", "-q", "--detach", newCommit);
    assert.equal(staleWarning(work), "");
  });
  test("9：Git でない場所・origin/main のない Git の場所では何も返さない", () => {
    assert.equal(staleWarning(`${work}nai`), "");
    const bare = `${work}no-origin/`;
    mkdirSync(bare, { recursive: true });
    spawnSync("git", ["-C", bare, "init", "-q"]);
    spawnSync("git", ["-C", bare, "-c", "user.name=t", "-c", "user.email=t@example.com", "commit", "-q", "--allow-empty", "-m", "x"]);
    git("-C", bare, "checkout", "-q", "--detach");
    assert.equal(staleWarning(bare), "");
  });
  test("10：実際に動かす：古い版なら、追加の文脈（additionalContext）で Claude に伝える。止めない", () => {
    const state = `${work}state-10/`;
    git("checkout", "-q", "--detach", oldCommit);
    for (const event of ["SessionStart", "PostToolUse"]) {
      // 事象ごとに状態の場所を分ける（同じ版で2回目は知らせない動きは、テスト 14 で見る）
      const r = runHook("main-checkout-stale.mjs", { hook_event_name: event }, { CLAUDE_PROJECT_DIR: work, MAIN_CHECKOUT_STALE_STATE_DIR: `${state}${event}` });
      assert.equal(r.status, 0);
      const out = JSON.parse(r.stdout);
      assert.equal(out.hookSpecificOutput.hookEventName, event);
      assert.match(out.hookSpecificOutput.additionalContext, /古い/);
    }
    git("checkout", "-q", "--detach", newCommit);
    const r = runHook("main-checkout-stale.mjs", { hook_event_name: "PostToolUse" }, { CLAUDE_PROJECT_DIR: work, MAIN_CHECKOUT_STALE_STATE_DIR: state });
    assert.equal(r.status, 0);
    assert.equal(r.stdout, "");
  });
  test("14：道具の後は、同じ古い版で2回目からは知らせない。版が変わるか会話の始めなら知らせる", () => {
    const state = `${work}state-14/`;
    const env = { CLAUDE_PROJECT_DIR: work, MAIN_CHECKOUT_STALE_STATE_DIR: state };
    git("checkout", "-q", "--detach", oldCommit);
    assert.notEqual(runHook("main-checkout-stale.mjs", { hook_event_name: "PostToolUse" }, env).stdout, "");
    assert.equal(runHook("main-checkout-stale.mjs", { hook_event_name: "PostToolUse" }, env).stdout, "");
    assert.notEqual(runHook("main-checkout-stale.mjs", { hook_event_name: "SessionStart" }, env).stdout, "");
    git("checkout", "-q", "-B", "main", oldCommit);
    assert.notEqual(runHook("main-checkout-stale.mjs", { hook_event_name: "PostToolUse" }, env).stdout, "");
  });
  test("15：一度新しくなったあと、同じ古い版にまた戻ったら、もう一度知らせる", () => {
    const env = { CLAUDE_PROJECT_DIR: work, MAIN_CHECKOUT_STALE_STATE_DIR: `${work}state-15/` };
    const post = () => runHook("main-checkout-stale.mjs", { hook_event_name: "PostToolUse" }, env).stdout;
    git("checkout", "-q", "--detach", oldCommit);
    assert.notEqual(post(), "");
    git("checkout", "-q", "--detach", newCommit);
    assert.equal(post(), "");
    git("checkout", "-q", "--detach", oldCommit);
    assert.notEqual(post(), "");
  });
  test("16：状態のファイルを書けなくても、知らせは出す", () => {
    git("checkout", "-q", "--detach", oldCommit);
    // 状態の場所にファイルを置き、その下にフォルダを作れなくする
    const blocker = `${work}state-16-file`;
    writeFileSync(blocker, "x");
    const r = runHook("main-checkout-stale.mjs", { hook_event_name: "SessionStart" }, { CLAUDE_PROJECT_DIR: work, MAIN_CHECKOUT_STALE_STATE_DIR: `${blocker}/sub` });
    assert.equal(r.status, 0);
    assert.match(JSON.parse(r.stdout).hookSpecificOutput.additionalContext, /古い/);
  });
});
