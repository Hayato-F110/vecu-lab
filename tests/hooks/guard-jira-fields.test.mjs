// Jira の作業項目の欄の抜けを止める Hook（.claude/hooks/guard-jira-fields.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import {
  findMissingJiraFields,
  findSprintAssignment,
  missingFieldsMessage,
  findSprintMove,
  JIRA_KEY,
} from "../../.claude/hooks/guard-jira-fields.mjs";
import { FIELDS } from "./project-settings.mjs";

describe("guard-jira-fields", () => {
  const base = { projectKey: JIRA_KEY, issueType: "ストーリー", assignee: { id: "a" }, parent: `${JIRA_KEY}-1`, priority: "High" };
  test("ポイント・期限・開始日がなければ止める", () => {
    assert.equal(findMissingJiraFields({ ...base, additional_fields: {} }).length, 3);
  });
  test("そろっていれば通す。よそのプロジェクトとエピックは見ない", () => {
    const ok = { [FIELDS.storyPoints]: 3, duedate: "2026-12-01", [FIELDS.startDate]: "2026-11-30" };
    assert.equal(findMissingJiraFields({ ...base, additional_fields: ok }).length, 0);
    // 別のプロジェクトのポイントの欄（このプロジェクトにはない）を使ったら止める
    assert.equal(findMissingJiraFields({ ...base, additional_fields: { ...ok, [FIELDS.wrongStoryPoints]: 3 } }).length, 1);
    assert.equal(findMissingJiraFields({ projectKey: "OTHER", additional_fields: {} }).length, 0);
    assert.equal(findMissingJiraFields({ ...base, issueType: "エピック", additional_fields: {} }).length, 0);
  });
  // createJiraIssue の今の書き方（fields の一覧。{id|key|name, value}）
  const list = [
    { id: FIELDS.storyPoints, value: 2 },
    { key: "duedate", value: "2026-12-09" },
    { id: FIELDS.startDate, value: "2026-12-09" },
  ];
  test("fields の一覧で3つの欄がそろっていれば通す（完了条件）", () => {
    assert.deepEqual(findMissingJiraFields({ ...base, fields: list }), []);
    // 欄の名前で書いても読む（大文字・小文字は区別しない）
    const byName = [
      { name: "Story point estimate", value: 2 },
      { name: "期限", value: "2026-12-09" },
      { name: "開始日", value: "2026-12-09" },
    ];
    assert.deepEqual(findMissingJiraFields({ ...base, fields: byName }), []);
    assert.deepEqual(
      findMissingJiraFields({ ...base, fields: [{ name: "due date", value: "2026-12-09" }, list[0], list[2]] }),
      [],
    );
  });
  for (const [i, label] of [
    [0, "ポイント"],
    [1, "期限"],
    [2, "開始日"],
  ])
    test(`fields の一覧で${label}が抜けていれば止める（完了条件）`, () => {
      const without = list.filter((_, n) => n !== i);
      const reasons = findMissingJiraFields({ ...base, fields: without });
      assert.equal(reasons.length, 1);
      assert.match(reasons[0], new RegExp(label));
      // 値が空でも抜けと同じ
      const blank = list.map((e, n) => (n === i ? { ...e, value: "" } : e));
      assert.equal(findMissingJiraFields({ ...base, fields: blank }).length, 1);
    });
  test("fields の一覧に使わないポイントの欄があれば止める", () => {
    assert.equal(findMissingJiraFields({ ...base, fields: [...list, { id: FIELDS.wrongStoryPoints, value: 3 }] }).length, 1);
  });
  test("fields の一覧にスプリントの欄があれば止める（完了条件）", () => {
    for (const entry of [
      { id: FIELDS.sprint, value: 15 },
      { name: "Sprint", value: 15 },
      { name: "スプリント", value: `${JIRA_KEY} Sprint 6` },
    ])
      assert.equal(findSprintAssignment({ ...base, fields: [...list, entry] }).length, 1, JSON.stringify(entry));
    // 空のスプリントの欄は「指定しない」
    assert.equal(findSprintAssignment({ ...base, fields: [...list, { id: FIELDS.sprint, value: null }] }).length, 0);
    assert.equal(findSprintAssignment({ ...base, fields: list }).length, 0);
  });
  // 名前「Story Points」は、このプロジェクトのポイントの欄（Story point estimate）と別の欄の名前。
  // ポイントの欄とみなさず、ポイントがないとして止める
  test("名前「Story Points」はポイントの欄とみなさない", () => {
    const reasons = findMissingJiraFields({ ...base, fields: [{ name: "Story Points", value: 3 }, list[1], list[2]] });
    assert.ok(reasons.some((r) => /ポイント/.test(r)), JSON.stringify(reasons));
  });
  // 同じ欄を2回書くと、後の値だけで判断していた（スプリントの値を空の値で隠せた）
  test("同じ欄が2回あれば止める", () => {
    const hidden = [...list, { id: FIELDS.sprint, value: 15 }, { id: FIELDS.sprint, value: null }];
    assert.equal(findSprintAssignment({ ...base, fields: hidden }).length, 1);
    // 名前と ID で同じ欄を2回書いても止める（エピックでも）
    const twice = [...list, { name: "期限", value: "2026-12-10" }];
    assert.ok(findMissingJiraFields({ ...base, fields: twice }).some((r) => /2回/.test(r)));
    const epicHidden = [{ name: "Sprint", value: 15 }, { id: FIELDS.sprint, value: "" }];
    assert.equal(findSprintAssignment({ ...base, issueType: "エピック", fields: epicHidden }).length, 1);
  });
  // 空白だけの文字列・空の配列・空のオブジェクトも、抜けと同じ
  test("空白だけ・空の配列・空のオブジェクトの値は抜けとみなす", () => {
    for (const value of ["  ", [], {}]) {
      const blank = list.map((e, n) => (n === 1 ? { ...e, value } : e));
      assert.equal(findMissingJiraFields({ ...base, fields: blank }).length, 1, JSON.stringify(value));
    }
  });
  // 汎用の書き込み（executeWrite）の inputs に fields の一覧の形でスプリントを入れても止める
  test("汎用の書き込みの fields の一覧のスプリントも止める", () => {
    for (const entry of [
      { name: "Sprint", value: 15 },
      { id: FIELDS.sprint, value: 15 },
    ])
      assert.equal(
        findSprintMove("mcp__x__executeWrite", {
          name: "createJiraIssue",
          inputs: { projectKey: JIRA_KEY, fields: [...list, entry] },
        }).length,
        1,
        JSON.stringify(entry),
      );
    // 空のスプリントは通す
    assert.equal(
      findSprintMove("mcp__x__executeWrite", {
        name: "createJiraIssue",
        inputs: { projectKey: JIRA_KEY, fields: [...list, { name: "Sprint", value: null }] },
      }).length,
      0,
    );
  });
  // 欄の指定（id・key・name）の空の値・前後の空白・大文字小文字の違いですり抜けない
  test("欄の指定の空の値・空白・大文字小文字ですり抜けない", () => {
    for (const entry of [
      { id: "", name: "Sprint", value: 15 },
      { name: " Sprint ", value: 15 },
      { id: FIELDS.storyPoints, name: "Sprint", value: 15 },
    ])
      assert.equal(findSprintAssignment({ ...base, fields: [...list, entry] }).length, 1, JSON.stringify(entry));
    const twice = [...list, { id: FIELDS.startDate.toUpperCase(), value: "" }];
    assert.ok(findMissingJiraFields({ ...base, fields: twice }).some((r) => /2回/.test(r)));
    // 同じ欄を id と name の両方で指定した1件は、2回とみなさない
    const both = [{ id: FIELDS.storyPoints, name: "Story point estimate", value: 2 }, list[1], list[2]];
    assert.deepEqual(findMissingJiraFields({ ...base, fields: both }), []);
  });
  test("止める文は、今の書き方（fields）を案内する", () => {
    const message = missingFieldsMessage(["期限（duedate） がない"]);
    assert.match(message, /fields の一覧/);
    // 今の道具では渡せない、前の書き方は案内しない
    assert.doesNotMatch(message, /additional_fields/);
  });
  test("スプリントに入れる操作を止める（入れるのはオーナー）", () => {
    assert.equal(findSprintAssignment({ ...base, assignToSprint: 12 }).length, 1);
    assert.equal(
      findSprintMove("mcp__x__editJiraIssue", { issueIdOrKey: `${JIRA_KEY}-3`, fields: { sprint: 1 } }).length,
      1,
    );
    assert.equal(findSprintMove("mcp__x__editJiraIssue", { issueIdOrKey: "OTHER-3", fields: { sprint: 1 } }).length, 0);
  });
});
