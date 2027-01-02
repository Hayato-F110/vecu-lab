// 作業を残して返答を終えるのを止める Hook（.claude/hooks/no-idle-stop.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { idleStopReason } from "../../.claude/hooks/no-idle-stop.mjs";

describe("no-idle-stop", () => {
  const stop = (text, extra = {}) =>
    idleStopReason({ last_assistant_message: text, background_tasks: [], session_crons: [], ...extra });

  test("裏の処理も「なし」の行もなければ止める", () => {
    assert.notEqual(stop("- 次：③の残り"), null);
    assert.notEqual(stop("待つ間に進める作業項目：DTE-15 の③"), null);
    assert.notEqual(stop(""), null);
  });
  test("起こしてくれる処理（動いているもの・予約）があれば通す", () => {
    assert.equal(stop("次：③", { background_tasks: [{ id: "a", type: "shell", status: "running" }] }), null);
    assert.equal(stop("次：③", { session_crons: [{ id: "c" }] }), null);
  });
  test("終わった処理は数えない", () => {
    for (const status of ["completed", "failed", "killed", "stopped", "cancelled"])
      assert.notEqual(stop("次：③", { background_tasks: [{ id: "a", status }] }), null, status);
  });
  test("作業項目ごとの理由がある「なし」は通す", () => {
    assert.equal(stop("進められる作業：なし（DTE-15：マージの答え待ち、DTE-30：DTE-15 のあと）"), null);
    assert.equal(stop("**進められる作業：なし（DTE-15：答え待ち）**"), null);
    assert.equal(stop("待つ間に進める作業項目：なし（DTE-15：答え待ち）"), null);
    // 前の呼び名では止める
    assert.notEqual(stop("待つ間に進める課題：なし（DTE-15：答え待ち）"), null);
    assert.notEqual(stop("進められる作業：なし（残りの課題なし）"), null);
  });
  test("オーナーが止めた・使用量の上限も通す", () => {
    for (const why of ["オーナーが止めた", "使用量の上限", "1日の終わり", "確認だけの依頼", "残りの作業項目なし", "承認が要る問題で止めた"])
      assert.equal(stop(`進められる作業：なし（${why}）`), null, why);
    // 決めた言葉を含むだけの文は通さない
    assert.notEqual(stop("進められる作業：なし（1日の終わりではないが様子を見る）"), null);
    assert.notEqual(stop("進められる作業：なし（オーナーが止めたわけではない）"), null);
  });
  test("理由のない「なし」、作業項目のない理由、コードの中の行は止める", () => {
    assert.notEqual(stop("進められる作業：なし"), null);
    assert.notEqual(stop("進められる作業：なし（）"), null);
    assert.notEqual(stop("進められる作業：なし（答え待ち）"), null);
    assert.notEqual(stop("進められる作業：なし（DTE-15）"), null);
    assert.notEqual(stop("```\n進められる作業：なし（DTE-15：答え待ち）\n```"), null);
    assert.notEqual(stop("「進められる作業：なし（DTE-15：答え待ち）」と書けば通る"), null);
  });
  test("かっこの外の文を、理由と数えない", () => {
    assert.notEqual(stop("進められる作業：なし（）。次は DTE-30：実装（③）"), null);
    assert.notEqual(stop("進められる作業：なし（答え待ち）。DTE-30：明日（予定）"), null);
  });
  test("理由のない作業項目が1つでもあれば止める。URL は理由と数えない", () => {
    assert.notEqual(stop("進められる作業：なし（DTE-15：答え待ち、DTE-30、DTE-31）"), null);
    assert.notEqual(stop("進められる作業：なし（DTE-15 https://github.com/x/pull/53）"), null);
    assert.notEqual(stop("進められる作業：なし（DTE-15：https://github.com/x/pull/53）"), null);
    assert.notEqual(stop("進められる作業：なし（様子見、DTE-15：答え待ち）"), null);
    // URL のあとの、理由のない作業項目を見落とさない
    assert.notEqual(stop("進められる作業：なし（DTE-15：PR https://github.com/x/pull/53、DTE-30、DTE-31）"), null);
    // 中身のない理由
    for (const empty of ["…", "（）", "「」", "、"])
      assert.notEqual(stop(`進められる作業：なし（DTE-15：${empty}）`), null, empty);
  });
  test("ふつうの書き方の違いでは止めない", () => {
    for (const line of [
      "**進められる作業**：なし（DTE-15：答え待ち）",
      "**進められる作業：なし**（DTE-15：答え待ち）",
      "## 進められる作業：なし（DTE-15：答え待ち）",
      "進められる作業：なし（\n- DTE-15：答え待ち（PR #53）\n- DTE-30：DTE-15 のあと\n）",
      "待つ間に進める作業項目：なし（DTE-15：承認待ち）",
      "進められる作業：なし（DTE-15：答え待ち、DTE-16 のあと）",
      "進められる作業：なし（DTE-15・DTE-30：答え待ち）",
      "進められる作業：なし（[DTE-15](https://example.com/browse/DTE-15)：答え待ち）",
      "進められる作業：なし（\n1. DTE-15：答え待ち\n2. DTE-30：DTE-15 のあと\n）",
      "進められる作業：なし（DTE-15：https://github.com/x/pull/53 の答え待ち、DTE-30：答え待ち）",
      // 先に条件を満たさない行があっても、あとの行で通す
      "待つ間に進める作業項目：なし（レビュー待ち）\n進められる作業：なし（DTE-15：答え待ち）",
    ])
      assert.equal(stop(line), null, line);
  });
  test("止めたあとの再実行でも、条件を満たすまで止める", () => {
    assert.notEqual(stop("次：③", { stop_hook_active: true }), null);
    assert.equal(stop("進められる作業：なし（DTE-15：答え待ち）", { stop_hook_active: true }), null);
  });
  test("裏の処理が分からない（欄がない）ときは止めない", () => {
    assert.equal(idleStopReason({ last_assistant_message: "次：③" }), null);
    assert.equal(idleStopReason({}), null);
    assert.equal(idleStopReason({ last_assistant_message: "次：③", session_crons: [] }), null);
    assert.equal(idleStopReason({ last_assistant_message: "次：③", background_tasks: [] }), null);
  });
  test("settings.json の Stop に登録されている", () => {
    const s = JSON.parse(readFileSync(new URL("../../.claude/settings.json", import.meta.url), "utf8"));
    assert.ok(JSON.stringify(s.hooks.Stop).includes("no-idle-stop.mjs"));
  });
  test("道具として動かすと、終了コード 2 で止まり、理由が出る", () => {
    const run = (input) =>
      spawnSync(process.execPath, [fileURLToPath(new URL("../../.claude/hooks/no-idle-stop.mjs", import.meta.url))], {
        input: JSON.stringify(input),
        encoding: "utf8",
      });
    const blocked = run({ last_assistant_message: "次：③", background_tasks: [], session_crons: [] });
    assert.equal(blocked.status, 2);
    assert.match(blocked.stderr, /止めました/);
    assert.equal(run({ last_assistant_message: "次", background_tasks: [{ status: "running" }], session_crons: [] }).status, 0);
  });
});
