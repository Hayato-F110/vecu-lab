// SessionStart・PostToolUse（Bash・PowerShell）の Hook：どの作業場所でも、未コミットのファイルの中身が origin/main と同じなら、
// マージ済みの変更の残りとして、追加の文脈（additionalContext）で Claude に知らせる。止めない・消さない。
// 理由：元の場所で直した文書を、別の作業場所からコミットしてマージすると、元の場所に同じ変更が残る。
// 中身が違うファイルは、まだ main にない変更なので、分けて出す（消してよいと誤解させないため）。
// 見ないもの：gh pr merge だけでは手元の origin/main が変わらないので、次に fetch・pull をしたときに知らせる。

import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { lstatSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";

import { readStdin } from "./hook-io.mjs";

const MAIN = "refs/remotes/origin/main";
const SHOWN = 10;
const MAX_TRIES = 3;
// 登録した時間（10秒）で止められる前に、自分で終わる（テストでは LEFTOVER_CHANGES_LIMIT_MS で変える）
const DEADLINE = Date.now() + Number(process.env.LEFTOVER_CHANGES_LIMIT_MS || 8000);

/** Git の出力。失敗（Git でない場所・フォルダがない・時間切れ）なら null */
const git = (cwd, args, input) => {
  const r = spawnSync("git", ["-C", cwd, "--no-optional-locks", ...args], {
    encoding: "utf8",
    timeout: Math.max(1, DEADLINE - Date.now()),
    maxBuffer: 64 * 1024 * 1024,
    input,
  });
  return r.status === 0 ? r.stdout : null;
};

const isFile = (name) => {
  try {
    return lstatSync(name).isFile();
  } catch {
    // 見られないものは、ファイルではないとして扱う（消えたファイルなど）
    return false;
  }
};
const exists = (name) => {
  try {
    lstatSync(name);
    return true;
  } catch {
    // 見られないものは、ないとして扱う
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

/** その版のファイルの名前 → 権限と中身のハッシュ。読めなければ null */
const filesOf = (cwd, commit) => {
  const text = git(cwd, ["ls-tree", "-r", "-z", "--full-tree", commit]);
  if (text === null) return null;
  const lines = text.split("\0").filter(Boolean);
  return new Map(
    lines.map((line) => {
      const [mode, , hash] = line.split(/[ \t]/);
      return [line.slice(line.indexOf("\t") + 1), `${mode} ${hash}`];
    }),
  );
};

/** main の取り込みなどの途中か。途中のファイルは、main と同じ中身でも残りではない。分からなければ null */
const inProgress = (place) => {
  const folder = git(place, ["rev-parse", "--absolute-git-dir"])?.trim();
  if (!folder) return null;
  const marks = ["MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-merge", "rebase-apply"];
  return marks.some((mark) => exists(path.join(folder, mark)));
};

// git status（--porcelain=v2）の1行の、空白で分けた欄の位置。名前の前にある欄の数は、衝突（u）だけ多い
const MODE_FIELD = 5;
const FIELDS_BEFORE_NAME = 8;
const FIELDS_BEFORE_NAME_IN_CONFLICT = 10;

/** git status（--porcelain=v2）の1行を、準備した側・作業中の側の印と、権限と、名前に分ける */
const readChange = (line) => {
  if (line.startsWith("? ")) return { index: "?", work: "?", mode: null, name: line.slice(2) };
  const words = line.split(" ");
  const skip = words[0] === "u" ? FIELDS_BEFORE_NAME_IN_CONFLICT : FIELDS_BEFORE_NAME;
  return { index: words[1][0], work: words[1][1], mode: words[MODE_FIELD], name: words.slice(skip).join(" ") };
};

/** 作業中のファイルの中身のハッシュ（名前 → ハッシュ）。調べられなければ null */
const hashesOf = (place, names) => {
  const files = names.filter((name) => isFile(path.join(place, name)));
  if (files.length === 0) return new Map();
  // 改行の違いなどは、Git がコミットするときと同じ形にそろえてから比べる
  const hashes = git(place, ["hash-object", "--stdin-paths"], `${files.join("\n")}\n`);
  if (hashes === null) return null;
  const lines = hashes.split("\n");
  return new Map(files.map((name, i) => [name, lines[i]]));
};

/** 未コミットの変更が、main と同じ中身か。files は { before：分かれた所, head：最後のコミット, now：作業中, main } の、名前 → 中身の印 */
const isSameAsMain = ({ index, work, mode, name }, place, { before, head, now, main }) => {
  // この場所のブランチが触ったファイルは、main と同じ中身でも、取り消しの途中かもしれない
  if (head.get(name) !== before.get(name)) return false;
  // コミットの準備をしたあとに、また直したもの。準備した中身は、main にないかもしれない
  if (index !== "." && index !== "?" && work !== ".") return false;
  // 消した（Git の管理から外しただけのものも含む）
  if (index === "D" || work === "D") return !main.has(name) && !exists(path.join(place, name));
  const [mainMode, mainHash] = (main.get(name) ?? "").split(" ");
  // 新規のファイルの権限は、Git がまだ持っていないので比べない
  return now.has(name) && now.get(name) === mainHash && (mode === null || mode === mainMode);
};

/** 知らせる文に出す名前。重なりを除いて並べ、新しく作ったものには印を付ける */
const labelsOf = (names, changes, head) => {
  const added = new Set(changes.filter((c) => c.index === "?" || c.index === "A").map(({ name }) => name));
  return [...new Set(names)].sort().map((name) => (added.has(name) && !head.has(name) ? `${name}（新規）` : name));
};

/** 未コミットのファイルを、main と同じ中身（same）と、違う中身（other）に分ける。調べられなければ null */
const sortChanges = (place, main) => {
  const status = git(place, ["status", "--porcelain=v2", "-z", "--no-renames", "--untracked-files=all"]);
  const busy = inProgress(place);
  if (status === null || busy === null) return null;
  const changes = status.split("\0").filter(Boolean).map(readChange);
  if (busy || changes.length === 0) return { same: [], other: [] };

  const names = changes.map(({ name }) => name);
  const base = git(place, ["merge-base", "HEAD", MAIN])?.trim();
  const before = base && filesOf(place, base);
  const head = before && filesOf(place, "HEAD");
  const now = head && hashesOf(place, names);
  if (!now) return null;

  const files = { before, head, now, main };
  const different = new Set(changes.filter((c) => !isSameAsMain(c, place, files)).map(({ name }) => name));
  const label = (wanted) => labelsOf(wanted, changes, head);
  return { same: label(names.filter((n) => !different.has(n))), other: label(names.filter((n) => different.has(n))) };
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

// 前に見た origin/main の番号と、見た回数を、一時フォルダに置く（テストでは LEFTOVER_CHANGES_STATE_DIR で場所を変える）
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

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  const root = process.env.CLAUDE_PROJECT_DIR || input.cwd;
  if (typeof root !== "string" || root === "") return;
  const commit = git(root, ["rev-parse", "--verify", "-q", MAIN])?.trim();
  if (!commit) return;
  const hookEventName = input.hook_event_name === "SessionStart" ? "SessionStart" : "PostToolUse";
  const file = stateFile(root);
  // コマンドのたびに全部の場所を見ると遅い。main が変わったときだけ見る。
  // 調べられない場所があれば、次のコマンドのあとにもう一度見る（同じ main について3回まで）
  const [last, tries] = seen(file).split(" ");
  const count = last === commit ? Number(tries) : 0;
  if (hookEventName === "PostToolUse" && count >= MAX_TRIES) return;
  remember(file, `${commit} ${count + 1}`); // 途中で止められても、回数は残る
  const { warning: additionalContext, complete } = leftovers(root);
  if (complete) remember(file, `${commit} ${MAX_TRIES}`);
  if (additionalContext === "") return;
  process.stdout.write(JSON.stringify({ hookSpecificOutput: { hookEventName, additionalContext } }));
};

if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("leftover-changes.mjs")) {
  main().catch((error) => {
    // 知らせるだけの Hook なので、読めないときは何もしない
    console.error(`leftover-changes を実行できませんでした：${error.message}`);
  });
}
