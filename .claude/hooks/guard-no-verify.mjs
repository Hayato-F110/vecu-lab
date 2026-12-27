// PreToolUse の Hook：git の確認の仕組みを飛ばす指定（--no-verify・commit の -n・--no-gpg-sign・
// -c commit.gpgsign=false・-c core.hooksPath=…）を見つけたら、実行の前に止める。
// 理由：確認の仕組みを飛ばすと、ほかの守りが全部効かなくなる。飛ばすのはオーナーが頼んだときだけで、
//       そのときはオーナーが自分で実行する。
// 止めたら、標準エラーの文が Claude に渡る（終了コード 2）。Hook が失敗したときも止める側に倒す。
import { readStdin } from "./hook-io.mjs";
import { gitCall } from "./git-call.mjs";
import { readCommands } from "./shell-commands.mjs";

const BLOCK = 2;

// 次の語を値に取る指定。値の中の「--no-verify」「-n」は文なので、指定とみなさない。
// サブコマンドで分ける（rebase・am の -m や、merge の --squash、pull の -t は、値を取らない）
const TEXT_SUBS = new Set(["merge", "cherry-pick", "revert", "tag", "stash", "notes"]);
const TEXT_OPTIONS = ["-m", "--message", "-F", "--file"];
const COMMIT_OPTIONS = [
  ...TEXT_OPTIONS, "-C", "--reuse-message", "-c", "--reedit-message", "-t", "--template",
  "--author", "--date", "--fixup", "--squash", "--trailer",
]; // prettier-ignore
// commit の短い指定をまとめた形（-anm x）で、後ろが全部その指定の値になる文字。前の5つは、次の語を値に取る
const SHORT_VALUES = "mFCctuS";
const NEXT_VALUES = "mFCct";
// 探す言葉を指定の後ろに書くもの。--no-verify という指定がない
const SEARCHES = new Set(["grep", "log"]);

// 確認の仕組み（Git の hook）が動くサブコマンド。読むだけの git に core.hooksPath を付けるのは通す
const CHECKED = new Set(["commit", "push", "merge", "pull", "rebase", "am", "cherry-pick", "revert"]);

const skippedByConfig = (config, sub) => {
  if (/^commit\.gpgsign=(false|no|off|0|)$/i.test(config)) return "-c commit.gpgsign=false（署名を飛ばす）";
  return CHECKED.has(sub) && /^core\.hookspath=/i.test(config) ? "-c core.hooksPath（確認の仕組みの置き場所を替える）" : null;
};

/** -an のように、まとめた短い指定の中に -n があるか */
const hasShortN = (word) => {
  if (!/^-[A-Za-z]/.test(word)) return false;
  const at = [...word].findIndex((letter, i) => i > 0 && (letter === "n" || SHORT_VALUES.includes(letter)));
  return word[at] === "n";
};
/** 次の語が、この指定の値か。commit の -am のように、まとめた形の最後が値を取る指定のときも */
const takesNext = (word, sub) => {
  if (sub !== "commit") return TEXT_SUBS.has(sub) && TEXT_OPTIONS.includes(word);
  if (COMMIT_OPTIONS.includes(word)) return true;
  // 値を取る文字のあとに何か続けば、それが値（-m"test"・-Sm）。次の語は値でない
  const at = [...word].findIndex((letter, i) => i > 0 && SHORT_VALUES.includes(letter));
  return /^-[A-Za-z]+$/.test(word) && at === word.length - 1 && NEXT_VALUES.includes(word[at]) && !hasShortN(word);
};

const skippedByOption = (word, sub) => {
  // git は、ほかと区別できる長さまで省いた形も受け付ける（--no-verif）
  if (word.length >= "--no-veri".length && "--no-verify".startsWith(word)) return "--no-verify（コミット前・push 前の確認を飛ばす）";
  if (word.length >= "--no-g".length && "--no-gpg-sign".startsWith(word)) return "--no-gpg-sign（署名を飛ばす）";
  return sub === "commit" && hasShortN(word) ? "commit の -n（--no-verify と同じ）" : null;
};

/** 1つの git の呼び出しが、確認を飛ばす理由か、null */
const skippedBy = ({ sub, args, configs }) => {
  const byConfig = configs.map((c) => skippedByConfig(c, sub)).find((r) => r !== null);
  if (byConfig !== undefined) return byConfig;
  if (SEARCHES.has(sub)) return null;
  for (let i = 0; i < args.length && args[i] !== "--"; i += takesNext(args[i], sub) ? 2 : 1) {
    const reason = skippedByOption(args[i], sub);
    if (reason !== null) return reason;
  }
  return null;
};

/** 止める理由（文字列）か、止めないなら null */
export const findSkippedCheck = (command, tool = "Bash") => {
  for (const found of readCommands(command, tool)) {
    const git = gitCall(found);
    const reason = git === null ? null : skippedBy(git);
    if (reason !== null) return reason;
  }
  return null;
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  if (!["Bash", "PowerShell"].includes(input.tool_name)) return;
  const reason = findSkippedCheck(input.tool_input?.command, input.tool_name);
  if (reason === null) return;
  process.stderr.write(
    `止めました：${reason} があります。確認の仕組みは飛ばさない決まりです。` +
      "指定を外して実行してください。確認が落ちたら、飛ばさずに原因を直してください。\n",
  );
  process.exit(BLOCK);
};

// テストから import したときは動かさない（ほかの Hook と同じ書き方）
if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("guard-no-verify.mjs")) {
  main().catch((error) => {
    process.stderr.write(`guard-no-verify の Hook でエラー（止めました）：${error}\n`);
    process.exit(BLOCK);
  });
}
