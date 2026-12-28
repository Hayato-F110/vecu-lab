// コマンドの文字から、場所とブランチを読み取る部品（review-before-pr.mjs が使う）。
// 見るもの：gh pr create・git commit・ブランチの切り替えが、どのフォルダで動くか

import path from "node:path";

import { gitCall } from "./git-call.mjs";
import { readCommands, skipOptions, withoutPrefix } from "./shell-commands.mjs";
import { isMove, nameOf } from "./work-place.mjs";

// 見つけられない書き方（残るリスク）：timeout 60 gh pr create、gh -R 持ち主/名前 pr create、bash -c 'gh pr create …'。
// ふだん使わない形なので、うっかりは防げる
// コマンドの位置（行の頭か ; & | ( のあと）。前に付けた環境の指定（GH_PROMPT_DISABLED=1 など）も許す
const AT_COMMAND = String.raw`(?:^|[;&|\n(]\s*)(?:[A-Za-z_]\w*=\S*\s+)*`;
/** heredoc（<<'EOF' … EOF）と PowerShell のヒアストリング（@' … '@）の中身を取り除く（中の語をコマンドとみなさない） */
export const stripHeredocs = (command) =>
  String(command ?? "")
    .replace(/<<-?\s*(['"]?)(\w+)\1[^\n]*\n[\s\S]*?\n\s*\2[ \t]*(?=\n|$)/g, "")
    .replace(/@(['"])\r?\n[\s\S]*?\r?\n\1@/g, "");

/**
 * 場所を「c:/a/b」の形にそろえる（小文字・/ 区切り）。Git Bash の「/c/a」も「c:/a」とみなす。
 * Node の path.resolve は OS で結果が変わる（CI は Linux）ので使わず、Windows の書き方として扱う
 */
const slash = (p) =>
  String(p ?? ".")
    .replace(/\\/g, "/")
    .replace(/^\/([a-zA-Z])(?=\/|$)/, "$1:");
const isAbs = (p) => /^[a-zA-Z]:(\/|$)/.test(p) || p.startsWith("/");
export const resolveIn = (base, p) => {
  const s = slash(p);
  const full = isAbs(s) ? s : `${slash(base)}/${s}`;
  return path.posix.normalize(full).replace(/(.)\/$/, "$1");
};
export const norm = (p) => resolveIn(".", p).toLowerCase();

/**
 * here（そろえた場所）が place と同じか、その下のフォルダか。名前の先頭が同じ別のフォルダ
 * （DTE-17 と DTE-17b）は、区切りの / まで比べて外す。place の下でも、作業場所（.claude/worktrees/）の中は
 * 別の作業場所なので外す（リポジトリのいちばん上の PR に、作業場所のレビュー・コミットを数えない）
 */
export const within = (here, place) => {
  if (typeof here !== "string") return false;
  if (here === place) return true;
  if (!here.startsWith(`${place}/`)) return false;
  // tmp/ の中も外す：確かめ用の別のリポジトリ・作業場所を置く所
  const rest = `${here.slice(place.length)}/`;
  return !rest.includes("/.claude/worktrees/") && !rest.startsWith("/tmp/");
};
const unquote = (m) => m?.[2] ?? m?.[3] ?? m?.[4] ?? m?.[1] ?? null;

/** コマンドの先頭の移動（cd X && など）の先（なければ null） */
export const leadingDir = (command, tool) => {
  const [first, second] = readCommands(command, tool);
  return first !== undefined && isMove(first.words[0]) ? (second?.dir ?? null) : null;
};

export const isPrCreate = (command) =>
  new RegExp(`${AT_COMMAND}gh\\s+pr\\s+create\\b`, "m").test(stripHeredocs(command));

/** PR のブランチの場所（先頭の cd などか、入力の cwd）と、--head で指したブランチ */
export const prPlace = (command, cwd, tool) => {
  const s = stripHeredocs(command);
  const dir = leadingDir(command, tool);
  const m = s.match(/(?:--head[=\s]+|\s-H\s+)("([^"]+)"|'([^']+)'|(\S+))/);
  // owner:branch の形は、: のあとをブランチとする
  const head = m ? unquote(m).replace(/^[^:]*:/, "") : null;
  return { dir: norm(resolveIn(cwd ?? ".", dir ?? ".")), head };
};

/** 命令の中の git が働く場所。移動・-C を読む。--git-dir があっても、作業の場所は今いる所とみなす */
const gitPlace = (git, cwd) => norm(resolveIn(cwd ?? ".", git.dir ?? "."));

// 同じコマンドを何度も読むので、覚えておく（長い会話の記録を読むと、Hook の時間の上限に近づくため）
const READ = new Map();
/** 命令の並び。前置き（X=1・timeout 60・then など）は外す。git も gh もない文は読まない */
const headsOf = (command, tool) => {
  if (typeof command !== "string" || !/git|gh/i.test(command)) return [];
  const key = `${tool} ${command}`;
  if (!READ.has(key)) READ.set(key, readCommands(command, tool).map((c) => ({ ...c, words: withoutPrefix(c.words) })));
  return READ.get(key);
};
/** 先頭が git の命令だけを読む（grep -rn git commit は、git を動かしていない） */
const gitHead = (found) => (nameOf(found.words[0]) === "git" ? gitCall(found) : null);

/** コマンドがコミットなら、その場所（移動・git -C・入力の cwd から）。コミットでなければ null */
export const commitPlace = (command, cwd, tool) => {
  const commit = headsOf(command, tool)
    .map((c) => gitHead(c))
    .find((git) => git?.sub === "commit");
  return commit === undefined ? null : gitPlace(commit, cwd);
};

/** gh pr checkout か。文の中の言葉（git commit -m "gh pr checkout …"）は数えない */
const isPrCheckout = (words) => {
  const rest = nameOf(words[0]) === "gh" ? skipOptions(words.slice(1), ["-R", "--repo"]) : [];
  return rest[0] === "pr" && rest[1] === "checkout";
};

/**
 * コマンドの中のブランチの切り替え（git switch・git checkout <ブランチ>・gh pr checkout）の場所の一覧。
 * ファイルを戻す checkout（-- のあるもの）は数えない。1つのコマンドの中を全部見る
 */
export const switchPlaces = (command, cwd, tool) => {
  const places = [];
  for (const found of headsOf(command, tool)) {
    const git = gitHead(found);
    const switches = git?.sub === "switch" || (git?.sub === "checkout" && !git.args.includes("--"));
    if (switches) places.push(gitPlace(git, cwd));
    else if (isPrCheckout(found.words)) places.push(gitPlace(found, cwd));
  }
  return places;
};
