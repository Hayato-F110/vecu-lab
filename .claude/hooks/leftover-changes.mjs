// SessionStart・PostToolUse（Bash）の Hook：どの作業場所でも、未コミットのファイルの中身が origin/main と同じなら、
// マージ済みの変更の残りとして、追加の文脈（additionalContext）で Claude に知らせる。止めない・消さない。
// 理由：元の場所で直した文書を、別の作業場所からコミットしてマージすると、元の場所に同じ変更が残る（2026-12-24 に起きた）。
// 中身が違うファイルは、まだ main にない変更なので、分けて出す（消してよいと誤解させないため）。
// 見ないもの：gh pr merge だけでは手元の origin/main が変わらないので、次に fetch・pull をしたときに知らせる。

import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { lstatSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";

const MAIN = "refs/remotes/origin/main";
const SHOWN = 10;

/** Git の出力。失敗（Git でない場所・フォルダがない・時間切れ）なら null */
const git = (cwd, args, input) => {
  const r = spawnSync("git", ["-C", cwd, "--no-optional-locks", ...args], {
    encoding: "utf8",
    timeout: 5000,
    maxBuffer: 64 * 1024 * 1024,
    input,
  });
  return r.status === 0 ? r.stdout : null;
};

const isFile = (name) => {
  try {
    return lstatSync(name).isFile();
  } catch {
    return false;
  }
};
const exists = (name) => {
  try {
    lstatSync(name);
    return true;
  } catch {
    return false;
  }
};

/** 作業場所の一覧 */
const places = (root) => {
  const text = git(root, ["worktree", "list", "--porcelain", "-z"]);
  if (text === null) return null;
  const names = text.split("\0").filter((line) => line.startsWith("worktree "));
  return names.map((line) => line.slice("worktree ".length)).filter(exists); // フォルダが消えた場所は見ない
};

/** その版のファイルの名前 → 中身のハッシュ。読めなければ null */
const filesOf = (cwd, commit) => {
  const text = git(cwd, ["ls-tree", "-r", "-z", "--full-tree", commit]);
  if (text === null) return null;
  const lines = text.split("\0").filter(Boolean);
  return new Map(lines.map((line) => [line.slice(line.indexOf("\t") + 1), line.split(/[ \t]/)[2]]));
};

/** 未コミットのファイルを、main と同じ中身（same）と、違う中身（other）に分ける。調べられなければ null */
const sortChanges = (place, main) => {
  const status = git(place, ["status", "--porcelain", "-z", "--no-renames", "--untracked-files=all"]);
  if (status === null) return null;
  const changes = status
    .split("\0")
    .filter(Boolean)
    .map((line) => ({ index: line[0], work: line[1], name: line.slice(3) }));
  if (changes.length === 0) return { same: [], other: [] };

  // この場所のブランチが触ったファイルは、main と同じ中身でも、取り消しの途中かもしれない
  const base = git(place, ["merge-base", "HEAD", MAIN])?.trim();
  const before = base && filesOf(place, base);
  const head = before && filesOf(place, "HEAD");
  if (!head) return null;

  const compare = changes.map(({ name }) => name).filter((name) => isFile(path.join(place, name)));
  // 改行の違いなどは、Git がコミットするときと同じ形にそろえてから比べる
  const hashes = compare.length > 0 ? git(place, ["hash-object", "--stdin-paths"], `${compare.join("\n")}\n`) : "";
  if (hashes === null) return null;
  const lines = hashes.split("\n");
  const now = new Map(compare.map((name, i) => [name, lines[i]]));

  const isSame = ({ index, work, name }) => {
    if (head.get(name) !== before.get(name)) return false;
    // コミットの準備をしたあとに、また直したもの。準備した中身は、main にないかもしれない
    if (index !== " " && index !== "?" && work !== " ") return false;
    // 消した（Git の管理から外しただけのものも含む）
    if (index === "D" || work === "D") return !main.has(name) && !exists(path.join(place, name));
    return now.has(name) && now.get(name) === main.get(name);
  };
  const different = new Set(changes.filter((c) => !isSame(c)).map(({ name }) => name));
  const label = (names) => {
    const added = new Set(changes.filter((c) => c.index === "?" || c.index === "A").map(({ name }) => name));
    return [...new Set(names)].sort().map((name) => (added.has(name) && !head.has(name) ? `${name}（新規）` : name));
  };
  const all = changes.map(({ name }) => name);
  return { same: label(all.filter((name) => !different.has(name))), other: label(all.filter((name) => different.has(name))) };
};

const list = (names) =>
  names.slice(0, SHOWN).join("、") + (names.length > SHOWN ? ` ほか${names.length - SHOWN}件` : "");

/** 残っている変更の知らせ（なければ空の文字列）と、全部の場所を調べられたか */
const leftovers = (root) => {
  const main = filesOf(root, MAIN);
  const all = main && places(root);
  if (!all) return { warning: "", complete: false };
  const results = all.map((place) => ({ place, sorted: sortChanges(place, main) }));
  const found = results
    .filter(({ sorted }) => sorted !== null && sorted.same.length > 0)
    .map(
      ({ place, sorted: { same, other } }) =>
        `場所：${place}。main と同じ中身：${list(same)}。` +
        (other.length > 0 ? `まだ main にない変更（消さない）：${list(other)}。` : ""),
    );
  const warning =
    found.length === 0
      ? ""
      : "注意：マージ済みの変更が、未コミットのまま残っています。" +
        found.join("") +
        "main と同じ中身のものだけを、名前を指定して片付けます（変更と削除は git restore --staged --worktree。" +
        "（新規）のファイルを消すのは、オーナーの承認をもらう）。" +
        "ほかの作業場所を動かせない会話なら、オーナーに伝えて引き継ぎに書きます。";
  return { warning, complete: results.every(({ sorted }) => sorted !== null) };
};

// 前に見た origin/main の番号を、一時フォルダに置く（テストでは LEFTOVER_CHANGES_STATE_DIR で場所を変える）
const stateFile = (root) =>
  path.join(
    process.env.LEFTOVER_CHANGES_STATE_DIR || os.tmpdir(),
    `leftover-changes-${createHash("sha256").update(root).digest("hex").slice(0, 16)}.txt`,
  );
const seen = (file) => {
  try {
    return readFileSync(file, "utf8");
  } catch {
    return ""; // 記録がなければ、初めてとして見る
  }
};
const remember = (file, commit) => {
  try {
    mkdirSync(path.dirname(file), { recursive: true });
    writeFileSync(file, commit);
  } catch {
    // 覚えられなくても、知らせは出す
  }
};

const readStdin = async () => {
  const chunks = [];
  for await (const chunk of process.stdin) chunks.push(chunk);
  return Buffer.concat(chunks).toString("utf8");
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  const root = process.env.CLAUDE_PROJECT_DIR || input.cwd;
  if (typeof root !== "string" || root === "") return;
  const commit = git(root, ["rev-parse", "--verify", "-q", MAIN])?.trim();
  if (!commit) return;
  const hookEventName = input.hook_event_name === "SessionStart" ? "SessionStart" : "PostToolUse";
  const file = stateFile(root);
  // コマンドのたびに全部の場所を見ると遅い。main が変わったときだけ見る
  if (hookEventName === "PostToolUse" && seen(file) === commit) return;
  const { warning: additionalContext, complete } = leftovers(root);
  // Git が一時的に失敗したときは、見たことにしない（次のコマンドのあとに、もう一度見る）
  if (complete) remember(file, commit);
  if (additionalContext === "") return;
  process.stdout.write(JSON.stringify({ hookSpecificOutput: { hookEventName, additionalContext } }));
};

if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("leftover-changes.mjs")) {
  main().catch((error) => {
    // 知らせるだけの Hook なので、読めないときは何もしない
    console.error(`leftover-changes を実行できませんでした：${error.message}`);
  });
}
