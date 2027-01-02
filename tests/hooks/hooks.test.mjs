// 短い Hook（japanese-reply・plain-terms・wait-needs-next など）のテストと、settings.json のつなぎ方のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { findEnglishLines } from "../../.claude/hooks/japanese-reply.mjs";
import { findUndefinedTerms } from "../../.claude/hooks/plain-terms.mjs";
import { isCodeFile } from "../../.claude/hooks/review-before-pr.mjs";
import { findWaitWithoutNext, waitStopReason } from "../../.claude/hooks/wait-needs-next.mjs";

describe("japanese-reply / plain-terms / wait-needs-next / review-before-pr", () => {
  test("英語だけの行を見つける", () => {
    assert.equal(findEnglishLines("Now I will run the tests here.").length, 1);
    assert.equal(findEnglishLines("テストを流します（`uv run pytest`）。").length, 0);
  });
  // 道具の前の確かめは、直前の道具の結果のあとに書いた文だけを見る
  const testDir = fileURLToPath(new URL(`../../tmp/hook-tests-${process.pid}/`, import.meta.url));
  after(() => rmSync(testDir, { recursive: true, force: true }));
  const said = (text) => ({ type: "assistant", message: { content: [{ type: "text", text }] } });
  const toolResult = { type: "user", message: { content: [{ type: "tool_result", content: "ok" }] } };
  const beforeTool = (entries) => {
    mkdirSync(testDir, { recursive: true });
    const path = `${testDir}transcript-${Math.random().toString(36).slice(2)}.jsonl`;
    writeFileSync(path, entries.map((e) => JSON.stringify(e)).join("\n") + "\n");
    return spawnSync(process.execPath, [fileURLToPath(new URL("../../.claude/hooks/japanese-reply.mjs", import.meta.url))], {
      input: JSON.stringify({ hook_event_name: "PreToolUse", tool_name: "Bash", transcript_path: path }),
      encoding: "utf8",
    });
  };
  test("japanese-reply：道具の直前の英語の行で止まる", () => {
    const r = beforeTool([toolResult, said("Now I will run the tests here.")]);
    assert.equal(r.status, 2);
    assert.match(r.stderr, /道具を呼ぶ前に止めました/);
  });
  test("japanese-reply：前の道具のために書いた英語の行と、日本語の行では止めない", () => {
    assert.equal(beforeTool([said("Now I will run the tests here."), toolResult]).status, 0);
    assert.equal(
      beforeTool([said("Now I will run the tests here."), toolResult, said("テストを流します。")]).status,
      0,
    );
  });
  test("説明なしの用語を見つける", () => {
    assert.deepEqual(findUndefinedTerms("HUD を直した", ["HUD"]), ["HUD"]);
    assert.deepEqual(findUndefinedTerms("HUD（上の表示）を直した", ["HUD"]), []);
  });
  test("待つと書いたら、待つ間に進める作業項目が要る", () => {
    assert.notEqual(findWaitWithoutNext("CI を裏で見張ります。"), null);
    assert.equal(findWaitWithoutNext("CI を裏で見張ります。\n待つ間に進める作業項目：DTE-5"), null);
    // 前の呼び名では止める
    assert.notEqual(findWaitWithoutNext("CI を裏で見張ります。\n待つ間に進める課題：DTE-5"), null);
  });
  test("wait-needs-next は、no-idle-stop が止める入力（裏の処理も予約もない）では見ない", () => {
    const text = "オーナーの答えを待っています。";
    const input = (background_tasks, last_assistant_message = text, session_crons = []) => ({
      background_tasks,
      session_crons,
      last_assistant_message,
    });
    // 裏の処理が動いている間に、進める作業項目を書かずに待つ
    assert.notEqual(waitStopReason(input([{ status: "running" }])), null);
    assert.notEqual(waitStopReason(input([{ status: "completed" }, { status: "running" }])), null);
    assert.equal(waitStopReason(input([{ status: "running" }], `${text}\n待つ間に進める作業項目：DTE-5`)), null);
    // 裏の処理がないときは、no-idle-stop に任せる
    assert.equal(waitStopReason(input([])), null);
    assert.equal(waitStopReason(input([{ status: "completed" }])), null);
    // no-idle-stop が通すとき（予約がある・予約の欄がない）は、任せずにここで見る
    assert.notEqual(waitStopReason(input([], text, [{ id: "c1" }])), null);
    assert.notEqual(waitStopReason({ background_tasks: [], last_assistant_message: text }), null);
    // 一覧がない入力は分からないので、今までどおり文で見る
    assert.notEqual(waitStopReason(input(undefined)), null);
  });
  test("wait-needs-next を動かすと、終了コード 2 で止まる", () => {
    const run = (input) =>
      spawnSync(process.execPath, [fileURLToPath(new URL("../../.claude/hooks/wait-needs-next.mjs", import.meta.url))], {
        input: JSON.stringify({ last_assistant_message: "CI の緑を待っています。", session_crons: [], ...input }),
        encoding: "utf8",
      }).status;
    assert.equal(run({ background_tasks: [{ status: "running" }] }), 2);
    assert.equal(run({ background_tasks: [] }), 0);
    assert.equal(run({ background_tasks: [{ status: "running" }], stop_hook_active: true }), 0);
  });
  test("コードの場所を見分ける", () => {
    assert.equal(isCodeFile("ecu_b/main.c"), true);
    assert.equal(isCodeFile("config/system.yaml"), true);
    assert.equal(isCodeFile("bsw/crypto/crypto.c"), true);
    assert.equal(isCodeFile("docker/Dockerfile"), true);
    assert.equal(isCodeFile("docs/handoff.md"), false);
    assert.equal(isCodeFile("docs/standard/README.md"), false);
  });
});

describe("settings.json のつなぎ方", () => {
  const hooksDir = new URL("../../.claude/hooks/", import.meta.url);
  const settings = JSON.parse(readFileSync(new URL("../../.claude/settings.json", import.meta.url), "utf8"));
  const entries = Object.values(settings.hooks).flat();
  const wired = new Set(
    entries.flatMap((e) => e.hooks).map((h) => h.args?.[0]?.split("/").pop() ?? `args なし：${h.command}`),
  );
  // Hook として動かすファイルだけ（入力を読む。ほかの .mjs は、Hook が使う部品）
  const files = readdirSync(hooksDir).filter(
    (name) => name.endsWith(".mjs") && readFileSync(new URL(name, hooksDir), "utf8").includes("await readStdin()"),
  );
  test("つないだ Hook と、Hook のファイルが1対1で合う", () => {
    assert.deepEqual([...wired].sort(), files.sort());
  });
  test("どの事象・どの対象に、どの Hook をつなぐか", () => {
    const actual = Object.entries(settings.hooks).flatMap(([event, list]) =>
      list.flatMap((e) => e.hooks.map((h) => `${event} ${e.matcher ?? ""} ${h.args?.[0]?.split("/").pop()}`)),
    );
    assert.deepEqual(actual.sort(), [
      "PostToolUse Bash|PowerShell leftover-changes.mjs",
      "PostToolUse Bash|PowerShell main-checkout-stale.mjs",
      "PostToolUse Edit|Write|MultiEdit format-and-lint.mjs",
      "PostToolUse SubagentHandback save-agent-report.mjs",
      "PreToolUse * answer-first.mjs",
      "PreToolUse * japanese-reply.mjs",
      "PreToolUse Bash|PowerShell guard-commit.mjs",
      "PreToolUse Bash|PowerShell guard-delete.mjs",
      "PreToolUse Bash|PowerShell guard-inline-backslash.mjs",
      "PreToolUse Bash|PowerShell guard-long-foreground.mjs",
      "PreToolUse Bash|PowerShell guard-merge-head.mjs",
      "PreToolUse Bash|PowerShell guard-no-verify.mjs",
      "PreToolUse Bash|PowerShell guard-settings-stash.mjs",
      "PreToolUse Bash|PowerShell review-before-pr.mjs",
      "PreToolUse Read|Edit|Write|MultiEdit|Grep|Glob|Bash|PowerShell protect-secrets.mjs",
      "PreToolUse Skill guard-long-foreground.mjs",
      "PreToolUse mcp__.*__(createJiraIssue|editJiraIssue|executeWrite|transitionJiraIssue) guard-jira-fields.mjs",
      "PreToolUse mcp__.*__(transitionJiraIssue|executeWrite|editJiraIssue) guard-done-evidence.mjs",
      "SessionStart  leftover-changes.mjs",
      "SessionStart  main-checkout-stale.mjs",
      "Stop  answer-in-final.mjs",
      "Stop  japanese-reply.mjs",
      "Stop  link-paths.mjs",
      "Stop  no-idle-stop.mjs",
      "Stop  plain-terms.mjs",
      "Stop  wait-needs-next.mjs",
      "SubagentStop  save-agent-report.mjs",
    ]);
  });
  test("守りの Hook は、失敗・時間切れのときも止める側に倒す（onFailure: block）", () => {
    const hooks = entries.flatMap((e) => e.hooks);
    const guards = ["protect-secrets", "guard-settings-stash", "guard-no-verify", "guard-delete", "guard-merge-head"];
    for (const name of guards.map((g) => `${g}.mjs`)) {
      const h = hooks.find((x) => x.args?.[0]?.endsWith(name));
      assert.equal(h?.onFailure, "block", name);
    }
  });
  test("外すと決めた Hook が残っていない", () => {
    for (const name of ["guard-cite-sources.mjs", "japanese-reminder.mjs", "guard-aws-cost.mjs"]) {
      assert.equal(wired.has(name), false, name);
      assert.equal(files.includes(name), false, name);
    }
  });
});
