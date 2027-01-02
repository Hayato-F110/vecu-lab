// レビューのない PR を止める Hook（.claude/hooks/review-before-pr.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, rmSync, utimesSync, writeFileSync } from "node:fs";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { JIRA_KEY } from "../../.claude/hooks/guard-jira-fields.mjs";
import {
  hasFixEvidenceTable,
  pastTranscripts,
  prBodyOf,
  reviewDecision,
  reviewTarget,
} from "../../.claude/hooks/review-before-pr.mjs";

describe("review-before-pr：最後のレビューのあとの直しと、直しの証拠の表", () => {
  const CWD = "C:/w/repo";
  const review = (id, timestamp = "2026-11-22T10:00:00Z") => [
    { cwd: CWD, timestamp, message: { content: [{ type: "tool_use", id, name: "Skill", input: { skill: "code-review" } }] } },
    { cwd: CWD, timestamp, message: { content: [{ type: "tool_result", tool_use_id: id, is_error: false, content: "ok" }] } },
  ];
  // このブランチの最初のコミットの時刻（これよりあとのレビューだけを、表での例外に数える）
  const branchStart = "2026-11-22T09:00:00Z";
  const commit = { cwd: CWD, message: { content: [{ type: "tool_use", id: "c", name: "Bash", input: { command: 'git commit -m "x"' } }] } };
  const base = { command: "gh pr create --body-file tmp/pr-body.md", cwd: CWD, diffFiles: [".claude/hooks/x.mjs"] };
  const TABLE = [
    "## 直しの証拠の表",
    "",
    "| コミット | どの指摘の直しか | 何が変わるか | 直しを戻すと落ちるテスト |",
    "| --- | --- | --- | --- |",
    "| abc123 | 2 回目の 1 | 完了の名前を広く見る | 指摘の直しのテスト |",
  ].join("\n");

  test("最後のコミットのあとにレビューがあれば通す", () => {
    assert.equal(reviewDecision({ ...base, entries: [commit, ...review("r1")] }).block, false);
  });
  test("レビューのあとに直したら止める。直しの証拠の表があれば通す", () => {
    const entries = [...review("r1"), commit];
    assert.equal(reviewDecision({ ...base, entries, branchStart }).block, true);
    assert.equal(reviewDecision({ ...base, entries, prBody: TABLE, branchStart }).block, false);
  });
  test("レビューを1回もしていなければ、表があっても止める", () => {
    assert.equal(reviewDecision({ ...base, entries: [commit], prBody: TABLE, branchStart }).block, true);
  });
  test("前の PR のときのレビュー（ブランチの最初のコミットより前）は数えない", () => {
    const entries = [...review("old", "2026-11-22T08:00:00Z"), commit];
    assert.equal(reviewDecision({ ...base, entries, prBody: TABLE, branchStart }).block, true);
    // ブランチの始まりが分からないときは、表での例外を使わない
    assert.equal(reviewDecision({ ...base, entries: [...review("r1"), commit], prBody: TABLE }).block, true);
  });
  test("表の見分け：見出しだけ・列が違う・中身の行がないものは表とみなさない", () => {
    assert.equal(hasFixEvidenceTable(TABLE), true);
    assert.equal(hasFixEvidenceTable("## 直しの証拠の表\n\nなし"), false);
    assert.equal(hasFixEvidenceTable("## 直しの証拠の表\n\n| 項目 | 結果 |\n| --- | --- |\n| a | b |"), false);
    assert.equal(hasFixEvidenceTable(TABLE.split("\n").slice(0, 4).join("\n")), false);
    // コードブロックの中の見本の表は数えない
    assert.equal(hasFixEvidenceTable(["```markdown", TABLE, "```"].join("\n")), false);
  });
  test("PR の説明を --body-file と --body から読む", () => {
    // 場所は大文字と小文字をそのまま使う（大文字と小文字を区別する OS でも読めるように）
    assert.equal(prBodyOf("gh pr create --body-file tmp/b.md", CWD, (f) => `read:${f}`), "read:C:/w/repo/tmp/b.md");
    // 前にある git commit -F（コミットの文のファイル）を、PR の説明と取り違えない
    assert.equal(
      prBodyOf("git commit -F tmp/msg.txt && gh pr create --body-file tmp/pr.md", CWD, (f) => `read:${f}`),
      "read:C:/w/repo/tmp/pr.md",
    );
    assert.equal(prBodyOf('gh pr create --title t --body "本文"', CWD), "本文");
    assert.equal(prBodyOf("gh pr create --fill", CWD), "");
  });

  // git の時刻（実行した時刻）とは、レビューの結果の時刻で比べる。呼び出しの時刻は「書いた時刻」で、
  // コミットと同じ返答で続けて呼ぶと、実行の順と逆になる
  describe("コミットと同じ返答で呼んだレビュー", () => {
    const BRANCH = "feature/DTE-99-x";
    const timed = (called, done) => {
      const [call, result] = review("same", called);
      return [call, { ...result, timestamp: done }].map((e) => ({ ...e, gitBranch: BRANCH }));
    };
    // ブランチの最初のコミットは 09:00:00。呼び出しがその2秒前だった実例がある
    const sameReply = timed("2026-11-22T08:59:58Z", "2026-11-22T09:00:05Z");
    const past = (entries, extra = {}) =>
      reviewDecision({ ...base, entries: [], branchStart, branch: BRANCH, lastCommit: branchStart, pastEntries: [entries], ...extra }).block;

    test("A1 呼び出しが最初のコミットの2秒前でも、結果がそのあとなら、レビュー済みと数える", () => {
      const entries = [commit, ...sameReply, commit];
      assert.equal(reviewDecision({ ...base, entries, prBody: TABLE, branchStart }).block, false);
      // 表がなければ、今までどおり止める
      assert.equal(reviewDecision({ ...base, entries, branchStart }).block, true);
    });
    test("A2 前の会話でも、結果が最後のコミットのあとなら、表がなくても通す", () => {
      assert.equal(past(sameReply), false);
    });
    test("A3 結果もコミットより前なら、数えない", () => {
      const before = timed("2026-11-22T08:59:50Z", "2026-11-22T08:59:58Z");
      assert.equal(reviewDecision({ ...base, entries: [...before, commit], prBody: TABLE, branchStart }).block, true);
      assert.equal(past(before, { prBody: TABLE }), true);
    });
    test("A4 レビューのすぐあとに同じ返答でブランチを切り替えたら、結果が切り替えの呼び出しよりあとでも数えない", () => {
      const reviewed = timed("2026-11-22T12:00:00Z", "2026-11-22T12:00:05Z");
      const sw = {
        cwd: CWD,
        gitBranch: BRANCH,
        timestamp: "2026-11-22T12:00:01Z",
        message: { content: [{ type: "tool_use", id: "s", name: "Bash", input: { command: "git switch feature/DTE-98-y" } }] },
      };
      assert.equal(past(reviewed), false);
      // 切り替えが今の会話にあっても、前の会話にあっても同じ
      assert.equal(past(reviewed, { entries: [sw] }), true);
      assert.equal(past(reviewed, { pastEntries: [reviewed, [sw]] }), true);
    });
    test("A5 結果の時刻が分からないレビューは数えない", () => {
      const noTime = timed("2026-11-22T10:00:00Z", undefined);
      assert.equal(reviewDecision({ ...base, entries: [...noTime, commit], prBody: TABLE, branchStart }).block, true);
      assert.equal(past(noTime, { prBody: TABLE }), true);
    });
    // git の時刻は秒で切り捨てる。09:00:00.800 のコミットは 09:00:00 になるので、
    // 09:00:00.300 に出た結果を「コミットのあと」とみなすと、レビューのあとの直しを通してしまう
    test("A6 結果がコミットと同じ秒の中なら、コミットのあとと数えない（git の時刻は秒で切り捨て）", () => {
      const sameSecond = timed("2026-11-22T08:59:50Z", "2026-11-22T09:00:00.300Z");
      // 最後のコミット（09:00:00）と同じ秒：表がなければ止める
      assert.equal(past(sameSecond), true);
      // ブランチの最初のコミットと同じ秒：表があっても、このブランチのレビューと数えない
      assert.equal(past(sameSecond, { prBody: TABLE }), true);
      assert.equal(reviewDecision({ ...base, entries: [...sameSecond, commit], prBody: TABLE, branchStart }).block, true);
      // 次の秒に出た結果は数える
      const nextSecond = timed("2026-11-22T08:59:50Z", "2026-11-22T09:00:01Z");
      assert.equal(past(nextSecond), false);
    });
  });

  // 前の会話の記録でも、記録の中の順で比べる
  describe("レビューの途中のコミット・同じ時刻の切り替え", () => {
    const BRANCH = "feature/DTE-99-x";
    const line = (timestamp, content, cwd = CWD) => ({ cwd, gitBranch: BRANCH, timestamp, message: { content: [content] } });
    const call = (id, at) => line(at, { type: "tool_use", id, name: "Skill", input: { skill: "code-review" } });
    const result = (id, at) => line(at, { type: "tool_result", tool_use_id: id, is_error: false, content: "ok" });
    const commitAt = (at, cwd = CWD) => line(at, { type: "tool_use", id: `c${at}`, name: "Bash", input: { command: 'git commit -m "x"' } }, cwd);
    const switchAt = (at) => line(at, { type: "tool_use", id: `s${at}`, name: "Bash", input: { command: `git switch ${BRANCH}` } });
    // git の最後のコミットは 12:00:02（記録のコミットの呼び出しの1秒後に実行された）
    const decide = (lists, extra = {}) =>
      reviewDecision({ ...base, entries: [], branchStart, branch: BRANCH, lastCommit: "2026-11-22T12:00:02Z", pastEntries: lists, ...extra }).block;

    test("A1 レビューの呼び出し → コミット → レビューの結果の順なら、レビュー済みと数えず止める", () => {
      const list = [call("r", "2026-11-22T12:00:00Z"), commitAt("2026-11-22T12:00:01Z"), result("r", "2026-11-22T12:00:10Z")];
      assert.equal(decide([list]), true);
    });
    test("A2 コミット → レビューの呼び出し → 結果なら通す", () => {
      const list = [commitAt("2026-11-22T12:00:01Z"), call("r", "2026-11-22T12:00:01Z"), result("r", "2026-11-22T12:00:10Z")];
      assert.equal(decide([list]), false);
    });
    test("A3 A1 のあとに、もう1回レビューしたら通す", () => {
      const list = [
        call("r", "2026-11-22T12:00:00Z"),
        commitAt("2026-11-22T12:00:01Z"),
        result("r", "2026-11-22T12:00:10Z"),
        call("r2", "2026-11-22T12:01:00Z"),
        result("r2", "2026-11-22T12:01:05Z"),
      ];
      assert.equal(decide([list]), false);
    });
    test("A4 間のコミットがほかの場所なら、レビューを数える", () => {
      const list = [call("r", "2026-11-22T12:00:00Z"), commitAt("2026-11-22T12:00:01Z", "C:/w/other"), result("r", "2026-11-22T12:00:10Z")];
      assert.equal(decide([list]), false);
    });
    test("B1 裏で動く形のレビュー（結果が始めた時刻）のあとにコミットしたら、表がなければ止める", () => {
      const list = [call("r", "2026-11-22T11:59:00Z"), result("r", "2026-11-22T11:59:00.500Z"), commitAt("2026-11-22T12:00:01Z")];
      assert.equal(decide([list]), true);
      assert.equal(decide([list], { prBody: TABLE }), false);
    });
    test("C1 同じ記録で、切り替えとレビューの呼び出しが同じ時刻、順は切り替えが先なら、数えて通す", () => {
      const list = [switchAt("2026-11-22T12:05:00Z"), call("r", "2026-11-22T12:05:00Z"), result("r", "2026-11-22T12:05:05Z")];
      assert.equal(decide([list]), false);
    });
    test("C2 同じ時刻で、順がレビューが先（レビュー → 切り替え）なら、数えずに止める", () => {
      const list = [call("r", "2026-11-22T12:05:00Z"), switchAt("2026-11-22T12:05:00Z"), result("r", "2026-11-22T12:05:05Z")];
      assert.equal(decide([list]), true);
    });
    test("A5 ブランチ名つきのレビューのあと、別のブランチへ切り替えてしたコミットは、そのレビューを古くしない", () => {
      const named = (id, at) =>
        line(at, { type: "tool_use", id, name: "Skill", input: { skill: "code-review", args: `origin/main...${BRANCH}` } });
      const toOther = line("2026-11-22T12:00:20Z", { type: "tool_use", id: "so", name: "Bash", input: { command: "git switch feature/DTE-98-y" } });
      const list = [named("r", "2026-11-22T12:00:03Z"), result("r", "2026-11-22T12:00:10Z"), toOther, commitAt("2026-11-22T12:00:30Z")];
      assert.equal(decide([list]), false);
      // 切り替えずに同じ場所でコミットしたら、今までどおり止める
      assert.equal(decide([[named("r", "2026-11-22T12:00:03Z"), result("r", "2026-11-22T12:00:10Z"), commitAt("2026-11-22T12:00:30Z")]]), true);
    });
    test("A6 1つの記録の行に「レビューの呼び出し → コミット」が並ぶと、止める", () => {
      const both = (at, order) => {
        const review = { type: "tool_use", id: "r", name: "Skill", input: { skill: "code-review" } };
        const commitUse = { type: "tool_use", id: "c", name: "Bash", input: { command: 'git commit -m "x"' } };
        return { cwd: CWD, gitBranch: BRANCH, timestamp: at, message: { content: order === "review-first" ? [review, commitUse] : [commitUse, review] } };
      };
      assert.equal(decide([[both("2026-11-22T12:00:01Z", "review-first"), result("r", "2026-11-22T12:00:10Z")]]), true);
      // 逆の並び（コミット → レビュー）なら通す
      assert.equal(decide([[both("2026-11-22T12:00:01Z", "commit-first"), result("r", "2026-11-22T12:00:10Z")]]), false);
      // 今の会話の記録でも同じ
      const now = (order) => reviewDecision({ ...base, entries: [both("2026-11-22T12:00:01Z", order), result("r", "2026-11-22T12:00:10Z")] }).block;
      assert.equal(now("review-first"), true);
      assert.equal(now("commit-first"), false);
    });
    test("A7 失敗したコミットの呼び出し（検査が落ちた・Hook に止められた）は、レビューを古くしない", () => {
      const failedCommit = commitAt("2026-11-22T12:00:30Z");
      const failedResult = line("2026-11-22T12:00:31Z", { type: "tool_result", tool_use_id: failedCommit.message.content[0].id, is_error: true, content: "ruff: 1 error" });
      const okResult = { ...failedResult, message: { content: [{ ...failedResult.message.content[0], is_error: false }] } };
      const reviewed = [call("r", "2026-11-22T12:00:03Z"), result("r", "2026-11-22T12:00:10Z")];
      assert.equal(decide([[...reviewed, failedCommit, failedResult]]), false);
      // 成功したコミットなら、今までどおり止める
      assert.equal(decide([[...reviewed, failedCommit, okResult]]), true);
      // 結果のないコミットの呼び出し（記録が途中で切れた）は、した側に倒す（止める）
      assert.equal(decide([[...reviewed, failedCommit]]), true);
    });
    test("C3 切り替えとレビューが別の記録で同じ時刻なら、数えずに止める", () => {
      const reviewed = [call("r", "2026-11-22T12:05:00Z"), result("r", "2026-11-22T12:05:05Z")];
      assert.equal(decide([reviewed, [switchAt("2026-11-22T12:05:00Z")]]), true);
    });
  });

  // 前の会話のレビューも数える。最後のコミットの時刻は git から読む（lastCommit）
  describe("前の会話のレビュー", () => {
    const BRANCH = "feature/DTE-99-x";
    const lastCommit = "2026-11-22T11:00:00Z";
    const past = ({ cwd = CWD, at = "2026-11-22T12:00:00Z", gitBranch = BRANCH, error = false } = {}) => [
      { cwd, gitBranch, timestamp: at, message: { content: [{ type: "tool_use", id: "p", name: "Skill", input: { skill: "code-review" } }] } },
      { cwd, gitBranch, timestamp: at, message: { content: [{ type: "tool_result", tool_use_id: "p", is_error: error, content: "ok" }] } },
    ];
    const decide = (pastEntries, extra = {}) =>
      reviewDecision({ ...base, entries: [], branchStart, branch: BRANCH, lastCommit, pastEntries: [pastEntries], ...extra }).block;

    test("最後のコミットのあとに前の会話でレビューしていれば、表がなくても通す", () => {
      assert.equal(decide(past()), false);
    });
    test("前の会話のレビューのあとにコミットがあれば止める。表があれば通す", () => {
      const before = past({ at: "2026-11-22T10:00:00Z" });
      assert.equal(decide(before), true);
      assert.equal(decide(before, { prBody: TABLE }), false);
    });
    test("ブランチの最初のコミットより前のレビューは、表があっても数えない", () => {
      assert.equal(decide(past({ at: "2026-11-22T08:00:00Z" }), { prBody: TABLE }), true);
    });
    test("ほかの作業場所のレビューは数えない", () => {
      assert.equal(decide(past({ cwd: "C:/w/repo/.claude/worktrees/b" }), { prBody: TABLE }), true);
    });
    test("同じ場所でも、ほかのブランチのレビューは数えない（元の場所はブランチを切り替えて使う）", () => {
      assert.equal(decide(past({ gitBranch: "feature/DTE-98-y" }), { prBody: TABLE }), true);
    });
    test("作業場所（worktree）では、記録のブランチ名がずれていても、その場所のレビューを数える", () => {
      const cwd = "C:/w/repo/.claude/worktrees/x";
      assert.equal(decide(past({ cwd, gitBranch: "main" }), { cwd }), false);
    });
    test("失敗したレビューは数えない", () => {
      assert.equal(decide(past({ error: true }), { prBody: TABLE }), true);
    });
    test("ブランチの始まり・最後のコミットの時刻・ブランチ名が分からなければ、前の会話のレビューで通さない", () => {
      assert.equal(decide(past(), { branchStart: null }), true);
      assert.equal(decide(past(), { lastCommit: null }), true);
      assert.equal(decide(past(), { branch: null }), true);
      const cwd = "C:/w/repo/.claude/worktrees/x";
      assert.equal(decide(past({ cwd }), { cwd, branch: null }), true);
    });
    test("同じコマンドでコミットするなら、前の会話のレビューだけでは通さない", () => {
      assert.equal(decide(past(), { command: 'git commit -m "x" && gh pr create --fill' }), true);
    });
    test("この会話でレビューのあとにコミットしたら（git の時刻が新しい）、前の会話のレビューでは通さない", () => {
      assert.equal(decide(past(), { entries: [commit], lastCommit: "2026-11-22T13:00:00Z" }), true);
    });
    test("この会話のコミットがほかのブランチだけなら（git の時刻が古いまま）、前の会話のレビューで通す", () => {
      assert.equal(decide(past(), { entries: [commit] }), false);
    });
    test("記録の重複の行（api-request-blob）は、コミットにもレビューにも数えない", () => {
      const blob = (entry) => ({ ...entry, type: "api-request-blob", cwd: undefined, timestamp: undefined });
      const typed = (list) => list.map((e) => ({ ...e, type: "assistant" }));
      // コミット → レビューのあとに、同じコミットの重複の行
      assert.equal(reviewDecision({ ...base, entries: [...typed([commit, ...review("r1")]), blob(commit)] }).block, false);
      // レビュー → コミットのあとに、同じレビューの重複の行
      assert.equal(reviewDecision({ ...base, entries: [...typed([...review("r1"), commit]), blob(review("r1")[0])] }).block, true);
    });
    test("2つの記録に同じ id があっても、結果を取り違えない", () => {
      const failed = past({ error: true, at: "2026-11-22T12:30:00Z" });
      assert.equal(
        reviewDecision({ ...base, entries: [], branchStart, branch: BRANCH, lastCommit, pastEntries: [failed, past({ at: "2026-11-22T10:00:00Z" })] }).block,
        true,
      );
    });
  });

  // 作業場所の下のフォルダ（backend など）で呼んだレビューも、その作業場所のレビューとして数える。
  // コミットも同じ比べ方にする（レビューだけ広げると、下のフォルダでのコミットを見落として未レビューの直しが通る）
  describe("下のフォルダのレビューとコミット", () => {
    const WT = "C:/w/repo/.claude/worktrees/DTE-17";
    const reviewAt = (cwd, id = "s") => [
      { cwd, message: { content: [{ type: "tool_use", id, name: "Skill", input: { skill: "code-review" } }] } },
      { cwd, message: { content: [{ type: "tool_result", tool_use_id: id, is_error: false, content: "ok" }] } },
    ];
    const commitAt = (cwd, command = 'git commit -m "x"') => ({
      cwd,
      message: { content: [{ type: "tool_use", id: "c2", name: "Bash", input: { command } }] },
    });
    const decideAt = (place, entries) => reviewDecision({ ...base, cwd: place, entries }).block;

    test("作業場所の下のフォルダで呼んだレビューで通す", () => {
      assert.equal(decideAt(WT, [commitAt(WT), ...reviewAt(`${WT}/backend`)]), false);
      assert.equal(decideAt(CWD, [commitAt(CWD), ...reviewAt(`${CWD}/frontend/src`)]), false);
    });
    test("Windows の書き方（\\ 区切り・小文字のドライブ）の下のフォルダも同じに見る", () => {
      assert.equal(decideAt(WT, [commitAt(WT), ...reviewAt("c:\\w\\repo\\.claude\\worktrees\\DTE-17\\backend")]), false);
    });
    test("名前の先頭が同じ別の作業場所（DTE-17 と DTE-17b）のレビューは数えない", () => {
      assert.equal(decideAt(WT, [commitAt(WT), ...reviewAt(`${WT}b`)]), true);
      assert.equal(decideAt(WT, [commitAt(WT), ...reviewAt(`${WT}b/backend`)]), true);
    });
    test("リポジトリのいちばん上の PR に、作業場所（.claude/worktrees/ の下）のレビューは数えない", () => {
      assert.equal(decideAt(CWD, [commitAt(CWD), ...reviewAt(`${WT}/backend`)]), true);
      assert.equal(decideAt(CWD, [commitAt(CWD), ...reviewAt(WT)]), true);
    });
    test("下のフォルダでのコミットも、レビューのあとの直しに数える（止める）", () => {
      assert.equal(decideAt(WT, [...reviewAt(`${WT}/backend`), commitAt(`${WT}/backend`)]), true);
      assert.equal(decideAt(WT, [...reviewAt(WT), commitAt(WT, 'cd backend && git commit -m "x"')]), true);
      assert.equal(decideAt(WT, [...reviewAt(WT), commitAt(WT, 'git -C frontend commit -m "x"')]), true);
    });
    test("ほかの作業場所でのコミットは、この PR の直しに数えない", () => {
      assert.equal(decideAt(WT, [...reviewAt(WT), commitAt(`${WT}b/backend`)]), false);
      assert.equal(decideAt(CWD, [...reviewAt(CWD), commitAt(`${WT}/backend`)]), false);
    });
    test("下のフォルダから PR を出しても、作業場所のいちばん上で比べる", () => {
      const fromSub = (entries) => reviewDecision({ ...base, cwd: `${WT}/backend`, placeDir: WT, entries }).block;
      // backend でレビュー → いちばん上で直してコミット → backend から PR：止める
      assert.equal(fromSub([...reviewAt(`${WT}/backend`), commitAt(WT)]), true);
      // いちばん上でコミット → いちばん上でレビュー → backend から PR：通す
      assert.equal(fromSub([commitAt(WT), ...reviewAt(WT)]), false);
      // git から読んだ場所は Windows の書き方でもよい
      assert.equal(
        reviewDecision({ ...base, cwd: `${WT}/backend`, placeDir: "C:\\w\\repo\\.claude\\worktrees\\DTE-17", entries: [commitAt(WT), ...reviewAt(WT)] }).block,
        false,
      );
    });
    test("作業場所の置き場そのもの・tmp/ の中（確かめ用の別のリポジトリ）のレビューは数えない", () => {
      assert.equal(decideAt(CWD, [commitAt(CWD), ...reviewAt(`${CWD}/.claude/worktrees`)]), true);
      assert.equal(decideAt(CWD, [commitAt(CWD), ...reviewAt(`${CWD}/tmp/hook-tests-pr-1`)]), true);
      assert.equal(decideAt(WT, [commitAt(WT), ...reviewAt(`${WT}/tmp`)]), true);
      // .claude の中（worktrees でない所）は、その場所の下のフォルダとして数える
      assert.equal(decideAt(CWD, [commitAt(CWD), ...reviewAt(`${CWD}/.claude/hooks`)]), false);
    });
    test("前の会話の、下のフォルダのレビューも数える", () => {
      const at = "2026-11-22T12:00:00Z";
      const BRANCH = "feature/DTE-99-x";
      const past = [
        { cwd: `${WT}/backend`, gitBranch: BRANCH, timestamp: at, message: { content: [{ type: "tool_use", id: "p", name: "Skill", input: { skill: "code-review" } }] } },
        { cwd: `${WT}/backend`, gitBranch: BRANCH, timestamp: at, message: { content: [{ type: "tool_result", tool_use_id: "p", is_error: false, content: "ok" }] } },
      ];
      const decide = (cwd) =>
        reviewDecision({ ...base, cwd, entries: [], branchStart, branch: BRANCH, lastCommit: "2026-11-22T11:00:00Z", pastEntries: [past] }).block;
      assert.equal(decide(WT), false);
      assert.equal(decide(`${WT}b`), true);
    });
  });

  // レビューの引数の対象のブランチで見分ける。引数がなければ場所で数え、そのあとの切り替えで数えなおす
  describe("レビューの対象のブランチ", () => {
    const MAIN = "c:\\w\\repo";
    const WT = "C:/w/repo/.claude/worktrees/DTE-33";
    const X = "feature/DTE-33-no-store";
    const reviewArgs = (cwd, args, id = "n") => [
      { cwd, message: { content: [{ type: "tool_use", id, name: "Skill", input: { skill: "code-review", ...(args === undefined ? {} : { args }) } }] } },
      { cwd, message: { content: [{ type: "tool_result", tool_use_id: id, is_error: false, content: "ok" }] } },
    ];
    const bash = (cwd, command, id = "b") => ({
      cwd,
      message: { content: [{ type: "tool_use", id, name: "Bash", input: { command } }] },
    });
    // repoRoot：元のリポジトリのいちばん上（git の共通の場所から）。ブランチ名つきのレビューは、この中だけで数える
    const decide = (entries, extra = {}) =>
      reviewDecision({ ...base, cwd: WT, placeDir: WT, branch: X, repoRoot: MAIN, entries, ...extra }).block;

    test("B1 元の場所の cwd で、PR のブランチを指したレビューを数える（cd と同じ返答で呼んだ形）", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(`${MAIN}\\backend`, `origin/main...${X}`)]), false);
    });
    test("B2 同じ場所でも、ほかのブランチを指したレビューは数えない", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT, "origin/main...feature/DTE-98-y")]), true);
    });
    test("B3 引数なしのレビューのあとに、同じ場所でブランチを切り替えたら数えない", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(WT, "git switch feature/DTE-98-y")]), true);
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(WT, "git checkout feature/DTE-98-y")]), true);
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(MAIN, `cd ${WT} && git switch -c feature/z`)]), true);
    });
    test("B4 ファイルを戻す checkout は、切り替えに数えない", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(WT, "git checkout -- a.txt")]), false);
    });
    test("B5 ほかの場所での切り替えは、この場所のレビューを消さない", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(MAIN, "git switch main")]), false);
    });
    test("B6 引数から対象のブランチを読む", () => {
      for (const args of [`origin/main...${X}`, `origin/main..${X}`, X, `high origin/main...${X}`, `--comment ${X}`]) {
        assert.equal(reviewTarget(args), X, args);
      }
      for (const args of ["#105", "", undefined, "high", "--fix"]) assert.equal(reviewTarget(args), null, String(args));
      // ブランチ名でないもの（HEAD・コミットの番号・ファイルの住所）は対象にしない（場所で数える）
      for (const args of [
        "origin/main...HEAD",
        "high origin/main..@",
        "origin/main...0c337b7",
        "docs/test-plans/DTE-66.md",
        "../backend/app.py",
        "fix/x.py",
        "feature/DTE-1-x/../../a.txt",
      ]) {
        assert.equal(reviewTarget(args), null, args);
      }
    });
    test("B6b 対象がブランチ名でなければ、場所で数える", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT, "origin/main...HEAD")]), false);
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(MAIN, "origin/main...HEAD")]), true);
    });
    test("B10 ブランチ名つきのレビューも、tmp/ の中・ほかのリポジトリでは数えない", () => {
      const commit = bash(WT, 'git commit -m "x"');
      assert.equal(decide([commit, ...reviewArgs(`${MAIN}\\tmp\\hook-tests-pr-1`, `origin/main...${X}`)]), true);
      assert.equal(decide([commit, ...reviewArgs("C:/other/repo", `origin/main...${X}`)]), true);
      // 元の場所の下・ほかの作業場所の中は、同じリポジトリなので数える
      assert.equal(decide([commit, ...reviewArgs(`${MAIN}\\.claude\\worktrees\\DTE-20-docs`, `origin/main...${X}`)]), false);
      // 元のリポジトリが分からなければ、PR の場所の中だけで数える
      assert.equal(decide([commit, ...reviewArgs(MAIN, `origin/main...${X}`)], { repoRoot: null }), true);
      assert.equal(decide([commit, ...reviewArgs(WT, `origin/main...${X}`)], { repoRoot: null }), false);
    });
    test("B12 前の会話の引数なしのレビューも、そのあとに PR の場所で切り替えたら数えない", () => {
      const past = (at) =>
        reviewArgs(WT, undefined, "p").map((e) => ({ ...e, gitBranch: "main", timestamp: at }));
      const sw = { ...bash(WT, "git switch feature/DTE-33-no-store", "s"), timestamp: "2026-11-22T13:00:00Z" };
      const run = (entries, at) =>
        reviewDecision({ ...base, cwd: WT, placeDir: WT, branch: X, repoRoot: MAIN, entries, branchStart, lastCommit: "2026-11-22T11:00:00Z", pastEntries: [past(at)] }).block;
      assert.equal(run([sw], "2026-11-22T12:00:00Z"), true);
      // 切り替えのあとのレビューは数える
      assert.equal(run([sw], "2026-11-22T14:00:00Z"), false);
      // 時刻のない切り替えの行が混ざっても、時刻のある切り替えで見る
      const noTime = { ...bash(WT, "git switch main", "s0") };
      assert.equal(run([noTime, sw], "2026-11-22T12:00:00Z"), true);
      // 前の会話の中の切り替えも見る
      const pastWithSwitch = [...past("2026-11-22T12:00:00Z"), { ...sw, timestamp: "2026-11-22T12:30:00Z" }];
      assert.equal(
        reviewDecision({ ...base, cwd: WT, placeDir: WT, branch: X, repoRoot: MAIN, entries: [], branchStart, lastCommit: "2026-11-22T11:00:00Z", pastEntries: [pastWithSwitch] }).block,
        true,
      );
    });
    test("B13 origin/feature/…（GitHub 側の写し）を指したレビューは、手元のブランチのレビューに数えない", () => {
      assert.equal(reviewTarget(`origin/main...origin/${X}`), null);
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(MAIN, `origin/main...origin/${X}`)]), true);
    });
    test("B14 1つのコマンドの中の、2つ目以降の切り替えも見る", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(WT, "git checkout -- a.txt && git switch feature/DTE-98-y")]), true);
    });
    test("B15 gh pr checkout も切り替えに数える", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(WT), bash(WT, "gh pr checkout 120")]), true);
    });
    test("B16 作業場所の中の tmp/ で呼んだ、ブランチ名つきのレビューも数えない", () => {
      const commit = bash(WT, 'git commit -m "x"');
      assert.equal(decide([commit, ...reviewArgs(`${WT}/tmp/scratch`, `origin/main...${X}`)]), true);
      assert.equal(decide([commit, ...reviewArgs(`${MAIN}\\.claude\\worktrees\\DTE-20\\tmp\\x`, `origin/main...${X}`)]), true);
    });
    test("B17 左側に点を含む範囲も読む", () => {
      assert.equal(reviewTarget(`v0.1...${X}`), X);
      assert.equal(reviewTarget(`HEAD~1..${X}`), X);
    });
    test("B11 PR のブランチの前置き（refs/heads/・origin/）をそろえて比べる", () => {
      for (const branch of [`refs/heads/${X}`, `origin/${X}`]) {
        assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(MAIN, `origin/main...${X}`)], { branch }), false, branch);
      }
    });
    test("B7 前の会話のレビューも、引数のブランチで見る（記録のブランチ名より引数を使う）", () => {
      const at = "2026-11-22T12:00:00Z";
      const past = (args) =>
        reviewArgs(MAIN, args, "p").map((e) => ({ ...e, gitBranch: "main", timestamp: at }));
      const run = (args) =>
        reviewDecision({ ...base, cwd: WT, placeDir: WT, branch: X, repoRoot: MAIN, entries: [], branchStart, lastCommit: "2026-11-22T11:00:00Z", pastEntries: [past(args)] }).block;
      assert.equal(run(`origin/main...${X}`), false);
      assert.equal(run("origin/main...feature/DTE-98-y"), true);
    });
    test("B18 前の会話で作業場所で ...HEAD と呼んだレビューと直しの証拠の表があれば通す", () => {
      // 記録のブランチ名（gitBranch）は呼んだ場所とずれることがあるので、main にしておく
      const past = reviewArgs(WT, "high origin/main...HEAD", "p").map((e) => ({ ...e, gitBranch: "main", timestamp: "2026-11-22T12:00:00Z" }));
      const fix = { ...bash(WT, 'git commit -m "fix"', "f"), timestamp: "2026-11-22T13:00:00Z" };
      const run = (pastList, extra = {}) =>
        reviewDecision({
          ...base,
          cwd: WT,
          placeDir: WT,
          branch: X,
          repoRoot: MAIN,
          entries: [fix],
          branchStart,
          lastCommit: "2026-11-22T13:00:00Z",
          pastEntries: [pastList],
          prBody: TABLE,
          ...extra,
        }).block;
      assert.equal(run(past), false);
      // 表がなければ止める（最後のレビューのあとに直したため）
      assert.equal(run(past, { prBody: "" }), true);
    });
    test("B19 別のブランチの場所で ...HEAD と呼んだレビューでは通さない", () => {
      const OTHER = "C:/w/repo/.claude/worktrees/DTE-98";
      const past = reviewArgs(OTHER, "high origin/main...HEAD", "p").map((e) => ({ ...e, gitBranch: X, timestamp: "2026-11-22T12:00:00Z" }));
      const fix = { ...bash(WT, 'git commit -m "fix"', "f"), timestamp: "2026-11-22T13:00:00Z" };
      const block = reviewDecision({
        ...base,
        cwd: WT,
        placeDir: WT,
        branch: X,
        repoRoot: MAIN,
        entries: [fix],
        branchStart,
        lastCommit: "2026-11-22T13:00:00Z",
        pastEntries: [past],
        prBody: TABLE,
      }).block;
      assert.equal(block, true);
      // 元の場所（main）で ...HEAD と呼んだレビューも数えない
      const atMain = reviewArgs(MAIN, "origin/main...HEAD", "q").map((e) => ({ ...e, gitBranch: X, timestamp: "2026-11-22T12:00:00Z" }));
      assert.equal(
        reviewDecision({ ...base, cwd: WT, placeDir: WT, branch: X, repoRoot: MAIN, entries: [fix], branchStart, lastCommit: "2026-11-22T13:00:00Z", pastEntries: [atMain], prBody: TABLE }).block,
        true,
      );
    });
    // 前の会話で ...HEAD と呼び、そのあと同じ場所で古いコミットを取り出し、直して、表つきで PR を出す。
    // 取り出し・直し・PR が同じ会話（今の会話＝entries）にある場合。where で置き場所を変える
    const at = (t) => (e) => ({ ...e, timestamp: t });
    const detachRun = (args, { where = "current", ...extra } = {}) => {
      const detach = at("2026-11-22T12:30:00Z")(bash(WT, "git checkout -q --detach 866ba2a && git log --oneline -1", "d"));
      const fix = at("2026-11-22T13:00:00Z")(bash(WT, 'git commit -m "fix"', "f"));
      const review = reviewArgs(WT, args, "p").map(at("2026-11-22T12:00:00Z"));
      return reviewDecision({
        ...base,
        cwd: WT,
        placeDir: WT,
        branch: X,
        repoRoot: MAIN,
        entries: where === "current" ? [detach, fix] : [fix],
        branchStart,
        lastCommit: "2026-11-22T13:00:00Z",
        pastEntries: [where === "current" ? review : [...review, detach]],
        prBody: TABLE,
        ...extra,
      }).block;
    };
    test("B21 古いコミットを取り出す（--detach）と、その前の ...HEAD のレビューは数えない。ブランチ名つきなら数える", () => {
      for (const where of ["current", "past"]) {
        assert.equal(detachRun("high origin/main...HEAD", { where }), true, where);
        assert.equal(detachRun(`high origin/main...${X}`, { where }), false, where);
      }
    });
    test("B22 取り出したまま --head なしで PR を出す（PR のブランチが分からない）と、ブランチ名つきのレビューでも通さない（B8 の決まりを、取り出し・直し・PR が同じ会話にある形で確かめる）", () => {
      assert.equal(detachRun("high origin/main...HEAD", { branch: null }), true);
      assert.equal(detachRun(`high origin/main...${X}`, { branch: null }), true);
    });
    test("B8 PR のブランチが分からなければ、引数つきのレビューで通さない", () => {
      assert.equal(decide([bash(WT, 'git commit -m "x"'), ...reviewArgs(MAIN, `origin/main...${X}`)], { branch: null }), true);
    });
    test("B9 引数つきのレビューのあとに PR の場所でコミットしたら止める。表があれば通す", () => {
      const entries = [...reviewArgs(MAIN, `origin/main...${X}`), bash(WT, 'git commit -m "x"')];
      assert.equal(decide(entries, { branchStart }), true);
      const timed = entries.map((e) => ({ ...e, timestamp: "2026-11-22T10:00:00Z" }));
      assert.equal(decide(timed, { branchStart, prBody: TABLE }), false);
    });
  });

  describe("review-before-pr を実際に動かす", () => {
    const work = fileURLToPath(new URL(`../../tmp/hook-tests-pr-${process.pid}/`, import.meta.url)).replace(/\\/g, "/");
    after(() => rmSync(work, { recursive: true, force: true }));
    const git = (...args) => {
      const r = spawnSync("git", ["-C", `${work}repo`, "-c", "user.name=t", "-c", "user.email=t@example.com", ...args], {
        encoding: "utf8",
        env: { ...process.env, GIT_COMMITTER_DATE: "2026-11-22T10:00:00Z", GIT_AUTHOR_DATE: "2026-11-22T10:00:00Z" },
      });
      assert.equal(r.status, 0, r.stderr);
    };
    const records = (at) =>
      [
        { cwd: `${work}repo`, gitBranch: "feature/x", timestamp: at, message: { content: [{ type: "tool_use", id: "p", name: "Skill", input: { skill: "code-review" } }] } },
        { cwd: `${work}repo`, gitBranch: "feature/x", timestamp: at, message: { content: [{ type: "tool_result", tool_use_id: "p", is_error: false }] } },
      ].map((e) => JSON.stringify(e)).join("\n") + "\n{壊れた行\n";
    // PR の説明は、1行目に Jira の作業項目がある見本を渡す（ないと、レビューの確かめの前に止まる）
    const run = (cwd = `${work}repo`, body = `${work}body.md`) =>
      spawnSync(process.execPath, [fileURLToPath(new URL("../../.claude/hooks/review-before-pr.mjs", import.meta.url))], {
        input: JSON.stringify({
          tool_name: "Bash",
          tool_input: { command: `gh pr create --body-file ${body}` },
          cwd,
          transcript_path: `${work}log/now.jsonl`,
        }),
        encoding: "utf8",
      }).status;

    test("記録のファイル2つ：前の会話でレビュー済みなら通り、なければ止まる", () => {
      mkdirSync(`${work}repo/ecu_b`, { recursive: true });
      mkdirSync(`${work}log`, { recursive: true });
      writeFileSync(`${work}body.md`, `Jira の作業項目：[${JIRA_KEY}-1]\n\n## 何を変えたか\n`);
      git("init", "-q", "-b", "main");
      git("commit", "-q", "--allow-empty", "-m", "0");
      git("update-ref", "refs/remotes/origin/main", "HEAD");
      git("switch", "-q", "-c", "feature/x");
      writeFileSync(`${work}repo/ecu_b/a.c`, "x = 1\n");
      git("add", "ecu_b/a.c");
      git("commit", "-q", "-m", "1");
      writeFileSync(`${work}log/now.jsonl`, "{}\n");
      assert.equal(run(), 2);
      writeFileSync(`${work}log/before.jsonl`, records("2026-11-22T12:00:00Z"));
      assert.equal(run(), 0);
      // コミットより前のレビューでは通らない
      writeFileSync(`${work}log/before.jsonl`, records("2026-11-22T09:00:00Z"));
      assert.equal(run(), 2);
    });
    // PR の場所を git から読む道（main() の placeDir）を通す
    test("ecu_b/ から PR を出しても、いちばん上のレビューで通り、いちばん上のコミットのほうが新しければ止まる", () => {
      const line = (entry) => JSON.stringify(entry);
      const reviewAtTop = [
        line({ cwd: `${work}repo`, message: { content: [{ type: "tool_use", id: "n", name: "Skill", input: { skill: "code-review" } }] } }),
        line({ cwd: `${work}repo`, message: { content: [{ type: "tool_result", tool_use_id: "n", is_error: false }] } }),
      ];
      const commitAtTop = line({
        cwd: `${work}repo`,
        message: { content: [{ type: "tool_use", id: "k", name: "Bash", input: { command: 'git commit -m "x"' } }] },
      });
      writeFileSync(`${work}log/now.jsonl`, `${reviewAtTop.join("\n")}\n`);
      assert.equal(run(`${work}repo/ecu_b`), 0);
      writeFileSync(`${work}log/now.jsonl`, `${[...reviewAtTop, commitAtTop].join("\n")}\n`);
      assert.equal(run(`${work}repo/ecu_b`), 2);
      writeFileSync(`${work}log/now.jsonl`, "{}\n"); // 次のテストのために戻す
    });
    // マージのコミットの中で書いたコードは、レビューのあとのコミットとみなす
    test("レビューのあとのマージは、衝突を直したときだけ止まる", () => {
      const at = (time, ...args) => {
        const r = spawnSync("git", ["-C", `${work}repo`, "-c", "user.name=t", "-c", "user.email=t@example.com", ...args], {
          encoding: "utf8",
          env: { ...process.env, GIT_COMMITTER_DATE: time, GIT_AUTHOR_DATE: time },
        });
        return r.status;
      };
      writeFileSync(`${work}log/before.jsonl`, records("2026-11-22T12:00:00Z"));
      const onMain = (file, text, time) => {
        assert.equal(at(time, "switch", "-q", "main"), 0);
        mkdirSync(`${work}repo/ecu_b`, { recursive: true });
        writeFileSync(`${work}repo/ecu_b/${file}`, text);
        assert.equal(at(time, "add", `ecu_b/${file}`), 0);
        assert.equal(at(time, "commit", "-q", "-m", file), 0);
        assert.equal(at(time, "update-ref", "refs/remotes/origin/main", "main"), 0);
        assert.equal(at(time, "switch", "-q", "feature/x"), 0);
      };
      onMain("b.c", "y = 1\n", "2026-11-22T12:30:00Z");
      assert.equal(at("2026-11-22T13:00:00Z", "merge", "-q", "--no-edit", "origin/main"), 0);
      assert.equal(run(), 0);
      // 同じファイルの離れた行を両方で変え、衝突なしでマージしたときも通す
      const long = (first, last) => `${first}\n${"z = 0\n".repeat(30)}${last}\n`;
      writeFileSync(`${work}repo/ecu_b/c.c`, long("a = 1", "b = 1"));
      assert.equal(at("2026-11-22T13:01:00Z", "add", "ecu_b/c.c"), 0);
      assert.equal(at("2026-11-22T13:01:00Z", "commit", "-q", "-m", "c"), 0);
      assert.equal(at("2026-11-22T13:02:00Z", "push", "-q", ".", "HEAD:main"), 0);
      assert.equal(at("2026-11-22T13:02:00Z", "update-ref", "refs/remotes/origin/main", "main~0"), 0);
      writeFileSync(`${work}repo/ecu_b/c.c`, long("a = 2", "b = 1"));
      writeFileSync(`${work}repo/ecu_b/a.c`, "x = 5\n"); // 下の衝突のため
      assert.equal(at("2026-11-22T13:03:00Z", "commit", "-q", "-am", "c2"), 0);
      writeFileSync(`${work}log/before.jsonl`, records("2026-11-22T13:10:00Z"));
      onMain("c.c", long("a = 1", "b = 2"), "2026-11-22T13:20:00Z");
      assert.equal(at("2026-11-22T13:25:00Z", "merge", "-q", "--no-edit", "origin/main"), 0);
      assert.equal(run(), 0);
      onMain("a.c", "x = 2\n", "2026-11-22T13:30:00Z");
      assert.notEqual(at("2026-11-22T14:00:00Z", "merge", "-q", "--no-edit", "origin/main"), 0);
      writeFileSync(`${work}repo/ecu_b/a.c`, "x = 3\n");
      assert.equal(at("2026-11-22T14:00:00Z", "add", "ecu_b/a.c"), 0);
      assert.equal(at("2026-11-22T14:00:00Z", "commit", "-q", "--no-edit"), 0);
      assert.equal(run(), 2);
    });
    test("B1：レビュー済みでも、説明の1行目に Jira の作業項目がなければ止まる（終了コード 2）", () => {
      writeFileSync(`${work}log/before.jsonl`, records("2026-11-22T23:00:00Z"));
      assert.equal(run(), 0);
      writeFileSync(`${work}body-nokey.md`, `## 何を変えたか\n\nJira の作業項目：[${JIRA_KEY}-1]\n`);
      const r = spawnSync(process.execPath, [fileURLToPath(new URL("../../.claude/hooks/review-before-pr.mjs", import.meta.url))], {
        input: JSON.stringify({
          tool_name: "Bash",
          tool_input: { command: `gh pr create --body-file ${work}body-nokey.md` },
          cwd: `${work}repo`,
          transcript_path: `${work}log/now.jsonl`,
        }),
        encoding: "utf8",
      });
      assert.equal(r.status, 2);
      assert.ok(r.stderr.includes(`Jira の作業項目：[${JIRA_KEY}-`));
    });
    test("読む記録は、ブランチの始まりより後に変わった、今の会話でない jsonl だけ", () => {
      const dir = `${work}pick`;
      mkdirSync(`${dir}/sub.jsonl`, { recursive: true });
      for (const n of ["now.jsonl", "new.jsonl", "old.jsonl", "memo.txt"]) writeFileSync(`${dir}/${n}`, "{}\n");
      utimesSync(`${dir}/old.jsonl`, new Date("2026-11-01"), new Date("2026-11-01"));
      assert.deepEqual(
        pastTranscripts(`${dir}/now.jsonl`, branchStart).map((p) => p.split(/[\\/]/).pop()),
        ["new.jsonl"],
      );
      assert.deepEqual(pastTranscripts(`${dir}/now.jsonl`, null), []);
      assert.deepEqual(pastTranscripts(`${work}ない/now.jsonl`, branchStart), []);
    });
  });
});
