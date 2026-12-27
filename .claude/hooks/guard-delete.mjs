// PreToolUse の Hook：ファイル・ブランチを消す操作、履歴を書き換える操作を見つけたら、オーナーに確認を出す
// （permissionDecision: "ask"。auto モードでも確認の画面が出る）。
// 理由：settings.json の ask は、文の始めが rm などの決まった形だけで、前置きの付いた rm や find -delete などは通る。
//       CLAUDE.md「必ず止まってオーナーの承認をもらう」の1を、書くだけでなく仕組みで止める。
// 通すもの（CLAUDE.md の例外）：git branch -d、git push origin --delete、cmd /c rmdir（/s なし。ジャンクションを外す）、
//       git worktree remove（--force なし）。リモートの枝は、コミットが Git（手元の記録か PR）に残り、元に戻せるため。
// 公式：https://code.claude.com/docs/en/hooks （PreToolUse の hookSpecificOutput.permissionDecision）
import { readStdin } from "./hook-io.mjs";
import { gitCall } from "./git-call.mjs";
import { readCommands, skipOptions, withoutPrefix } from "./shell-commands.mjs";
import { nameOf } from "./work-place.mjs";

// xargs の、値を取る指定
const XARGS_VALUES = ["-I", "-n", "-P", "-d", "-L", "-s", "-a", "-E"];
// find で、見つけたものごとに命令を動かす指定
const EXECS = new Set(["-exec", "-execdir", "-ok", "-okdir"]);
// PowerShell では rm・del・rd・rmdir・ri・erase はどれも Remove-Item の別名（中身ごと消せる）
const REMOVE_ITEM = new Set(["remove-item", "rm", "del", "ri", "rd", "rmdir", "erase"]);

/** 実際に動く命令の語の並び。前置き（X=1・sudo・do など）を外し、find -exec と xargs のあとの命令も入れる */
const headsOf = (words) => {
  const head = withoutPrefix(words);
  const name = nameOf(head[0]);
  if (name === "xargs") return [head, ...headsOf(skipOptions(head.slice(1), XARGS_VALUES))];
  if (name !== "find") return [head];
  const execs = head.flatMap((w, i) => (EXECS.has(w) ? [i] : []));
  return [head, ...execs.flatMap((at, k) => headsOf(head.slice(at + 1, execs[k + 1])))];
};

/** 短い指定（-Df など、まとめた形も）の中に、letters のどれかがあるか */
const hasShort = (args, letters) => args.some((a) => /^-[A-Za-z]+$/.test(a) && [...letters].some((l) => a.includes(l)));
/** 長い指定があるか。git は、ほかと区別できる長さ（shortest）まで省いた形も受け付ける */
const hasLong = (args, full, shortest) => args.some((a) => a.startsWith(shortest) && full.startsWith(a.split("=")[0]));
/** git clean の -e（除外する名前）の値を外した指定。値の中の n を、試すだけの -n と取り違えないため */
const withoutExcluded = (args) =>
  args.filter((_, i) => !/^-[A-Za-z]*e$/.test(args[i - 1] ?? "")).map((a) => a.replace(/^(-[A-Za-df-z]*)e.*$/, "$1"));
const hasForce = (args) => args.some((a) => a.startsWith("--forc")) || hasShort(args, "f");

// git のサブコマンドごとの、消す・書き換える形か。args は、サブコマンドの後ろの語
const GIT_RULES = {
  rm: ["git rm", (args) => !args.includes("--cached")],
  branch: [
    "git branch -D",
    (args) => hasShort(args, "D") || (hasForce(args) && (hasShort(args, "d") || hasLong(args, "--delete", "--d"))),
  ],
  push: ["git push --force", (args) => hasForce(args) || args.some((a) => /^\+\S/.test(a))],
  reset: ["git reset --hard", (args) => hasLong(args, "--hard", "--h")],
  clean: ["git clean", (args) => !hasShort(withoutExcluded(args), "n") && !hasLong(args, "--dry-run", "--d")],
  worktree: ["git worktree remove --force", (args) => args[0] === "remove" && hasForce(args)],
};
const destructiveGit = (head) => {
  const git = nameOf(head[0]) === "git" ? gitCall({ words: head }) : null;
  const rule = Object.hasOwn(GIT_RULES, git?.sub ?? "") ? GIT_RULES[git.sub] : null;
  return rule !== null && rule[1](git.args) ? rule[0] : null;
};

/** ファイルを消す命令か。同じ名前でも、動かすシェル（tool）で意味が違う */
const destructiveFile = (head, tool) => {
  const name = nameOf(head[0]);
  if (tool === "PowerShell" && REMOVE_ITEM.has(name)) return "Remove-Item";
  // cmd /c rmdir（/s なし）は、ジャンクションを外すだけなので通す
  if (name === "rmdir" || name === "rd") return head.some((w) => /^(?:\/{1,2}[a-z])+$/i.test(w) && /\/s/i.test(w)) ? "rmdir /s" : null;
  // cmd・PowerShell の中でも、Git に付いてくる rm.exe・find.exe などが動く
  if (tool === "cmd" && (name === "del" || name === "erase")) return "del";
  if (name === "rm" || name === "unlink") return name;
  return name === "find" && head.includes("-delete") ? "find -delete" : null;
};

/** 見つけた操作の名前（文字列）か、なければ null */
export const findDestructive = (command, toolName) => {
  if (toolName !== "Bash" && toolName !== "PowerShell") return null;
  for (const { words, tool } of readCommands(command, toolName)) {
    for (const head of headsOf(words)) {
      const found = destructiveFile(head, tool) ?? destructiveGit(head);
      if (found !== null) return found;
    }
  }
  return null;
};

const ask = (reason) => {
  process.stdout.write(
    JSON.stringify({
      hookSpecificOutput: {
        hookEventName: "PreToolUse",
        permissionDecision: "ask",
        permissionDecisionReason: reason,
      },
    }),
  );
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  const found = findDestructive(input.tool_input?.command, input.tool_name);
  if (found === null) return;
  ask(
    `${found} は、ファイル・ブランチを消すか履歴を書き換える操作です（CLAUDE.md「必ず止まってオーナーの承認をもらう」の1）。` +
      "オーナーが確かめてから実行します。",
  );
};

// テストから import したときは動かさない（guard-long-foreground.mjs と同じ書き方）
if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("guard-delete.mjs")) {
  main().catch((error) => {
    // 入力を読めないときは、通さずに確認を出す（消す操作を守る Hook なので、安全な側に倒す）
    ask(`guard-delete が入力を読めませんでした（${error.message}）。念のため確認します。`);
  });
}
