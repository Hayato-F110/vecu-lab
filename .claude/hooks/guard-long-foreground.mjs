// PreToolUse の Hook：長い処理（全体の検査・pytest・ビルド・CI の見張り）を、裏で動かす指定（run_in_background）なしに
// 呼ぼうとしたら、止めずに、裏で動かす指定を足す（updatedInput。https://code.claude.com/docs/en/hooks ）。
// 書き直しが要るものは止める：検査をパイプにつなぐ、sleep をくり返す待ち、終わらない docker compose up、
// 状態を変える git・gh（コミットなど）と同じコマンドにあるもの。
// 裏で動かす指定を初めから付けたものは、わざと選んだとみなして見ない（パイプの確かめを除く。前から同じ）。
// 理由：表で流すと、終わるまで（数分〜20 分）オーナーのメッセージに答えられない。
//       状況が見えず、待たせることになる。
//       CLAUDE.md の「応答を遅くしない」に書くだけでは止まらなかったので、仕組みで止める。
// 止めたら、標準エラーの文が Claude に渡る（終了コード 2）。

import { GIT_VALUES, nameOf, skipOptions, splitCommands } from "./guard-commit.mjs";

const BLOCK = 2;

// コマンドの先頭（行頭・; && || | ( { のあと）にある呼び出しだけを見る。コミットの文などの説明の中の言葉では止めない
const AT_COMMAND = String.raw`(?:^|[;&|({]\s*|\n\s*)`;
// 前に付く環境変数（CI=1 など）と、命令を包むだけの time・env・command は飛ばす
const PREFIX = String.raw`(?:(?:[A-Za-z_][A-Za-z0-9_]*=\S*|time|env|command)\s+)*`;

// up は -d（裏で起動）がなければ、止めるまで終わらない
const UP_LABEL = "docker compose up（-d なし）";
const COMPOSE_UP = new RegExp(
  AT_COMMAND + PREFIX + String.raw`docker\s+compose\b(?![^\n;&|]*\s(?:-d|--detach)\b)[^\n;&|]*\sup\b`,
);

// このプロジェクトの長い処理：全体の検査（tools/check）、pytest、画面の E2E、docker compose のビルド・前面での起動、
// C のビルドとテスト（cmake --build・make・ninja・ctest）、コンテナの中の検査（docker compose run）
const LONG_COMMANDS = [
  [new RegExp(AT_COMMAND + PREFIX + String.raw`npm\s+run\s+(?:check|e2e)\b`), "npm run check / e2e"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`npx\s+playwright\s+test\b`), "playwright test"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`(?:(?:ba)?sh\s+)?(?:\./)?tools/check(?:\.sh|\.ps1)?\b`), "tools/check"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`(?:uv\s+run\s+(?:--\S+\s+)*)?(?:python\s+-m\s+)?pytest\b`), "pytest"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`docker\s+compose\b[^\n;&|]*\s(?:build|pull)\b`), "docker compose build"],
  [COMPOSE_UP, UP_LABEL],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`cmake\s+--build\b`), "cmake --build"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`(?:make|ninja|ctest)(?=\s|$)`), "make / ninja / ctest"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`docker\s+compose\b[^\n;&|]*\srun\b`), "docker compose run"],
  [
    new RegExp(AT_COMMAND + PREFIX + String.raw`gh\s+(?:pr\s+checks\b[^\n;&|]*--watch|run\s+watch)\b`),
    "CI の見張り",
  ],
];

// 見る前に整える：
// - heredoc（<<'EOF' 〜 EOF）の中身はコミットの文などの文章なので取り除く。ただし bash・sh・pwsh などのシェルに渡す
//   heredoc は中身が命令なので残す
// - 行の終わりの \ による行の続きは 1 行につなぐ
const SHELL_BEFORE_HEREDOC = /\b(?:ba|z)?sh(?:\.exe)?\b[^\n]*$|\b(?:pwsh|powershell)(?:\.exe)?\b[^\n]*$/i;
const normalize = (command) =>
  command
    .replace(/<<-?\s*['"]?(\w+)['"]?[^\n]*\n[\s\S]*?\n\s*\1(?=\n|$)/g, (match, _tag, offset) => {
      const before = command.slice(command.lastIndexOf("\n", offset - 1) + 1, offset);
      return SHELL_BEFORE_HEREDOC.test(before) ? match : "<<heredoc";
    })
    .replace(/\\\r?\n\s*/g, " ");

// npm run check の出力をパイプ（| 。|| は除く）で別の命令につなぐもの。同じ命令の中（; && || 改行の前）だけを見る。
// 2>&1・&> の & は区切りではないので、命令の続きとして読む
const REDIRECT_OR_ARG = String.raw`(?:[^\n;&|]|[0-9]?>&[0-9]?|&>)*`;
// 検査の命令（このプロジェクトでは tools/check・pytest・ctest・守りを外す確かめ・npm run check）。
// コンテナの中で流す形（docker compose run … dev sh tools/check.sh）も見る
const CHECK = String.raw`(?:docker\s+compose\b[^\n;&|]*\srun\b[^\n;&|]*\s["']?)?(?:npm\s+run\s+check|(?:(?:ba)?sh\s+)?(?:\./)?tools/check(?:\.sh|\.ps1)?|ctest|cmake\s+--build|(?:uv\s+run\s+)?python\s+\S*mutate\.py|(?:uv\s+run\s+(?:--\S+\s+)*)?(?:python\s+-m\s+)?pytest)\b`;
const CHECK_PIPES = [
  new RegExp(AT_COMMAND + PREFIX + CHECK + REDIRECT_OR_ARG + String.raw`\|(?!\|)`),
  // { npm run check; } 2>&1 | tail ・ ( npm run check ) | tail のように、まとめた命令の出力をつなぐもの
  new RegExp(
    String.raw`[({](?:[^(){}]*[;&\n])?\s*` +
      PREFIX +
      CHECK +
      String.raw`[^(){}]*[)}]` +
      REDIRECT_OR_ARG +
      String.raw`\|(?!\|)`,
  ),
];
// 命令としての set で pipefail を入れたもの（set -o pipefail・set -euo pipefail・set -o errexit -o pipefail。
// set +o pipefail は外すので数えない）。パイプより前にあるときだけ通す
const PIPEFAIL = new RegExp(AT_COMMAND + String.raw`set\s+((?:[^\n;&|])*?)\bpipefail\b`, "g");
// 限界：bash -c "npm run check | tail" のように引用の中で別のシェルに渡すものは見ない（引用の中は文章と区別できないため）

/** npm run check をパイプにつないでいれば止める理由（文字列）、なければ null。裏で動かすかどうかによらない */
export const findCheckPipe = (command) => {
  if (typeof command !== "string") return null;
  const code = normalize(command);
  const at = Math.min(...CHECK_PIPES.map((p) => code.search(p)).filter((i) => i >= 0));
  if (!Number.isFinite(at)) return null;
  for (const m of code.matchAll(PIPEFAIL)) {
    if (m.index < at && !/\+o\s*$/.test(m[1])) return null;
  }
  return "検査（tools/check・pytest・ctest・mutate.py・npm run check）をパイプ（|）につないでいる";
};

// sleep をくり返す待ち（Bash の for・while・until 〜 done、PowerShell の for・foreach・while・do・ForEach-Object の { }）。
// 短い sleep でも、くり返せば前で待つことになり、オーナーのメッセージに答えるのが遅れる。
// 文字列の中は文章と区別できないので見ない。限界：bash -c "…" の中・スクリプトのファイルの中のくり返し、
// sleep を使わずに同じ確かめを何度も呼ぶことは見つけられない
// 文字列とコメントを取り除く形。引用符の書き方が、Bash（\"・引用の外の \'）と PowerShell（`"・""・''・@' 〜 '@）で違う
const STRINGS = {
  Bash: /\\[\s\S]|"(?:\\[\s\S]|[^"\\])*"|'[^']*'|(?<![^\s;])#[^\n]*/g,
  PowerShell: /@'[\s\S]*?\n'@|@"[\s\S]*?\n"@|<#[\s\S]*?#>|"(?:`[\s\S]|""|[^"`])*"|'(?:''|[^'])*'|(?<![^\s;])#[^\n]*/g,
};
// 命令の前に付く time・env・command・環境変数（PREFIX）は飛ばす
const BASH_TOKENS = new RegExp(
  String.raw`(?<=^|[;&|(){\n]|\b(?:do|then|else|if|while|until)\s)\s*` +
    PREFIX +
    String.raw`(?:(for|while|until)\b|(done)\b|(?:\S*\/)?(sleep)\s|(case|esac)\b)`,
  "g",
);
const PS_TOKENS = /(?<=^|[;&|(){\n])\s*(sleep|start-sleep)\s|([{}])/gi;
// 前に代入（$r =）・札（:wait）があるものと、ForEach-Object の値つきの指定（-ThrottleLimit 1）も見る
const PS_LOOP =
  /(?:^|[;{}|\n(=]|:\w+\s)\s*(?:(?:for|foreach|while|do)|(?:foreach-object|%)(?:\s+-\w+(?:\s+[^\s;|{}-][^\s;|{}]*)?)*)\s*$/i;

/** { の前が PowerShell のくり返しか。（…）の条件は、かっこの対応を数えて飛ばす */
const opensLoop = (before) => {
  let end = before.trimEnd().length;
  if (before[end - 1] === ")") {
    let depth = 0;
    do {
      end -= 1;
      if (before[end] === ")") depth += 1;
      else if (before[end] === "(") depth -= 1;
    } while (depth > 0 && end > 0);
  }
  return PS_LOOP.test(before.slice(0, end));
};

const blankStrings = (code, tool) => code.replace(STRINGS[tool], (m) => (/^["'@\\]/.test(m) ? "''" : ""));

const hasBashSleepLoop = (command) => {
  const code = blankStrings(normalize(command), "Bash");
  let loops = 0; // for・while・until の深さ（done で戻る）
  let cases = 0; // case 〜 esac の深さ
  for (const m of code.matchAll(BASH_TOKENS)) {
    const rest = code.slice(m.index + m[0].length);
    if (m[1]) loops += 1;
    else if (m[4]) cases = Math.max(0, cases + (m[4] === "case" ? 1 : -1));
    else if (m[2]) {
      // case の中の「done)」「done|」は選び分けの言葉で、くり返しの終わりではない
      if (cases === 0 || !/^\s*(?:\)|\|(?!\|))/.test(rest)) loops = Math.max(0, loops - 1);
    } else if (loops > 0 && /\bdone\b/.test(rest)) return true;
  }
  return false;
};

const hasPowerShellSleepLoop = (command) => {
  // 行の続きは逆引用符。行の終わりの \ は場所の一部なので、つながない
  const code = blankStrings(command, "PowerShell").replace(/`\r?\n\s*/g, " ");
  const braces = []; // { } ごとに、くり返しの中か
  for (const m of code.matchAll(PS_TOKENS)) {
    if (m[2] === "{") braces.push(opensLoop(code.slice(0, m.index)));
    else if (m[2] === "}") braces.pop();
    else if (braces.includes(true)) return true;
  }
  return false;
};

const hasSleepLoop = (command, tool) =>
  tool === "PowerShell" ? hasPowerShellSleepLoop(command) : hasBashSleepLoop(command);

const SLEEP_LOOP = "sleep をくり返す待ち";

// 状態を変える git・gh。長い命令と一緒に裏へ回すと、あとから、別のブランチや変わった中身でコミットされる。
// 読むだけと分かるもののほかは、変えるものとみなす（止める側に倒す）
const READ_GIT = new Set(["status", "log", "diff", "show", "rev-parse", "ls-files", "merge-base", "describe"]);
const READ_GH = /^(?:pr (?:checks|view|list|diff|status)|run (?:view|watch|list|download))$/;
const SHELLS = new Set(["sh", "bash", "zsh", "pwsh", "powershell", "eval"]);

/** 状態を変える git・gh があるか。timeout・xargs・if などが前に付いても見つけるよう、命令の中のどの語でも見る */
const changesState = (command, tool) => {
  const { list, nested } = splitCommands(command, tool);
  return [...list, ...nested].some(({ words }) => {
    const names = words.map(nameOf);
    // sh -c "…" に渡す文は、中の命令も見る
    if (names.some((n) => SHELLS.has(n)) && words.some((w) => /\s/.test(w) && changesState(w, tool))) return true;
    return names.some((n, i) => {
      if (n === "git") {
        const sub = skipOptions(words.slice(i + 1), GIT_VALUES)[0];
        return sub !== undefined && !READ_GIT.has(sub);
      }
      return n === "gh" && words[i + 1] !== undefined && !READ_GH.test(words.slice(i + 1, i + 3).join(" "));
    });
  });
};

/** 裏へ回さずに止める理由と直し方（文字列）か、裏へ回してよければ null */
const findBlockReason = (command, reason, tool) => {
  const code = normalize(command);
  if (reason === SLEEP_LOOP) return `${reason} は長い処理です。run_in_background: true で裏で動かしてください`;
  if (COMPOSE_UP.test(code)) return `${UP_LABEL}は、止めるまで終わらず、終わりの通知も来ません。-d を付けてください`;
  if (changesState(command, tool))
    return (
      `${reason} は長い処理で、同じコマンドに、状態を変える git・gh があります。裏へ回すと、あとから、変わった中身や別のブランチで動きます。` +
      "長い処理だけを先に流し、終わったら結果のファイルを読んで合格を確かめてから、git・gh を別に呼んでください"
    );
  return null;
};

/** 前で流すと長い処理の名前（文字列）か、なければ null。sleep のくり返しは止めるので、長い命令より先に見る */
export const findLongForeground = (command, background, tool = "Bash") => {
  if (background === true || typeof command !== "string") return null;
  if (hasSleepLoop(command, tool)) return SLEEP_LOOP;
  const code = normalize(command);
  for (const [pattern, label] of LONG_COMMANDS) {
    if (pattern.test(code)) return label;
  }
  return null;
};

const readStdin = async () => {
  const chunks = [];
  for await (const chunk of process.stdin) chunks.push(chunk);
  return Buffer.concat(chunks).toString("utf8");
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  if (!["Bash", "PowerShell"].includes(input.tool_name)) return;
  const pipe = findCheckPipe(input.tool_input?.command);
  if (pipe !== null) {
    process.stderr.write(
      `止めました：${pipe}。終了コードがパイプの最後の命令（tail など）のものになり、検査が落ちても 0（緑）に見えます。` +
        '出力はファイル（tmp/ の下）に書き、終了コードを見てから、ファイルを読んでください。Bash：uv run pytest > tmp/check.txt 2>&1; echo "exit=$?"。' +
        'PowerShell：uv run pytest *> tmp/check.txt; "exit=$LASTEXITCODE"。検査は長い処理なので、run_in_background: true で裏で動かします。\n',
    );
    process.exit(BLOCK);
  }
  const reason = findLongForeground(input.tool_input?.command, input.tool_input?.run_in_background, input.tool_name);
  if (reason === null) return;
  const next =
    "待つ間に、オーナーへ「何を・いつまでに」と「待つ間に進める課題」を1行で伝え、その課題を進めます（CLAUDE.md「応答を遅くしない」）。" +
    "裏の処理の終わりは通知で分かるので、待つためのくり返しは要りません。";
  const block = findBlockReason(input.tool_input.command, reason, input.tool_name);
  if (block !== null) {
    process.stderr.write(`止めました：${block}。${next}\n`);
    process.exit(BLOCK);
  }
  // permissionDecision は書かない（"allow" にすると、許可の確認を飛ばしてしまう）。
  // updatedInput は中身を丸ごと置きかえるので、ほかの欄もそのまま入れる
  process.stdout.write(
    JSON.stringify({
      hookSpecificOutput: {
        hookEventName: "PreToolUse",
        updatedInput: { ...input.tool_input, run_in_background: true },
        additionalContext: `${reason} は長い処理なので、裏で動かしました。まだ終わっていないので、結果は終わりの通知のあとに読みます。${next}`,
      },
    }),
  );
};

// テストから import したときは動かさない（guard-inline-backslash.mjs と同じ書き方）
if (process.argv[1] && process.argv[1].replace(/\\/g, "/").endsWith("guard-long-foreground.mjs")) {
  main().catch((error) => {
    // 入力を読めないときは通す（この Hook は進め方の決まりで、秘密を守るものではないため）
    console.error(`guard-long-foreground を実行できませんでした（通します）：${error.message}`);
  });
}
