// コマンドの文字から、場所とブランチを読み取る部品（review-before-pr.mjs が使う）。
// 見るもの：gh pr create・git commit・ブランチの切り替えが、どのフォルダで動くか

import path from "node:path";

// コマンドの位置（行の頭か ; & | ( のあと）。前に付けた環境の指定（GH_PROMPT_DISABLED=1 など）も許す
const AT_COMMAND = String.raw`(?:^|[;&|\n(]\s*)(?:[A-Za-z_]\w*=\S*\s+)*`;
const PATH_ARG = String.raw`("([^"]+)"|'([^']+)'|(\S+?))`;
// git と commit の間の指定（-C 場所、-c 設定、--no-pager など）
const GIT_OPTS = String.raw`((?:\s+(?:-C\s+(?:"[^"]+"|'[^']+'|\S+)|-c\s+\S+|--[\w-]+(?:=\S+)?))*)`;

/** heredoc（<<'EOF' … EOF）と PowerShell のヒアストリング（@' … '@）の中身を取り除く（中の語をコマンドとみなさない） */
export const stripQuoted = (command) =>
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

/** コマンドの先頭の cd X && ／ cd X; ／ Set-Location X; ／ Push-Location X; の場所（なければ null） */
export const leadingDir = (command) => {
  const m = String(command ?? "").match(
    new RegExp(String.raw`^\s*(?:cd|Set-Location|Push-Location|sl|pushd)\s+${PATH_ARG}\s*(?:&&|;)`, "i"),
  );
  return m ? unquote(m) : null;
};

export const isPrCreate = (command) =>
  new RegExp(`${AT_COMMAND}gh\\s+pr\\s+create\\b`, "m").test(stripQuoted(command));

/** PR のブランチの場所（先頭の cd などか、入力の cwd）と、--head で指したブランチ */
export const prPlace = (command, cwd) => {
  const s = stripQuoted(command);
  const dir = leadingDir(s);
  const m = s.match(/(?:--head[=\s]+|\s-H\s+)("([^"]+)"|'([^']+)'|(\S+))/);
  // owner:branch の形は、: のあとをブランチとする
  const head = m ? unquote(m).replace(/^[^:]*:/, "") : null;
  return { dir: norm(resolveIn(cwd ?? ".", dir ?? ".")), head };
};

/** コマンドがコミットなら、その場所（git -C、先頭の cd など、入力の cwd の順）。コミットでなければ null */
export const commitPlace = (command, cwd) => {
  const s = stripQuoted(command);
  const m = s.match(new RegExp(String.raw`${AT_COMMAND}git${GIT_OPTS}\s+commit\b`, "m"));
  if (m === null) return null;
  const base = resolveIn(cwd ?? ".", leadingDir(s) ?? ".");
  const c = unquote(String(m[1] ?? "").match(new RegExp(String.raw`-C\s+${PATH_ARG}(?=\s|$)`)));
  return norm(c === null ? base : resolveIn(base, c));
};

/**
 * コマンドの中のブランチの切り替え（git switch・git checkout <ブランチ>・gh pr checkout）の場所の一覧。
 * ファイルを戻す checkout（-- のあるもの）は数えない。1つのコマンドの中を全部見る
 */
export const switchPlaces = (command, cwd) => {
  const s = stripQuoted(command);
  const base = resolveIn(cwd ?? ".", leadingDir(s) ?? ".");
  const places = [];
  const git = new RegExp(String.raw`${AT_COMMAND}git${GIT_OPTS}\s+(switch|checkout)\b([^\n;&|]*)`, "gm");
  for (const m of s.matchAll(git)) {
    if (m[2] === "checkout" && /(^|\s)--(\s|$)/.test(m[3])) continue;
    const c = unquote(String(m[1] ?? "").match(new RegExp(String.raw`-C\s+${PATH_ARG}(?=\s|$)`)));
    places.push(norm(c === null ? base : resolveIn(base, c)));
  }
  if (new RegExp(`${AT_COMMAND}gh\\s+pr\\s+checkout\\b`, "m").test(s)) places.push(norm(base));
  return places;
};
