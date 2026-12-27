// Jira の道具の今の書き方（sprint・transition・targetStatus のオブジェクト、fields の一覧）でも Hook がすり抜けないこと。
// 担当者・親・優先度の抜けも止めること（オーナーの決定）
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { asTransition, doneDecision } from "../../.claude/hooks/guard-done-evidence.mjs";
import {
  findMissingJiraFields,
  findSprintAssignment,
  findSprintMove,
  JIRA_KEY,
} from "../../.claude/hooks/guard-jira-fields.mjs";
import { DONE, FIELDS } from "./project-settings.mjs";

const KEY = `${JIRA_KEY}-1`;
const FULL = {
  projectKey: JIRA_KEY,
  issueType: "ストーリー",
  assignee: { id: "a" },
  parent: `${JIRA_KEY}-9`,
  priority: "High",
  fields: [
    { id: FIELDS.storyPoints, value: 2 },
    { key: "duedate", value: "2026-12-24" },
    { id: FIELDS.startDate, value: "2026-12-22" },
  ],
};

describe("guard-jira-fields：今の書き方でスプリントに入れる操作も止める", () => {
  test("作るときの sprint", () => {
    for (const sprint of [{ id: "52" }, { name: "DTE Sprint 1" }, { state: "active" }])
      assert.equal(findSprintAssignment({ ...FULL, sprint }).length, 1, JSON.stringify(sprint));
    assert.equal(findSprintAssignment(FULL).length, 0);
  });
  test("作るときの、query で指したスプリントの欄", () => {
    const fields = [...FULL.fields, { query: "Sprint", value: 52 }];
    assert.equal(findSprintAssignment({ ...FULL, fields }).length, 1);
  });
  test("遷移の sprint。バックログへ戻す操作と、状態だけの遷移は通す", () => {
    const move = (rest) => findSprintMove("mcp__x__transitionJiraIssue", { issueIdOrKey: KEY, ...rest }).length;
    assert.equal(move({ sprint: { id: "52" }, board: { id: "69" } }), 1);
    assert.equal(move({ fields: [{ name: "Sprint", value: 52 }] }), 1);
    assert.equal(move({ assignToBacklog: true }), 0);
    assert.equal(move({ transition: { id: "21" } }), 0);
  });
  test("編集の fields の一覧。空にするのとほかの欄は通す", () => {
    const edit = (fields) => findSprintMove("mcp__x__editJiraIssue", { issueIdOrKey: KEY, fields }).length;
    assert.equal(edit([{ id: FIELDS.sprint, value: 52 }]), 1);
    assert.equal(edit([{ name: "スプリント", value: 52 }]), 1);
    assert.equal(edit([{ id: FIELDS.sprint, value: null }]), 0);
    assert.equal(edit([{ id: "priority", value: { name: "High" } }]), 0);
  });
});

describe("guard-jira-fields：担当者・親・優先度", () => {
  test("そろっていれば通す。欄の一覧で書いても読む", () => {
    assert.deepEqual(findMissingJiraFields(FULL), []);
    const { assignee, parent, priority, ...rest } = FULL;
    const fields = [
      ...FULL.fields,
      { name: "担当者", value: assignee },
      { name: "親", value: parent },
      { name: "優先度", value: priority },
    ];
    assert.deepEqual(findMissingJiraFields({ ...rest, fields }), []);
  });
  for (const [key, label] of [["assignee", "担当者"], ["parent", "親"], ["priority", "優先度"]])
    test(`${label}がなければ止める`, () => {
      for (const value of [undefined, "", {}]) {
        const reasons = findMissingJiraFields({ ...FULL, [key]: value });
        assert.equal(reasons.length, 1, JSON.stringify(value));
        assert.match(reasons[0], new RegExp(label));
      }
    });
  test("エピックは担当者と優先度だけを求める（親・ポイント・期限は求めない）", () => {
    const epic = { projectKey: JIRA_KEY, issueType: "エピック", assignee: { id: "a" }, priority: "High" };
    assert.deepEqual(findMissingJiraFields(epic), []);
    assert.equal(findMissingJiraFields({ projectKey: JIRA_KEY, issueType: "エピック" }).length, 2);
  });
});

describe("guard-done-evidence：今の書き方で完了に移す操作も見る", () => {
  const decide = (name, input) => {
    const t = asTransition(name, input);
    return t === null ? null : doneDecision(t, []);
  };
  test("transitionJiraIssue の targetStatus と transition", () => {
    for (const rest of [
      { targetStatus: { name: "完了" } },
      { targetStatus: { id: DONE } },
      { transition: { id: DONE } },
      { transition: { id: "21" }, targetStatus: { name: "Done" } },
    ])
      assert.notEqual(decide("mcp__x__transitionJiraIssue", { issueIdOrKey: KEY, ...rest }), null, JSON.stringify(rest));
    assert.equal(decide("mcp__x__transitionJiraIssue", { issueIdOrKey: KEY, targetStatus: { name: "進行中" } }), null);
  });
  test("executeWrite の targetStatus", () => {
    const inputs = { issueIdOrKey: KEY, targetStatus: { name: "完了" } };
    assert.notEqual(decide("mcp__x__executeWrite", { name: "transitionJiraIssue", inputs }), null);
  });
  test("editJiraIssue の fields の一覧の状態・解決", () => {
    const edit = (fields) => decide("mcp__x__editJiraIssue", { issueIdOrKey: KEY, fields });
    assert.notEqual(edit([{ name: "解決状況", value: "完了" }]), null);
    assert.notEqual(edit([{ id: "status", value: DONE }]), null);
    assert.equal(edit([{ id: "priority", value: { name: "High" } }]), null);
  });
});
