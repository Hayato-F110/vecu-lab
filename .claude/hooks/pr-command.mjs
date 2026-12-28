// コマンドの文字から、場所とブランチを読み取る部品（review-before-pr.mjs が使う）。
// 見るもの：gh pr create・git commit・ブランチの切り替えが、どのフォルダで動くか

import path from "node:path";

import { gitCall } from "./git-call.mjs";
import { optionValue, readCommands, skipOptions, withoutPrefix } from "./shell-commands.mjs";
import { nameOf } from "./work-place.mjs";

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

/** gh pr の呼び出し { sub, args }。違えば null。-R 持ち主/名前 は、pr の前にも後ろにも書ける */
const prCall = ({ words }) => {
  if (nameOf(words[0]) !== "gh") return null;
  const repo = ["-R", "--repo"];
  const [group, ...rest] = skipOptions(words.slice(1), repo);
  const [sub, ...args] = skipOptions(rest, repo);
  return group === "pr" ? { sub, args } : null;
};

const isCreate = (found) => ["create", "new"].includes(prCall(found)?.sub);
/**
 * コマンドの中の gh pr create（別名は new）。前置きが付いても、ほかのシェルに渡した文の中でも見つける。なければ undefined。
 * 道具が分からなければ、Bash と PowerShell の両方の読み方で探す
 */
const findPrCreate = (command, tool) => {
  const found = (tool === undefined ? ["Bash", "PowerShell"] : [tool]).flatMap((t) => headsOf(command, t)).find(isCreate);
  return found === undefined ? undefined : { ...found, ...prCall(found) };
};
/** PR の作成が2つ以上あるか。場所・ブランチ・説明は、最初の1つしか確かめない */
export const hasManyCreates = (command, tool) => headsOf(command, tool).filter(isCreate).length > 1;
export const isPrCreate = (command, tool) => findPrCreate(command, tool) !== undefined;

// gh pr create の、値を取らない短い指定（--draft・--editor・--fill・--web）
const PR_FLAGS = "defw";
/** gh pr create の指定の値（--head x・--head=x・-H x・-Hx・-dH x）。なければ null */
export const prOption = (command, tool, long, short) =>
  optionValue(findPrCreate(command, tool)?.args ?? [], [long, short], PR_FLAGS);

/** gh pr create が働く場所（移動と、入力の cwd から）。大文字と小文字は、書いたまま */
export const prFolder = (command, cwd, tool) => resolveIn(cwd ?? ".", findPrCreate(command, tool)?.dir ?? ".");

/** PR のブランチの場所と、--head で指したブランチ（持ち主:ブランチ は、: のあと） */
export const prPlace = (command, cwd, tool) => ({
  dir: norm(prFolder(command, cwd, tool)),
  head: prOption(command, tool, "--head", "-H")?.replace(/^[^:]*:/, "") ?? null,
});

// 実行しないと分からない値：変数・$( )・PowerShell の (…)・xargs の {}
const UNKNOWN = /[$`]|(?:^|\/)\(|\{\}/;
/**
 * PR の場所かブランチが、実行しないと分からないか（cd "$(…)"・--head "$NAME"・戻り先の分からない cd -）。
 * 分からないまま通すと、違う場所の差分を見て、レビューのないコードを見逃す
 */
export const isPrPlaceUnknown = (command, tool) => {
  const found = findPrCreate(command, tool);
  return found?.lost === true || [found?.dir, prOption(command, tool, "--head", "-H")].some((s) => UNKNOWN.test(s ?? ""));
};

/** gh pr create より前に、PR の中身を変える命令（切り替え・コミット・作業場所の追加）があるか。Hook が見る差分は、変える前のもの */
export const changesBeforePr = (command, tool) => {
  const heads = headsOf(command, tool);
  return heads.slice(0, Math.max(0, heads.findIndex(isCreate))).some((found) => {
    const git = gitHead(found);
    return ["switch", "checkout", "commit"].includes(git?.sub) || (git?.sub === "worktree" && git.args[0] === "add") || prCall(found)?.sub === "checkout";
  });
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
    else if (prCall(found)?.sub === "checkout") places.push(gitPlace(found, cwd));
  }
  return places;
};
