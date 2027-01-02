// 汎用の書き込み（executeWrite）で作業項目を作るときも、欄の抜けを止める Hook（.claude/hooks/guard-jira-fields.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { createInputOf, JIRA_KEY } from "../../.claude/hooks/guard-jira-fields.mjs";
import { FIELDS } from "./project-settings.mjs";

const hook = (name) => fileURLToPath(new URL(`../../.claude/hooks/${name}`, import.meta.url));
const runHook = (name, input, env = {}) =>
  spawnSync(process.execPath, [hook(name)], {
    input: JSON.stringify(input),
    encoding: "utf8",
    env: { ...process.env, ...env },
  });

const FULL = [
  { id: FIELDS.storyPoints, value: 2 },
  { key: "duedate", value: "2026-12-12" },
  { id: FIELDS.startDate, value: "2026-12-12" },
  { name: "担当者", value: { id: "a" } },
  { name: "親", value: `${JIRA_KEY}-1` },
  { name: "優先度", value: "High" },
];
const viaExecute = (inputs, name = "createJiraIssue") => ({
  tool_name: "mcp__claude_ai_Atlassian_MCP__executeWrite",
  tool_input: { name, cloudId: "x", inputs },
});

describe("guard-jira-fields：executeWrite で作業項目を作る", () => {
  test("作る操作の入力を取り出す：createJiraIssue はそのまま、executeWrite は inputs", () => {
    const input = { projectKey: JIRA_KEY, issueType: "Task", fields: FULL };
    assert.deepEqual(createInputOf("mcp__x__createJiraIssue", input), input);
    assert.deepEqual(createInputOf("mcp__x__executeWrite", { name: "createJiraIssue", inputs: input }), input);
    assert.deepEqual(createInputOf("mcp__x__executeWrite", { name: " CreateJiraIssue ", inputs: input }), input);
  });
  test("3：作業項目を作る操作ではない（リンク・コメントなど）は取り出さない", () => {
    for (const name of ["createJiraIssueLink", "createJiraIssueRemoteIssueLink", "addCommentToJiraIssue"])
      assert.equal(createInputOf("mcp__x__executeWrite", { name, inputs: { projectKey: JIRA_KEY } }), null, name);
    assert.equal(createInputOf("mcp__x__editJiraIssue", { projectKey: JIRA_KEY }), null);
  });
  test("1：ポイントが抜けた作業項目を作ると止める", () => {
    const r = runHook("guard-jira-fields.mjs", viaExecute({ projectKey: JIRA_KEY, issueType: "Task", fields: FULL.slice(1) }));
    assert.equal(r.status, 2);
    assert.match(r.stderr, /ポイント/);
  });
  test("2：欄がそろった作業項目は通す。よそのプロジェクト・エピックも通す", () => {
    assert.equal(runHook("guard-jira-fields.mjs", viaExecute({ projectKey: JIRA_KEY, issueType: "Task", fields: FULL })).status, 0);
    assert.equal(runHook("guard-jira-fields.mjs", viaExecute({ projectKey: "OTHER", issueType: "Task" })).status, 0);
    assert.equal(runHook("guard-jira-fields.mjs", viaExecute({ projectKey: JIRA_KEY, issueType: "Epic", assignee: { id: "a" }, priority: "High" })).status, 0);
  });
  test("3：作業項目を作る操作ではない executeWrite は通す", () => {
    const r = runHook("guard-jira-fields.mjs", viaExecute({ inwardIssue: `${JIRA_KEY}-1`, outwardIssue: `${JIRA_KEY}-2` }, "createJiraIssueLink"));
    assert.equal(r.status, 0);
  });
  test("4：形が読めない作業項目の作成（inputs がない・プロジェクトのキーが読めない）は止める", () => {
    for (const inputs of [undefined, "壊れた", { project: { key: JIRA_KEY }, issueType: "Task" }]) {
      const r = runHook("guard-jira-fields.mjs", viaExecute(inputs));
      assert.equal(r.status, 2, JSON.stringify(inputs));
      assert.match(r.stderr, /読めない/);
    }
  });
  test("6：executeWrite で作るときも、スプリントの指定を止める", () => {
    const r = runHook("guard-jira-fields.mjs", viaExecute({ projectKey: JIRA_KEY, issueType: "Task", fields: FULL, assignToSprint: 46 }));
    assert.equal(r.status, 2);
    assert.match(r.stderr, /スプリント/);
  });
  test("11：fields のスプリントと欄の抜けを、1つの文でまとめて伝える", () => {
    const fields = [{ name: "Sprint", value: 46 }, { key: "duedate", value: "2026-12-12" }];
    const r = runHook("guard-jira-fields.mjs", viaExecute({ projectKey: JIRA_KEY, issueType: "Task", fields }));
    assert.equal(r.status, 2);
    assert.match(r.stderr, /スプリント/);
    assert.match(r.stderr, /ポイント/);
  });
  test("12：前後に空白のあるキーは見る。数字だけのキー（プロジェクトの ID）は読めないとして止める", () => {
    const spaced = runHook("guard-jira-fields.mjs", viaExecute({ projectKey: ` ${JIRA_KEY} `, issueType: "Task" }));
    assert.equal(spaced.status, 2);
    assert.match(spaced.stderr, /ポイント/);
    const numeric = runHook("guard-jira-fields.mjs", viaExecute({ projectKey: "10001", issueType: "Task" }));
    assert.equal(numeric.status, 2);
    assert.match(numeric.stderr, /読めない/);
  });
  test("13：作業項目を作るらしい知らない操作（createJiraIssues など）は、読めないとして止める", () => {
    for (const name of ["createJiraIssues", "bulkCreateJiraIssue"]) {
      const r = runHook("guard-jira-fields.mjs", viaExecute({ projectKey: JIRA_KEY, issueType: "Task", fields: FULL }, name));
      assert.equal(r.status, 2, name);
      assert.match(r.stderr, /読めない/, name);
    }
  });
});
