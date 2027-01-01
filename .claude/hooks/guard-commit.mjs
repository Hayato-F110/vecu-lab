// PreToolUse の Hook（Bash・PowerShell）：次の3つを止める（終了コード 2）。
// 1. 検査（pytest・npm test・lint・build・ruff・node --test など）と git commit を、「&&」以外でつないだコマンド
//    理由：「;」などでつなぐと、検査が落ちてもコミットされる
// 2. git add -A・--all・.（ファイルを名前で指定する）
//    理由：見ていないファイル（秘密情報・作業の途中のもの）まで入る
// 3. cd（Set-Location など）と git を1つのコマンドに書くこと
//    理由：別のフォルダへの cd と git を1つに書くと許可の確認が出る（https://code.claude.com/docs/en/permissions ）。
//          今いる場所への cd は、Claude Code が Hook の前に取り除くので止まらない。サブエージェントは、呼び出しごとに場所が
//          戻り、cd を先に呼べないので、3 だけ通す
// 入力の形は https://code.claude.com/docs/en/hooks で確かめた
// （Bash も PowerShell も tool_input.command）。
// 守れないこと：検査を別のコマンドで流し、落ちた結果を見ずにコミットした場合。bash -c "…"・eval の中の git（検査の名前は、sh -c の中も見る）と、
// 変数・関数・別名・docker compose exec を通した呼び出し。xargs が git add に渡すファイルの名前。git commit -a・git add -u（追っているファイルだけを足す）。check; [ $? -eq 0 ] && git commit や { 検査; } && git commit のような、
// 「&&」だけでない形は、正しくても止める（「&&」に書き直せる）。git add $(pwd) など、実行しないと分からない指定は止められない。
// 初めから全部を防ぐ仕組みではなく、これまでの失敗の形をうっかり繰り返さないためのもの。
import { readStdin } from "./hook-io.mjs";
import { GIT_VALUES } from "./git-call.mjs";
import { OUTER, QUOTED, readCommands, skipOptions, withoutPrefix } from "./shell-commands.mjs";
import { isMove, nameOf } from "./work-place.mjs";

const BLOCK = 2;

/** git の命令なら、サブコマンドから後ろの語。違えば null */
const gitArgs = (words) => {
  const w = withoutPrefix(words);
  return nameOf(w[0]) === "git" ? skipOptions(w.slice(1), GIT_VALUES) : null;
};

const UV_VALUES = ["--with", "--group", "--extra", "--directory", "--project", "--env-file", "--package", "--from", "-p", "--python"];
const NPM_VALUES = ["--prefix", "-C", "-w", "--workspace"];

// docker compose run の、値を取る指定
const DOCKER_RUN_VALUES = ["-e", "--env", "-v", "--volume", "-w", "--workdir", "-u", "--user", "--name", "--entrypoint", "-p", "--publish"];
const CHECK_SCRIPT = /(?:^|\/)(?:tools\/check(?:\.sh|\.ps1)?|tools\/quick\.py|mutate\.py)$/;

const slashed = (word) => String(word ?? "").replace(/\\/g, "/");
const isPython = (word) => /^python[\d.]*$/.test(nameOf(word));

/** uv run・uvx・npx・python -m を外した、検査の道具から後ろの語 */
const withoutRunner = (words) => {
  let w = words;
  if (w[0] === "uv") {
    w = skipOptions(w.slice(1), UV_VALUES);
    if (w[0] === "run") w = skipOptions(w.slice(1), UV_VALUES);
  } else if (w[0] === "uvx") w = skipOptions(w.slice(1), UV_VALUES);
  else if (w[0] === "npx") w = skipOptions(w.slice(1), ["-p", "--package", "--prefix"]);
  return isPython(w[0]) && w.includes("-m") ? w.slice(w.indexOf("-m") + 1) : w;
};

const isNpmCheck = (words) => {
  const sub = skipOptions(words, NPM_VALUES);
  if (sub[0] === "test" || sub[0] === "t") return true;
  return /^run(-script)?$/.test(sub[0] ?? "") && /^(test|lint|build)\b/.test(skipOptions(sub.slice(1), NPM_VALUES)[0] ?? "");
};
const isTerraformCheck = (words) => {
  const sub = skipOptions(words, []);
  return sub[0] === "validate" || (sub[0] === "fmt" && sub.includes("-check"));
};
// vitest・eslint・tsc・prettier・terraform・npm は、流用したときのために残す。
// どう呼んでも検査になる道具と、呼び方で決まる道具（args は、道具の名前の後ろの語）
const ALWAYS_CHECKS = new Set(["pytest", "vitest", "eslint", "tsc", "ctest", "mypy", "cppcheck"]);
const CHECKS = {
  cmake: (args) => args.includes("--build"),
  vecugen: (args) => args[0] === "check",
  "clang-format": (args) => args.includes("--dry-run") || args.includes("-n"),
  ruff: (args) => args[0] === "check" || (args[0] === "format" && args.includes("--check")),
  prettier: (args) => args.includes("--check") || args.includes("-c"),
  node: (args) => args.includes("--test"),
  terraform: isTerraformCheck,
  npm: isNpmCheck,
};

const isCheck = (words) => {
  let w = withoutPrefix(words);
  // コンテナの中・sh に渡す検査は、中の命令で見る
  if (nameOf(w[0]) === "docker" && w[1] === "compose" && w.includes("run"))
    return isCheck(skipOptions(w.slice(w.indexOf("run") + 1), DOCKER_RUN_VALUES).slice(1));
  if (["sh", "bash"].includes(nameOf(w[0]))) {
    if (w[1] === "-c") return /tools\/(?:check|quick\.py)|mutate\.py|\b(?:pytest|ctest|mypy|ruff)\b/.test(w[2] ?? "");
    w = w.slice(1);
  }
  w = withoutRunner(w);
  if (CHECK_SCRIPT.test(slashed(w[isPython(w[0]) ? 1 : 0]))) return true;
  const name = nameOf(w[0]);
  return ALWAYS_CHECKS.has(name) || (Object.hasOwn(CHECKS, name) && CHECKS[name](w.slice(1)));
};

/** 「&&」だけでつないであるか（&& のあとの改行は、コマンドの続き） */
const isAnd = (ops) => ops.length === 0 || (ops[0] === "&&" && ops.slice(1).every((o) => o === "\n"));

// . と .. の組、* だけ、:/（リポジトリの根）。docs/*.md や ../a.py は名前の指定とみなす
const EVERYTHING = /^(?:(?:\.{1,2}[/\\])*(?:\.{0,2}|\*+)|:\/?\.?)$/;

const addsEverything = (args) => {
  let files = false;
  for (const a of args) {
    if (!files && a === "--") files = true;
    else if (!files && (a === "--all" || /^-[a-zA-Z]*A[a-zA-Z]*$/.test(a))) return true;
    else if (a !== "" && EVERYTHING.test(a)) return true;
  }
  return false;
};

/** 止める理由（文字列。複数なら全部）か、止めないなら null */
export const findCommitRisk = (command, tool, { subagent = false } = {}) => {
  if (typeof command !== "string") return null;
  // ほかのシェルに渡す文の中は見ない（検査とコミットの間のつなぎが、外の命令とずれるため）
  const all = readCommands(command, tool).filter((c) => c.kind === OUTER || c.kind === QUOTED);
  const list = all.filter((c) => c.kind === OUTER);
  const git = list.map((c) => gitArgs(c.words));
  const allGit = all.map((c) => gitArgs(c.words));
  const reasons = [];

  const commit = git.findLastIndex((a) => a?.[0] === "commit");
  const check = list.findIndex((c) => isCheck(c.words));
  // 引数の $( ) の中のつなぎは、検査とコミットの間のつなぎではない。x=$(git commit …) は、外の命令（x=）のつなぎで見る
  const end = list.findIndex((c, i) => i >= commit && !c.nested);
  const between = list.slice(check + 1, end + 1).filter((c) => !c.nested || list[check]?.nested);
  const broken = check >= 0 && check < commit && !between.every((c) => isAnd(c.ops));
  // 引用の中の $(検査) の結果は、外の命令（echo など）の結果に隠れる
  if (broken || (commit >= 0 && all.some((c) => c.kind === QUOTED && isCheck(c.words)))) {
    reasons.push(
      "検査と git commit の間に「&&」でないつなぎ（; 改行 | || &）がある。検査が落ちてもコミットされるので、検査からコミットまでを全部「&&」でつなぐ（出力はパイプにせず、ファイルに書いて読む）",
    );
  }
  if (allGit.some((a) => (a?.[0] === "add" || a?.[0] === "stage") && addsEverything(a.slice(1)))) {
    reasons.push("git add -A・--all・. を使っている。git status を見て、ファイルを名前で指定する");
  }
  if (!subagent && allGit.some((a) => a !== null) && all.some((c) => isMove(withoutPrefix(c.words)[0]))) {
    reasons.push("cd と git を1つのコマンドに書いている（許可の確認が出る）。先に cd だけを呼び、次の呼び出しで git を流す（git -C は使わない）");
  }
  return reasons.length === 0 ? null : reasons.join("\n- ");
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  if (!["Bash", "PowerShell"].includes(input.tool_name)) return;
  const reason = findCommitRisk(input.tool_input?.command, input.tool_name, {
    subagent: typeof input.agent_id === "string", // サブエージェントの入力にだけある欄
  });
  if (reason === null) return;
  process.stderr.write(`止めました（CLAUDE.md「コミットの決まり」）：\n- ${reason}\n`);
  process.exit(BLOCK);
};

// テストから import したときは動かさない（ほかの Hook と同じ書き方）
if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("guard-commit.mjs")) {
  main().catch((error) => {
    // 読めないときは通す（コマンドを Hook の故障で止めない）
    console.error(`guard-commit を実行できませんでした（通します）：${error.message}`);
  });
}
