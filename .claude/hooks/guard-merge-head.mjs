// PreToolUse の Hook：gh pr merge のとき、PR の最後のコミットが、PR の説明の「### 実施したテスト」の表の
// コミットのどれとも違えば、マージの前に止める。
// 理由：テストした版を push し忘れたままマージすると、テストしていない版が main に入り、テストした版は入らない。
// 決めたこと：
// D1 gh pr merge の前に動く（番号がなければ、今のブランチの PR）
// D2 表のコミットのどれか1つが、PR の最後のコミットと一致すれば通す（短い形は前方一致）
// D3 表がない PR（文書だけの PR）は通す
// D4 PR の情報を読めなければ止める（マージは待てる。見られないまま通すと守りにならない）
// 見出しの続き・「コミット｜値」の表も読み、節があるのにコミットがなければ止める。
// 同じ呼び出しで push のあとにマージする・--auto は止める（確かめたあとに最後のコミットが変わるため）。
// 1つのコマンドのマージをすべて見る（語の分け方・bash -c などの中・場所の移動は shell-commands.mjs が読む）。
// 大文字・gh の前置きの指定も見る。--repo・GH_REPO・移動した先の場所を gh に渡す。
// 止めたら、標準エラーの文が Claude に渡る（終了コード 2）。
import { execFileSync } from "node:child_process";
import path from "node:path";

import { readStdin } from "./hook-io.mjs";
import { commandAt, gitCall } from "./git-call.mjs";
import { readCommands } from "./shell-commands.mjs";
import { cellsOf } from "./markdown-table.mjs";

const BLOCK = 2;
// gh pr merge の指定のうち、値を1つ取るもの（値を PR の指定と取り違えないため）。
// gh 2.106.1 の `gh pr merge --help` で確かめた（-R・--repo は gh の共通の指定）
const VALUE_FLAGS = new Set(["-A", "--author-email", "-b", "--body", "-F", "--body-file", "--match-head-commit", "-t", "--subject"]);
const REPO_FLAGS = new Set(["-R", "--repo"]);

/** 指定の並びから、値つきの指定を飛ばして { target, repo, auto } を読む */
const readMergeArgs = (args) => {
  const found = { target: null, repo: null, auto: false };
  for (let i = 0; i < args.length; i += 1) {
    const a = args[i];
    if (REPO_FLAGS.has(a)) found.repo = args[(i += 1)] ?? null;
    else if (a.startsWith("--repo=")) found.repo = a.slice("--repo=".length);
    else if (a === "--auto" || (a.startsWith("--auto=") && a !== "--auto=false")) found.auto = true;
    else if (VALUE_FLAGS.has(a)) i += 1;
    else if (!a.startsWith("-") && a !== "" && found.target === null) found.target = a;
  }
  return found;
};

/** 前に付けた環境の指定（GH_REPO=o/r gh pr merge） */
const repoPrefix = (words) => words.map((w) => w.match(/^GH_REPO=(.+)$/)?.[1]).find((r) => r !== undefined) ?? null;

/** 1つの命令の中の gh pr merge（なければ null）。{ target, repo, auto } */
const mergeIn = (words) => {
  const at = commandAt(words, "gh");
  if (at < 0) return null;
  // gh と pr の間の指定（-R o/r・--repo=o/r）
  let i = at + 1;
  while ((words[i] ?? "").startsWith("-")) i += REPO_FLAGS.has(words[i]) ? 2 : 1;
  if (words[i]?.toLowerCase() !== "pr" || words[i + 1]?.toLowerCase() !== "merge") return null;
  const found = readMergeArgs(words.slice(i + 2));
  const before = readMergeArgs(words.slice(at + 1, i)).repo;
  return { ...found, repo: found.repo ?? before ?? repoPrefix(words.slice(0, at)) };
};

/** 前の命令で設定した GH_REPO（export GH_REPO=…・$env:GH_REPO=…・$env:GH_REPO = …） */
const repoSetting = (words) => {
  if (/^\$env:GH_REPO$/i.test(words[0] ?? "") && words[1] === "=") return words[2] ?? null;
  const isExport = words[0]?.toLowerCase() === "export";
  const pattern = isExport ? /^GH_REPO=(.+)$/ : /^\$env:GH_REPO=(.+)$/i;
  return words[isExport ? 1 : 0]?.match(pattern)?.[1] ?? null;
};

/**
 * コマンドの中のすべての gh pr merge。{ target, repo, auto, dir, lost, pushBefore }。
 * pushBefore：前に push がある。lost：戻り先の分からない popd で、場所を決められない
 */
export const findMerges = (command, tool = "Bash") => {
  const found = [];
  let pushBefore = false;
  let setting = null;
  for (const { words, dir, lost } of readCommands(command, tool)) {
    setting = repoSetting(words) ?? setting;
    if (gitCall({ words })?.sub === "push") pushBefore = true;
    const merge = mergeIn(words);
    if (merge !== null) found.push({ ...merge, repo: merge.repo ?? setting, dir, lost, pushBefore });
  }
  return found;
};

/** 「実施したテスト」の節の行（なければ null） */
const testedSection = (body) => {
  const lines = String(body ?? "").split(/\r?\n/);
  // 見出しは先頭で比べる（「実施したテスト（再現できるように）」も同じ節）。
  // 見出しの記号のほか、太字の「**実施したテスト**」も節とみなす
  // 箇条書き（- **実施したテスト**：…）も節とみなす
  const start = lines.findIndex((l) =>
    /^(?:(?:#{2,6}\s*|\*\*\s*)|(?:[-*+]|\d+\.)\s+(?:\*\*\s*)?)実施したテスト/.test(l.trim()),
  );
  if (start < 0) return null;
  // 箇条書きで始まる節は、同じ深さか、より浅い次の箇条書きで終わる
  const BULLET = /^(\s*)(?:[-*+]|\d+\.)\s/;
  const depth = BULLET.exec(lines[start])?.[1].length ?? -1;
  const section = [];
  for (const line of lines.slice(start + 1)) {
    // 次の見出し、か次の太字だけの行で終わり
    if (/^#{1,6}\s/.test(line.trim()) || /^\*\*[^*]+\*\*[：:]?\s*$/.test(line.trim())) break;
    const bullet = BULLET.exec(line);
    if (bullet !== null && bullet[1].length <= depth) break;
    section.push(line);
  }
  return section;
};

// gh の1回と、全部の時間の上限。settings.json の、この Hook の時間の制限（15秒）より短くする
const GH_LIMIT_MS = 10_000;
const TOTAL_LIMIT_MS = 12_000;

const hexes = (cell) => [...String(cell ?? "").matchAll(/\b[0-9a-fA-F]{7,40}\b/g)].map((m) => m[0].toLowerCase());

/**
 * 「実施したテスト」の節の表のコミット（7〜40 文字の16進。小文字にそろえる）。
 * 列の名前が「コミット」の列を読む（なければ1列目）。1つ目の欄が「コミット」の行（コミット｜値の表）は2つ目の欄を読む
 */
export const testedCommits = (body) => {
  const section = testedSection(body);
  if (section === null) return [];
  // 続いた | の行を1つの表にする（節に表が2つあれば、表ごとに列の名前を読む）
  const tables = [];
  let current = null;
  for (const line of section) {
    if (line.trim().startsWith("|")) {
      if (current === null) tables.push((current = []));
      current.push(cellsOf(line));
    } else current = null;
  }
  const commits = [];
  for (const [header, ...rows] of tables) {
    // 1行目が「コミット｜値」の行（1行目にコミットがある形）
    if (header[0] === "コミット" && hexes(header[1]).length > 0) commits.push(...hexes(header[1]));
    const named = header.findIndex((c) => c === "コミット");
    const col = named < 0 ? 0 : named;
    for (const cells of rows) {
      if (cells.every((c) => /^:?-+:?$/.test(c) || c === "")) continue; // 区切りの行
      if (cells[0] === "コミット") commits.push(...hexes(cells[1]));
      else commits.push(...hexes(cells[col]));
    }
  }
  return commits;
};

/** 止めるか（{ block, message }） */
export const mergeDecision = ({ head, body }) => {
  const section = testedSection(body);
  if (section === null) return { block: false, message: "" }; // D3：文書だけの PR
  const commits = testedCommits(body);
  const h = String(head ?? "").toLowerCase();
  if (commits.length === 0) {
    return {
      block: true,
      message:
        "止めました：PR の説明に「実施したテスト」の節がありますが、表にコミットが見つかりません。" +
        "「コミット」の列（か、「コミット｜値」の行）に、テストした版のコミットを書いてから、もう一度マージしてください。",
    };
  }
  if (h !== "" && commits.some((c) => h.startsWith(c))) return { block: false, message: "" };
  return {
    block: true,
    message:
      `止めました：PR の最後のコミット ${h.slice(0, 7) || "（不明）"} が、PR の説明の「実施したテスト」の表のコミット` +
      `（${[...new Set(commits)].join("・")}）のどれとも違います。テストした版を push していないか、表が古いおそれがあります。` +
      "手元の版を push したか（git log origin/<ブランチ>）を確かめ、テストした版で表を書き直してから、もう一度マージしてください。",
  };
};

/** 入力（Hook の JSON）と、PR を読む関数から、止めるかを決める（テストでは読む関数を差し替える） */
export const run = (input, viewPr) => {
  const merges = findMerges(input?.tool_input?.command, input?.tool_name);
  for (const m of merges) {
    if (m.lost) {
      return {
        block: true,
        message: "止めました：popd などの戻り先が分からず、どこのリポジトリの PR かを決められません。移動とマージを、別の呼び出しに分けてください。",
      };
    }
    if (m.pushBefore) {
      return {
        block: true,
        message:
          "止めました：同じ呼び出しの中で、push のあとにマージしています。確かめたあとに PR の最後のコミットが変わるので、" +
          "push とマージを別の呼び出しに分け、push した版で CI と表を確かめてからマージしてください。",
      };
    }
    if (m.auto) {
      return {
        block: true,
        message:
          "止めました：--auto のマージは、あとで（条件がそろったときに）マージされるので、そのときの最後のコミットを確かめられません。" +
          "CI が終わってから、--auto なしでマージしてください。",
      };
    }
    // PR の最後のコミットと説明を gh から読む。読めなければ確かめられないので、通さずに止める
    let pr;
    try {
      pr = viewPr({ target: m.target, repo: m.repo, dir: m.dir });
    } catch (error) {
      return {
        block: true,
        message: `止めました：マージする PR の情報を読めませんでした（${error.message}）。gh pr view で読めることを確かめてから、もう一度マージしてください。`,
      };
    }
    if (!pr?.headRefOid) {
      return {
        block: true,
        message: "止めました：マージする PR の最後のコミットを読めませんでした。gh pr view で確かめてから、もう一度マージしてください。",
      };
    }
    const d = mergeDecision({ head: pr.headRefOid, body: pr.body });
    if (d.block) return d;
  }
  return { block: false, message: "" };
};

/** PR を読む関数に、全部の時間の上限を付ける。残り時間がなければ、読まずに失敗にする（run が止める） */
export const withinLimit = (viewPr, limit, now = Date.now) => {
  const deadline = now() + limit;
  return (place) => {
    const left = deadline - now();
    if (left <= 0) throw new Error("時間が足りない。マージを1つずつ、別の呼び出しに分ける");
    return viewPr({ ...place, timeout: Math.min(GH_LIMIT_MS, left) });
  };
};

// gh pr view で、最後のコミット（headRefOid）と説明を読む。テストでは、この関数を差し替える
const ghView =
  (cwd) =>
  ({ target, repo, dir, timeout }) =>
    JSON.parse(
      execFileSync(
        "gh",
        ["pr", "view", ...(target ? [target] : []), ...(repo ? ["--repo", repo] : []), "--json", "headRefOid,body"],
        {
          cwd: dir ? path.resolve(cwd, dir) : cwd,
          encoding: "utf8",
          stdio: ["ignore", "pipe", "pipe"],
          timeout,
        },
      ),
    );

const main = async () => {
  const raw = await readStdin();
  let input;
  try {
    input = JSON.parse(raw || "{}");
  } catch (error) {
    // 入力を読めないとき：マージらしい文字があれば止める（D4）、なければ通す（すべてのコマンドの前に動くため）
    if (/merge/i.test(raw)) throw error;
    return;
  }
  // マージでないコマンドは早く通す（大文字・小文字を区別しない）
  if (!/merge/i.test(String(input?.tool_input?.command ?? ""))) return;
  const result = run(input, withinLimit(ghView(input.cwd || process.cwd()), TOTAL_LIMIT_MS));
  if (!result.block) return;
  process.stderr.write(`${result.message}\n`);
  process.exit(BLOCK);
};

// テストから import したときは動かさない（ほかの Hook と同じ書き方）
if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("guard-merge-head.mjs")) {
  main().catch((error) => {
    process.stderr.write(`止めました：guard-merge-head を実行できませんでした：${error.message}\n`);
    process.exit(BLOCK);
  });
}
