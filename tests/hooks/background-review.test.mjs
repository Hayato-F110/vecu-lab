// 裏の担当（サブエージェント）に任せた /code-review の扱いのテスト（docs/test-plans/DTE-54.md の A〜D）
// 対象：.claude/hooks/review-before-pr.mjs（数える側）と guard-long-foreground.mjs（会話の本体で呼ぶのを止める側）
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { after, before, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { JIRA_KEY } from "../../.claude/hooks/guard-jira-fields.mjs";
import { reviewDecision } from "../../.claude/hooks/review-before-pr.mjs";

const hookPath = (name) => fileURLToPath(new URL(`../../.claude/hooks/${name}.mjs`, import.meta.url));
const REPO = "C:/w/repo";
const BRANCH = "feature/DTE-99-x";
const RANGE = `origin/main...${BRANCH}`;
const TABLE = [
  "## 直しの証拠の表",
  "",
  "| コミット | どの指摘の直しか | 何が変わるか | 直しを戻すと落ちるテスト |",
  "| --- | --- | --- | --- |",
  "| abc123 | 1 | 見る範囲 | A-1 |",
].join("\n");

/** 同じ日の時刻。日付はどれも同じにして、時刻の前後だけを比べる */
const at = (time) => `2026-11-22T${time}Z`;
const FORKED = { success: true, commandName: "code-review", status: "forked", result: "(none)" };

const callLine = ({ id = "s1", start = at("12:00:00.000"), cwd = REPO, skill = "code-review", args = `high ${RANGE}`, type = "assistant" } = {}) => ({
  type,
  isSidechain: true,
  cwd,
  timestamp: start,
  message: { content: [{ type: "tool_use", id, name: "Skill", input: { skill, args } }] },
});
const resultLine = ({ id = "s1", end = at("12:07:00.000"), cwd = REPO, error = false, outcome = FORKED } = {}) => ({
  type: "user",
  isSidechain: true,
  cwd,
  timestamp: end,
  message: { content: [{ type: "tool_result", tool_use_id: id, is_error: error, content: "Skill completed" }] },
  ...(outcome === null ? {} : { toolUseResult: outcome }),
});
/** 裏の担当1つ分の記録：レビューを呼び、結果を受け取った形（実物の記録と同じ欄） */
const finished = (options = {}) => [callLine(options), resultLine(options)];

const bash = (command, time, cwd = REPO) => ({
  type: "assistant",
  cwd,
  timestamp: time,
  message: { content: [{ type: "tool_use", id: `b-${time}`, name: "Bash", input: { command } }] },
});

const decide = (agentEntries, extra = {}) =>
  reviewDecision({
    command: "gh pr create --body-file tmp/pr.md",
    cwd: REPO,
    placeDir: REPO,
    repoRoot: REPO,
    entries: [],
    diffFiles: ["ecu_b/a.c"],
    branch: BRANCH,
    branchStart: at("10:00:00"),
    lastCommit: at("11:00:00"),
    agentEntries,
    ...extra,
  });
const passes = (...args) => assert.equal(decide(...args).block, false);
const stops = (...args) => assert.equal(decide(...args).block, true);

describe("裏のレビュー：数えるもの・数えないもの", () => {
  test("A-1 最後のコミットのあとに始めて終わった、PR のブランチのレビューがあれば通す", () => {
    stops([]);
    passes([finished()]);
    passes([finished({ args: RANGE })]);
    passes([finished({ args: `max --include-nits ${RANGE}` })]);
    // 値を空白で区切る指定。値は、見る範囲ではない
    for (const value of ["5", "all", "default"]) passes([finished({ args: `high --max-findings ${value} ${RANGE}` })]);
    passes([finished({ skill: "/code-review" })]);
  });
  test("A-2 結果がない（途中で止まった・まだ動いている）ものは数えない", () => {
    stops([[callLine()]]);
  });
  test("A-3 結果がエラー、success が true でない、status が forked でない、toolUseResult がないものは数えない", () => {
    stops([finished({ error: true })]);
    stops([finished({ outcome: { ...FORKED, success: false } })]);
    stops([finished({ outcome: { ...FORKED, success: undefined } })]);
    stops([finished({ outcome: { ...FORKED, status: "async_launched" } })]);
    stops([finished({ outcome: { ...FORKED, status: undefined } })]);
    stops([finished({ outcome: null })]);
    stops([finished({ outcome: "Error: stopped" })]);
  });
  test("A-4 PR のブランチの全体を見ていないものは数えない", () => {
    for (const args of [
      "",
      "high",
      "origin/main...HEAD",
      BRANCH,
      "origin/main...feature/DTE-98-y",
      `${RANGE}2`,
      `origin/main...origin/${BRANCH}`,
      `${BRANCH}...${BRANCH}`,
      `${BRANCH}~1...${BRANCH}`,
      `origin/main..${BRANCH}`,
      `high ${RANGE} docs/a.md`,
      `high --max-findings docs/a.md ${RANGE}`,
      `high all ${RANGE}`,
    ])
      stops([finished({ args })]);
    stops([finished({ args: undefined, ...{} }).map((e) => JSON.parse(JSON.stringify(e).replace(/,"args":"[^"]*"/, "")))]);
  });
  test("A-5 報告の文だけのもの・ほかのスキルの成功は数えない", () => {
    const says = { type: "assistant", cwd: REPO, timestamp: at("12:00:00.000"), message: { content: [{ type: "text", text: `code-review ${RANGE} はレビュー済み。success: true` }] } };
    stops([[says]]);
    stops([finished({ skill: "simplify" })]);
    stops([finished({ skill: "security-review" })]);
  });
  test("A-6 tmp/ の中・別のリポジトリで呼んだものは数えない。同じリポジトリの作業場所なら数える", () => {
    stops([finished({ cwd: `${REPO}/tmp/try` })]);
    stops([finished({ cwd: `${REPO}/.claude/worktrees/DTE-99/tmp/try` })]);
    stops([finished({ cwd: "C:/w/other" })]);
    stops([finished({ cwd: "C:/w/repo2" })]);
    stops([finished()], { repoRoot: null });
    passes([finished({ cwd: `${REPO}/.claude/worktrees/DTE-99` })]);
    passes([finished({ cwd: "c:\\w\\repo" })]);
  });
  test("A-7 記録の写しの行を数えない。別の担当の記録の、同じ番号の結果と結び付けない", () => {
    stops([[callLine({ type: "api-request-blob" }), resultLine()]]);
    stops([[callLine()], [resultLine()]]);
  });
  test("A-8 裏のレビューの間に、本体が別のブランチでコミットしても、--head を付けた PR は通る", () => {
    const entries = [
      bash("git switch -c feature/DTE-98-y origin/main", at("12:01:00.000")),
      bash('git commit -m "DTE-98 y"', at("12:03:00.000")),
    ];
    passes([finished()], { entries, command: `gh pr create --head ${BRANCH} --body-file tmp/pr.md` });
  });
});

describe("裏のレビュー：始めた時刻で比べる", () => {
  test("B-1 始めた時刻 → コミット → 結果 の順なら止める。本体の記録にコミットがなくても、Git の時刻で止める", () => {
    const lastCommit = at("12:03:00");
    stops([finished()], { lastCommit });
    stops([finished()], { lastCommit, entries: [bash('git commit -m "x"', at("12:03:00.000"))] });
    // コミットのあとにもう1回レビューすれば通す
    passes([finished(), finished({ start: at("12:10:00.000"), end: at("12:15:00.000") })], { lastCommit });
  });
  test("B-2 コミットと同じ秒に始めたものは数えない。次の秒なら数える", () => {
    stops([finished({ start: at("11:00:00.900") })]);
    passes([finished({ start: at("11:00:01.000") })]);
  });
  test("B-3 最後のコミットの時刻・PR のブランチ・始めた時刻が分からなければ、数えない", () => {
    stops([finished()], { lastCommit: null });
    stops([finished()], { branch: null });
    stops([finished({ start: undefined }).map(({ timestamp, ...e }, i) => (i === 0 ? e : { ...e, timestamp }))]);
  });
  test("B-4 同じコマンドでコミットするなら、裏のレビューがあっても止める", () => {
    stops([finished()], { command: 'git commit -m "x" && gh pr create --body-file tmp/pr.md' });
  });
  test("B-5 レビューのあとに直した PR は、直しの証拠の表があれば通し、なければ止める", () => {
    const lastCommit = at("13:00:00");
    stops([finished()], { lastCommit });
    passes([finished()], { lastCommit, prBody: TABLE });
    // 数えないレビューは、表があっても「1回以上レビューした」にならない
    stops([[callLine()]], { lastCommit, prBody: TABLE });
    stops([finished({ args: "origin/main...feature/DTE-98-y" })], { lastCommit, prBody: TABLE });
  });
  test("B-6 ブランチの最初のコミットより前・同じ秒に始めたレビューだけなら、表があっても止める", () => {
    const extra = { lastCommit: at("13:00:00"), prBody: TABLE };
    stops([finished({ start: at("09:59:00.000"), end: at("10:05:00.000") })], extra);
    stops([finished({ start: at("10:00:00.500"), end: at("10:05:00.000") })], extra);
    passes([finished({ start: at("10:00:01.000"), end: at("10:05:00.000") })], extra);
  });
});

describe("会話の本体で呼ぶレビューを止める", () => {
  const run = (input) =>
    spawnSync(process.execPath, [hookPath("guard-long-foreground")], { input: JSON.stringify(input), encoding: "utf8" });
  const skill = (name, extra = {}) => run({ tool_name: "Skill", tool_input: { skill: name, args: RANGE }, ...extra });

  test("C-1 本体の code-review を止め、裏の担当に任せる書き方を示す", () => {
    for (const name of ["code-review", "plugin:code-review", "/code-review"]) {
      const r = skill(name);
      assert.equal(r.status, 2, name);
      for (const word of ["Agent", "run_in_background: true", "origin/main...", "待つ間に進める作業項目"]) assert.ok(r.stderr.includes(word), word);
    }
    // 番号が空なら、本体とみなす
    assert.equal(skill("code-review", { agent_id: "" }).status, 2);
  });
  test("C-2 裏の担当の中の code-review は通す", () => {
    assert.equal(skill("code-review", { agent_id: "a1", agent_type: "general-purpose" }).status, 0);
  });
  test("C-3 ほかのスキルは、本体でも通す", () => {
    for (const name of ["story", "simplify", "security-review", "my-code-review"]) assert.equal(skill(name).status, 0, name);
  });
  test("C-4 settings.json で、スキルの呼び出しに動くのは guard-long-foreground だけ（全部の道具に動くものを除く）", () => {
    const settings = JSON.parse(readFileSync(new URL("../../.claude/settings.json", import.meta.url), "utf8"));
    const forSkill = settings.hooks.PreToolUse.filter((e) => e.matcher !== "*" && new RegExp(`^(?:${e.matcher})$`).test("Skill"));
    assert.deepEqual(
      forSkill.flatMap((e) => e.hooks.map((h) => h.args[0].split("/").pop())),
      ["guard-long-foreground.mjs"],
    );
  });
  test("C-5 review-before-pr の止めた文は、裏の担当に任せる書き方を示す", () => {
    const { reason } = decide([]);
    for (const word of ["Agent", "run_in_background: true", "origin/main..."]) assert.ok(reason.includes(word), word);
  });
});

describe("review-before-pr を、裏の担当の記録のファイルで動かす", () => {
  const work = fileURLToPath(new URL(`../../tmp/hook-tests-bg-${process.pid}/`, import.meta.url)).replace(/\\/g, "/");
  // tmp/ の中のリポジトリで呼んだレビューは数えない決まりなので、いちばん上の場所の中の tmp/ だけを見ることも確かめる
  const repo = `${work}repo`;
  const git = (...args) => {
    const r = spawnSync("git", ["-C", repo, "-c", "user.name=t", "-c", "user.email=t@example.com", ...args], {
      encoding: "utf8",
      env: { ...process.env, GIT_COMMITTER_DATE: at("10:00:00"), GIT_AUTHOR_DATE: at("10:00:00") },
    });
    assert.equal(r.status, 0, r.stderr);
  };
  const run = (command = `gh pr create --body-file ${work}body.md`) =>
    spawnSync(process.execPath, [hookPath("review-before-pr")], {
      input: JSON.stringify({ tool_name: "Bash", tool_input: { command }, cwd: repo, transcript_path: `${work}log/now.jsonl` }),
      encoding: "utf8",
    });
  const jsonl = (entries) => `${entries.map((e) => JSON.stringify(e)).join("\n")}\n`;
  /** 会話 session の、裏の担当 agent の記録を書く */
  const write = (session, agent, text) => {
    mkdirSync(`${work}log/${session}/subagents`, { recursive: true });
    writeFileSync(`${work}log/${session}/subagents/${agent}`, text);
  };
  const clear = () => {
    for (const s of ["now", "before"]) rmSync(`${work}log/${s}`, { recursive: true, force: true });
  };

  before(() => {
    mkdirSync(`${repo}/ecu_b`, { recursive: true });
    mkdirSync(`${work}log`, { recursive: true });
    writeFileSync(`${work}body.md`, `Jira の作業項目：[${JIRA_KEY}-1]\n`);
    writeFileSync(`${work}log/now.jsonl`, "{}\n");
    git("init", "-q", "-b", "main");
    git("commit", "-q", "--allow-empty", "-m", "0");
    git("update-ref", "refs/remotes/origin/main", "HEAD");
    git("switch", "-q", "-c", BRANCH);
    writeFileSync(`${repo}/ecu_b/a.c`, "x = 1\n");
    git("add", "ecu_b/a.c");
    git("commit", "-q", "-m", "1");
  });
  after(() => rmSync(work, { recursive: true, force: true }));

  test("D-1 終わったレビューの記録があれば通り、途中で切れた記録なら終了コード 2", () => {
    clear();
    assert.equal(run().status, 2);
    write("now", "agent-a1.jsonl", jsonl([callLine({ cwd: repo })]));
    assert.equal(run().status, 2);
    write("now", "agent-a1.jsonl", jsonl(finished({ cwd: repo })));
    assert.equal(run().status, 0);
  });
  test("D-2 前の会話の記録も数える。フォルダがない・壊れた行・読めないものは、エラーで通さない", () => {
    clear();
    write("before", "agent-a1.jsonl", `${jsonl(finished({ cwd: repo }))}{"type":"assis`);
    assert.equal(run().status, 0);
    // 壊れた行だけ・担当の記録でない名前・フォルダの名前が .jsonl
    clear();
    write("now", "agent-a1.jsonl", "{壊れた code-review\nnull\n");
    write("now", "memo.jsonl", jsonl(finished({ cwd: repo })));
    mkdirSync(`${work}log/now/subagents/agent-dir.jsonl`, { recursive: true });
    assert.equal(run().status, 2);
    // subagents がファイル
    clear();
    mkdirSync(`${work}log/now`, { recursive: true });
    writeFileSync(`${work}log/now/subagents`, "x");
    assert.equal(run().status, 2);
  });
  test("C-6 担当の道具は、会話の本体の英語だけの文では止めない（本体の道具と、担当の報告は、今までどおり止める）", () => {
    writeFileSync(`${work}log/english.jsonl`, jsonl([{ type: "assistant", message: { content: [{ type: "text", text: "You have reached the usage limit for this session today." }] } }]));
    const reply = (extra) =>
      spawnSync(process.execPath, [hookPath("japanese-reply")], {
        input: JSON.stringify({ hook_event_name: "PreToolUse", tool_name: "Read", transcript_path: `${work}log/english.jsonl`, ...extra }),
        encoding: "utf8",
      }).status;
    assert.equal(reply({}), 2);
    assert.equal(reply({ agent_id: "" }), 2);
    assert.equal(reply({ agent_id: "a1" }), 0);
    assert.equal(reply({ agent_id: "a1", hook_event_name: "Stop" }), 2);
  });
  test("D-3 gh pr create でないコマンドと、文書だけの PR は、記録によらず通る", () => {
    clear();
    assert.equal(run("git status").status, 0);
    assert.equal(decide([], { diffFiles: ["docs/a.md"] }).block, false);
  });
});
