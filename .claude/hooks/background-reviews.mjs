// review-before-pr と guard-long-foreground が使う部品：裏の担当（サブエージェント）に任せた /code-review の読み取り。
// 設計とテストの一覧：docs/test-plans/DTE-54.md。
// 裏の担当の呼び出しと結果は、会話の記録でなく <会話の番号>/subagents/agent-<番号>.jsonl に残る。この形は公式の文書に
// 細かい説明がなく、版 2.1.358 の実物で確かめた。形が変わると、レビューを数えられなくなる（止める側に倒れる）。

import { readdirSync, readFileSync, statSync } from "node:fs";
import path from "node:path";

import { contentOf, entriesOf } from "./hook-io.mjs";
import { norm } from "./pr-command.mjs";

/** スキルの呼び出しが /code-review か（plugin:code-review・/code-review の形も） */
export const isReview = (input) => {
  const name = String(input?.skill ?? "").trim().replace(/^\//, "");
  return name === "code-review" || name.endsWith(":code-review");
};

/** レビューの重さの指定（/code-review の最初の語）。対象のブランチではない */
export const LEVELS = /^(low|medium|high|xhigh|max|ultra)$/i;

// 指摘の数の指定。値（数・all・default）を空白で区切って書けるので、範囲を見る前に、値ごと外す
const MAX_FINDINGS = /(^|\s)--max-findings\s+(\d+|all|default)(?=\s|$)/gi;

/** 裏の担当に任せる書き方。止めたときの文に入れる */
export const HOW_TO_REVIEW =
  "Agent の道具を run_in_background: true で呼び、「Skill の道具で code-review を、引数 origin/main...<PR のブランチ>" +
  "（例：origin/main...feature/<作業項目のキー>-…）で呼び、ファイルは変えずに、結果の全文を返す」と頼んでください。";

/**
 * here が元のリポジトリ（root。作業場所を含む）の中か。tmp/ の中（確かめ用の別のリポジトリを置く所）は外す。
 * root が分からなければ false（ブランチ名つきのレビューも、PR の場所の中だけで数える）
 */
export const inRepo = (here, root) => {
  if (typeof here !== "string" || root === null) return false;
  if (here === root) return true;
  // 作業場所の中の tmp/ も外す
  return here.startsWith(`${root}/`) && !`${here.slice(root.length)}/`.includes("/tmp/");
};

/**
 * 引数が、PR のブランチの全体（origin/main...ブランチ）を指しているか。ほかに書いてよいのは、重さと - で始まる指定だけ。
 * ファイルの住所などが付くと、一部しか見ていないかもしれないので数えない
 */
const coversBranch = (args, branch) => {
  const words = String(args ?? "").replace(MAX_FINDINGS, " ").trim().split(/\s+/);
  const range = `origin/main...${branch}`;
  return words.includes(range) && words.every((w) => w === range || w.startsWith("-") || LEVELS.test(w));
};

/** 最後まで終わったレビューの結果か。始めただけ・止まった・失敗したものは、この形にならない */
const isFinished = (entry, result) =>
  result.is_error !== true && entry.toolUseResult?.success === true && entry.toolUseResult?.status === "forked";

/**
 * 裏の担当1つ分の記録から、PR のブランチのレビューを始めた時刻の一覧。分からない時刻は NaN（どの時刻と比べても「あと」に
 * ならない）。終わった時刻は使わない：レビューの間に会話の本体がコミットできるので、終わった時刻で比べると、見ていない
 * コミットまでレビュー済みになる
 */
export const reviewStarts = (entries, branch, root) => {
  if (branch === null) return [];
  const finished = new Set(
    entries.flatMap((e) => contentOf(e).filter((c) => c?.type === "tool_result" && isFinished(e, c)).map((c) => c.tool_use_id)),
  );
  return entries.flatMap((e) =>
    contentOf(e)
      .filter((c) => c?.type === "tool_use" && c.name === "Skill" && isReview(c.input) && finished.has(c.id))
      .filter((c) => coversBranch(c.input.args, branch) && inRepo(norm(e.cwd ?? "."), root))
      .map(() => Date.parse(e.timestamp ?? "")),
  );
};

/** フォルダの中の一覧。フォルダがない・読めないときは空（レビューがないとみなす。止める側） */
const listDir = (dir) => {
  try {
    return readdirSync(dir, { withFileTypes: true });
  } catch {
    return [];
  }
};

/** レビューの呼び出しがある記録なら、その行の一覧。古い・読めない・呼び出しがないものは null */
const readRecord = (file, since) => {
  try {
    if (statSync(file).mtimeMs <= since) return null;
    const text = readFileSync(file, "utf8");
    return text.includes("code-review") ? entriesOf(text) : null;
  } catch {
    // 読めなければ、レビューがないとみなす（止める側）
    return null;
  }
};

/** 今の会話と前の会話の、裏の担当の記録（担当ごとの行の一覧）。ブランチの始まりよりあとに変わったものだけを読む */
export const agentRecords = (transcript, branchStart) => {
  const since = Date.parse(branchStart ?? "");
  if (Number.isNaN(since)) return [];
  const root = path.dirname(transcript);
  return listDir(root)
    .filter((d) => d.isDirectory())
    .flatMap((d) => {
      const dir = path.join(root, d.name, "subagents");
      return listDir(dir)
        .filter((f) => f.isFile() && /^agent-.*\.jsonl$/.test(f.name))
        .map((f) => readRecord(path.join(dir, f.name), since))
        .filter((entries) => entries !== null);
    });
};
