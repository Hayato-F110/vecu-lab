// PreToolUse の Hook：.claude/ に未コミットの変更があるときの git stash（変更を退避する形）を、実行の前に止める。
// 理由：.claude/settings.json の変更を退避すると、その間は deny などの決まりがその場で外れる。
// 退避しない操作（list・show・apply・pop など）は止めない。-a・--all は、Git の対象外のファイル
// （.claude/settings.local.json・作業場所のフォルダ）も退避するので、変更が見えなくても止める。
// 止めたら、標準エラーの文が Claude に渡る（終了コード 2）。Hook が失敗したときも止める側に倒す。
import { spawnSync } from "node:child_process";
import path from "node:path";

import { readStdin } from "./hook-io.mjs";
import { gitCall } from "./git-call.mjs";
import { readCommands } from "./shell-commands.mjs";

const BLOCK = 2;
const NOT_STASH_AWAY = new Set(["list", "show", "apply", "pop", "drop", "clear", "branch", "create", "store"]);
// git status の1回の時間の上限。settings.json の、この Hook の時間の制限（10秒）より短くする
const GIT_LIMIT_MS = 3_000;

/** 1つの git の呼び出しが退避の stash なら { all, unknown, dir }、そうでなければ null */
const stashIn = ({ sub, args, unknown, dir }) => {
  if (sub !== "stash") return null;
  // 引数なしの git stash も、NOT_STASH_AWAY にないので退避とみなす
  if (NOT_STASH_AWAY.has(args[0])) return null;
  // --all は省略形（--al・--a）も git が受け付ける
  const all = args.some((t) => /^--a(?:l(?:l)?)?$/.test(t) || /^-[A-Za-z]*a[A-Za-z]*$/.test(t));
  return { all, unknown, dir };
};

/**
 * 変更を退避する git stash があれば { all, unknown, dirs }、なければ null。1つのコマンドの中の stash を全部見る。
 * all：-a・--all がある。unknown：--git-dir・--work-tree や、戻り先の分からない popd で、場所を決められない。
 * dirs：各 stash が働く場所（git -C の値・同じコマンドの中の直前の cd の先。なければ null）
 */
export const findStash = (command, tool = "Bash") => {
  const found = readCommands(command, tool)
    .map((c) => gitCall(c))
    .map((git) => (git === null ? null : stashIn(git)))
    .filter((stash) => stash !== null);
  if (found.length === 0) return null;
  return {
    all: found.some((s) => s.all),
    unknown: found.some((s) => s.unknown),
    dirs: [...new Set(found.map((s) => s.dir))],
  };
};

// 止めた文に載せる、変更の数
const SHOWN_CHANGES = 5;

/** 止める理由（文字列）か、止めないなら null。changes は .claude/ の git status --porcelain の行 */
export const stashDecision = (command, changes, tool = "Bash") => {
  const stash = findStash(command, tool);
  if (stash === null) return null;
  const head = "止めました：.claude/ の設定を退避しうる git stash は使わない決まりです（CLAUDE.md・安全）。";
  const why = "設定（.claude/settings.json・settings.local.json）を退避すると、その間 deny などの決まりが外れます。";
  if (stash.all) {
    return `${head}${why}-a・--all は Git の対象外の設定も退避するので、変更の有無にかかわらず止めます。\n`;
  }
  if (stash.unknown) {
    return `${head}${why}--git-dir・--work-tree や popd があると、どこの .claude/ かを決められないので止めます。\n`;
  }
  if (changes.length === 0) return null;
  return `${head}${why}変更：${changes.slice(0, SHOWN_CHANGES).join(" / ")}。先にコミットするか、作業場所を分けてください。\n`;
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  if (!["Bash", "PowerShell"].includes(input.tool_name)) return;
  const command = input.tool_input?.command;
  const stash = findStash(command, input.tool_name);
  if (stash === null) return;
  const base = input.cwd || process.cwd();
  // ":/.claude" はリポジトリの一番上からの場所（作業の場所がサブフォルダでも .claude/ を見る）
  const changes = stash.dirs.flatMap((dir) => {
    const status = spawnSync("git", ["status", "--porcelain", "--", ":/.claude"], {
      cwd: dir ? path.resolve(base, dir) : base,
      encoding: "utf8",
      timeout: GIT_LIMIT_MS,
    });
    // git が読めないとき（場所がない・リポジトリでない・時間切れ）は、安全のほうに倒して止める
    return status.status === 0 ? status.stdout.split("\n").filter(Boolean) : ["（git status が読めなかった）"];
  });
  const reason = stashDecision(command, changes, input.tool_name);
  if (reason === null) return;
  process.stderr.write(reason);
  process.exit(BLOCK);
};

// テストから import したときは動かさない（ほかの Hook と同じ書き方）
if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("guard-settings-stash.mjs")) {
  main().catch((error) => {
    // 失敗したら止める側に倒す（settings.json の onFailure: block と同じ向き）
    process.stderr.write(`guard-settings-stash の Hook でエラー（止めました）：${error}\n`);
    process.exit(BLOCK);
  });
}
