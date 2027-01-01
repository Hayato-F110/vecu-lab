// PR の説明の1行目に Jira の作業項目がなければ止める Hook（.claude/hooks/review-before-pr.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { jiraKeyDecision } from "../../.claude/hooks/review-before-pr.mjs";

describe("review-before-pr：PR の説明の1行目に Jira の作業項目", () => {
  const blocks = (prBody, command = "gh pr create --body-file tmp/pr.md") =>
    jiraKeyDecision({ command, prBody, jiraKey: "DTE" }).block;

  test("A1 1行目が「Jira の作業項目：[DTE-93]」なら通す", () => {
    assert.equal(blocks("Jira の作業項目：[DTE-93]\n\n## 何を変えたか\n"), false);
  });
  test("A2 作業項目の行がなければ止める", () => {
    assert.equal(blocks("## 何を変えたか\n\n本文\n"), true);
  });
  test("A3 作業項目の行が2行目にだけあれば止める", () => {
    assert.equal(blocks("## 何を変えたか\nJira の作業項目：[DTE-93]\n"), true);
    assert.equal(blocks("\nJira の作業項目：[DTE-93]\n"), true);
  });
  test("A4 角かっこがなければ止める", () => {
    assert.equal(blocks("Jira の作業項目：DTE-93\n"), true);
    assert.equal(blocks("Jira の作業項目：[DTE-]\n"), true);
  });
  test("A5 作業項目を2つ以上続けても通す", () => {
    assert.equal(blocks("Jira の作業項目：[DTE-62]・[DTE-63]\n"), false);
  });
  test("A6 ほかのプロジェクトのキーは止める", () => {
    assert.equal(blocks("Jira の作業項目：[NORI-1]\n"), true);
    assert.equal(blocks("Jira の作業項目：[DTE-62]・[NORI-1]\n"), true);
    assert.equal(blocks("Jira の作業項目：[XDTE-1]\n"), true);
  });
  test("A7 半角のコロン・先頭の BOM・CRLF・行末の空白でも通す", () => {
    assert.equal(blocks("Jira の作業項目:[DTE-93]\n"), false);
    assert.equal(blocks("﻿Jira の作業項目：[DTE-93]\r\n本文\r\n"), false);
    assert.equal(blocks("Jira の作業項目：[DTE-93]  \n"), false);
  });
  test("A8 説明がない（--fill）・読めない（空）なら止める", () => {
    assert.equal(blocks("", "gh pr create --fill"), true);
    assert.equal(blocks("", "gh pr create --body-file tmp/ない.md"), true);
  });
  test("A9 文書だけの PR でも止める（差分を見ずに決める）", () => {
    // jiraKeyDecision は差分を受け取らない。コードを変えるかに関係なく、説明だけで決まる
    assert.equal(blocks("docs だけを直した\n"), true);
  });
  test("A11 前の呼び名（課題）では止める", () => {
    assert.equal(blocks("Jira の課題：[DTE-93]\n\n## 何を変えたか\n"), true);
  });
  test("A10 止めたときの文に、正しい1行目の見本と --body-file がある", () => {
    const d = jiraKeyDecision({ command: "gh pr create --fill", prBody: "", jiraKey: "DTE" });
    assert.match(d.reason, /Jira の作業項目：\[DTE-数字\]/);
    assert.match(d.reason, /--body-file/);
  });
  test("C1 gh pr create でない命令・引用の中の gh pr create は見ない", () => {
    for (const command of [
      "gh pr merge 1 --merge",
      "gh pr edit 1 --body-file tmp/pr.md",
      "gh pr view 1",
      'echo "gh pr create --fill"',
      // 引用の中の ; | のあとの gh pr create
      'git grep -n "foo\\|gh pr create" HEAD -- tests',
      'echo "a; gh pr create --fill"',
      "rg 'x|gh pr create' .claude",
    ])
      assert.equal(jiraKeyDecision({ command, prBody: "", jiraKey: "DTE" }).block, false, command);
  });
  test("C2 引用の外の gh pr create は、引用の説明を付けても見る", () => {
    for (const command of [
      'gh pr create --title "a; b" --body "本文"',
      'cd "C:/w/repo" && gh pr create --body-file tmp/pr.md',
      'echo "x" && gh pr create --fill',
      // PowerShell の、\ で終わる引用の場所（\" を逃がしとみなすと、引用が後ろまで続いて素通りする）
      'cd "C:\\Users\\x\\repo\\" && gh pr create --title "t" --body-file tmp/pr.md',
    ])
      assert.equal(jiraKeyDecision({ command, prBody: "", jiraKey: "DTE" }).block, true, command);
  });
});
