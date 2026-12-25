// 証拠の表がない完了を止める Hook（.claude/hooks/guard-done-evidence.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { describe, test } from "node:test";

import {
  asTransition,
  doneDecision,
  evidenceTableOf,
  keyOf,
} from "../../.claude/hooks/guard-done-evidence.mjs";
import { JIRA_KEY } from "../../.claude/hooks/guard-jira-fields.mjs";

const PROJECT = JSON.parse(readFileSync(new URL("../../.claude/hooks/project.json", import.meta.url), "utf8"));
const DONE = PROJECT.doneTransitionIds[0];
const KEY = `${JIRA_KEY}-8`;

describe("guard-done-evidence", () => {
  const TABLE = ["| 完了条件 | 証拠 | 結果 |", "| --- | --- | --- |", "| テストが通る | [PR #3](https://github.com/o/r/pull/3) | 達成 |"].join("\n");
  // 会話の記録の形：道具の呼び出し（assistant）と、その結果（user）
  const comment = (key, body, id = "t1", isError = false) => [
    { message: { content: [{ type: "tool_use", id, name: "mcp__x__addOrEditJiraIssueComment", input: { issueIdOrKey: key, commentBody: body } }] } },
    { message: { content: [{ type: "tool_result", tool_use_id: id, is_error: isError, content: "ok" }] } },
  ];
  const done = (key) => ({ issueIdOrKey: key, transitionId: DONE });

  test("証拠の表のコメントがなければ止める", () => {
    assert.notEqual(doneDecision(done(KEY), []), null);
    // 別の課題に書いた表は数えない
    assert.notEqual(doneDecision(done(KEY), comment(`${JIRA_KEY}-9`, TABLE)), null);
    // 失敗したコメントは数えない
    assert.notEqual(doneDecision(done(KEY), comment(KEY, TABLE, "t1", true)), null);
    // 表でない文だけのコメントは数えない
    assert.notEqual(doneDecision(done(KEY), comment(KEY, "完了条件はすべて満たしました")), null);
  });
  test("表に「未達」があれば止める", () => {
    const unmet = `${TABLE}\n| CI が緑 | なし | 未達 |`;
    assert.match(doneDecision(done(KEY), comment(KEY, unmet)), /未達/);
  });
  test("表があれば通す。完了でない遷移・よそのプロジェクトは見ない", () => {
    assert.equal(doneDecision(done(KEY), comment(KEY.toLowerCase(), TABLE)), null);
    assert.equal(doneDecision({ issueIdOrKey: KEY, transitionName: "完了" }, comment(KEY, TABLE)), null);
    assert.equal(doneDecision({ issueIdOrKey: KEY, transitionId: "21" }, []), null);
    assert.equal(doneDecision(done("OTHER-1"), []), null);
  });
  test("課題の ID での指定と、完了条件の文にある「未達」を取り違えない", () => {
    // 番号の ID で指定したら、別の課題の表で通さずに止める
    const byId = comment("10050", TABLE);
    assert.match(doneDecision({ issueIdOrKey: "10023", transitionId: DONE }, byId), /課題キー/);
    // 見出しだけの表は数えない
    assert.notEqual(doneDecision(done(KEY), comment(KEY, "| 完了条件 | 証拠 |\n| --- | --- |")), null);
    // 「完了」「done」を含む遷移の名前も見る
    assert.notEqual(doneDecision({ issueIdOrKey: KEY, transitionName: "Review->Done" }, []), null);
    // 条件の文の中の「未達」では止めない。結果の列の「未達」では止める
    const wording = "| 完了条件 | 証拠 | 結果 |\n| --- | --- | --- |\n| 未達の行がないこと | [PR #5](https://github.com/o/r/pull/5) | 達成 |";
    assert.equal(doneDecision(done(KEY), comment(KEY, wording)), null);
  });
  test("完了の言い方と、ほかの道具での移し方を見分ける", () => {
    // 「未完了に戻す」「undone」は完了とみなさない。「完了にする」は完了とみなす
    assert.equal(doneDecision({ issueIdOrKey: KEY, transitionName: "未完了に戻す" }, []), null);
    assert.equal(doneDecision({ issueIdOrKey: KEY, transitionName: "Mark undone" }, []), null);
    assert.notEqual(doneDecision({ issueIdOrKey: KEY, transitionName: "完了にする" }, []), null);
    // 汎用の書き込みの遷移と、状態の欄の編集も見る
    const viaExecute = asTransition("mcp__x__executeWrite", {
      name: "transitionIssue",
      inputs: { issueIdOrKey: KEY, transition: { id: DONE } },
    });
    assert.notEqual(doneDecision(viaExecute, []), null);
    const viaEdit = asTransition("mcp__x__editJiraIssue", { issueIdOrKey: KEY, fields: { resolution: "完了" } });
    assert.notEqual(doneDecision(viaEdit, []), null);
    assert.equal(asTransition("mcp__x__editJiraIssue", { issueIdOrKey: KEY, fields: { summary: "x" } }), null);
    // 結果の列がないとき、「未達（理由）」も数える
    const noResult = "| 完了条件 | 証拠 | 状態 |\n| --- | --- | --- |\n| CI が緑 | なし | 未達（Day 11 で作る） |";
    assert.match(doneDecision(done(KEY), comment(KEY, noResult)), /未達/);
    // 「完了条件（期待する結果）」の列を結果の列と取り違えない
    const tricky = "| 完了条件（期待する結果） | 証拠 | 結果 |\n| --- | --- | --- |\n| テストが通る | PR #3 | 未達 |";
    assert.match(doneDecision(done(KEY), comment(KEY, tricky)), /未達/);
  });
  test("証拠の列に「PR #番号」を書いたら、その番号の PR の URL が要る", () => {
    const row = (evidence) => `| 完了条件 | 証拠 | 結果 |\n| --- | --- | --- |\n| テストが通る | ${evidence} | 達成 |`;
    // 文字だけの「PR #42」は止める
    assert.match(doneDecision(done(KEY), comment(KEY, row("PR #42（マージ済み）"))), /PR #42.*リンク/);
    // 番号の違う URL では止める
    const wrong = row("[PR #42](https://github.com/o/r/pull/41)");
    assert.match(doneDecision(done(KEY), comment(KEY, wrong)), /PR #42/);
    // リンクの形・URL をそのまま書いた形は通す
    assert.equal(doneDecision(done(KEY), comment(KEY, row("[PR #42](https://github.com/o/r/pull/42)"))), null);
    assert.equal(doneDecision(done(KEY), comment(KEY, row("PR #42 https://github.com/o/r/pull/42"))), null);
    // 2つの PR のうち1つだけリンクがないときも止める
    const two = row("[PR #41](https://github.com/o/r/pull/41)・PR #42");
    assert.match(doneDecision(done(KEY), comment(KEY, two)), /PR #42/);
    // PR を挙げない証拠（ファイル:行・CI の実行）は今までどおり通す。完了条件の列の「PR #」は見ない
    assert.equal(doneDecision(done(KEY), comment(KEY, row("`tests/a.mjs:10`"))), null);
    const inCondition = "| 完了条件 | 証拠 | 結果 |\n| --- | --- | --- |\n| PR #9 の直しが通る | `tests/a.mjs:10` | 達成 |";
    assert.equal(doneDecision(done(KEY), comment(KEY, inCondition)), null);
  });
  test("PR の書き方の揺れと、押せない URL も止める", () => {
    const row = (evidence) => `| 完了条件 | 証拠 | 結果 |\n| --- | --- | --- |\n| テストが通る | ${evidence} | 達成 |`;
    const blocked = (evidence) => doneDecision(done(KEY), comment(KEY, row(evidence)));
    // 小文字・全角の＃・Pull Request・PR-42・PR42
    for (const e of ["pr #42", "PR ＃42", "Pull Request #42 でマージ", "PR-42", "PR42"]) {
      assert.match(String(blocked(e)), /PR #42/, e);
    }
    // 「#42」だけの形は、ほかの番号と見分けられないので数えない
    assert.equal(blocked("#42 の課題"), null);
    // 逆引用符の中の URL は押せないので、リンクとみなさない
    assert.match(String(blocked("PR #42 `https://github.com/o/r/pull/42`")), /PR #42/);
    assert.equal(blocked("pr ＃42 https://github.com/o/r/pull/42"), null);
    // セルの中の \| で列をずらさない
    const piped = "| 完了条件 | 証拠 | 結果 |\n| --- | --- | --- |\n| a \\| b | PR #4 | 達成 |";
    assert.match(String(doneDecision(done(KEY), comment(KEY, piped))), /PR #4/);
    // 見出しが「完了条件（証拠の種類）」の列は、証拠の列とみなさない
    const header = "| 完了条件（証拠の種類） | 証拠 | 結果 |\n| --- | --- | --- |\n| PR #9 の直しが通る | `tests/a.mjs:10` | 達成 |";
    assert.equal(doneDecision(done(KEY), comment(KEY, header)), null);
    // 表がないときの知らせに、PR はリンクで書くことを入れる
    assert.match(doneDecision(done(KEY), []), /PR は.*リンク/);
  });
  test("PR の数え方の直し", () => {
    const row = (evidence) => `| 完了条件 | 証拠 | 結果 |\n| --- | --- | --- |\n| テストが通る | ${evidence} | 達成 |`;
    const blocked = (evidence) => doneDecision(done(KEY), comment(KEY, row(evidence)));
    // 見出しのセルに「完了条件」と「証拠」が両方あっても、ほかの列の PR を見る
    const merged = "| 完了条件（証拠の種類） | 確認 | 結果 |\n| --- | --- | --- |\n| テストが通る | PR #42 | 達成 |";
    assert.match(String(doneDecision(done(KEY), comment(KEY, merged))), /PR #42/);
    // PR を挙げたセルの、あとに続く「#番号」も PR とみなす
    assert.match(String(blocked("[PR #41](https://github.com/o/r/pull/41)・#42")), /PR #42/);
    assert.equal(blocked("[PR #41](https://github.com/o/r/pull/41)・[#42](https://github.com/o/r/pull/42)"), null);
    // 「PR 2 本」は PR の番号とみなさない
    assert.equal(blocked("PR 2 本（[PR #41](https://github.com/o/r/pull/41)・[PR #42](https://github.com/o/r/pull/42)）"), null);
    // 全角の数字も見る
    assert.match(String(blocked("PR #４２（マージ済み）")), /PR #42/);
    // 先頭の 0 は数として比べる
    assert.equal(blocked("PR #042 https://github.com/o/r/pull/42"), null);
  });
  test("名前での完了の指定と、URL の課題キーを読む", () => {
    assert.notEqual(doneDecision({ issueIdOrKey: KEY, transitionName: "Done" }, []), null);
    assert.equal(keyOf(`https://example.atlassian.net/browse/${KEY}`), KEY);
    assert.deepEqual(evidenceTableOf("| 項目 | 結果 |\n| --- | --- |\n| a | 未達 |"), { table: false, unmet: 0, unlinked: [] });
  });
});
