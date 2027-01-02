// PreToolUse の Hook：長い処理（全体の検査・pytest・ビルド・CI の見張り）を、裏で動かす指定（run_in_background）なしに
// 呼ぼうとしたら、止めずに、裏で動かす指定を足す（updatedInput。https://code.claude.com/docs/en/hooks ）。
// 書き直しが要るものは止める：検査をパイプにつなぐ、sleep をくり返す待ち、終わらない docker compose up、
// 状態を変える git・gh（コミットなど）と同じコマンドにあるもの。
// 裏で動かす指定を初めから付けたものは、わざと選んだとみなして見ない。例外は、パイプの確かめと、上限のない待ち
// （終わらないと、終わりの通知も来ず、止まったことに気づけない）。
// 理由：表で流すと、終わるまで（数分〜20 分）オーナーのメッセージに答えられない。
//       状況が見えず、待たせることになる。
//       CLAUDE.md の「応答を遅くしない」に書くだけでは止まらなかったので、仕組みで止める。
// /code-review（スキル）も、会話の本体で呼ぶと終わるまで返事ができないので止め、裏の担当に任せる書き方を示す。裏の担当の中
// では、入力に agent_id が入るので通す。オーナーが打った /code-review は、この Hook を通らない（公式の文書の UserPromptExpansion）。
// 残るリスク：裏で動かす指定なしに呼んだ担当の中かは、見分けられない。
// 止めたら、標準エラーの文が Claude に渡る（終了コード 2）。

import { HOW_TO_REVIEW, isReview } from "./background-reviews.mjs";
import { readStdin } from "./hook-io.mjs";
import { commandAt, gitCall } from "./git-call.mjs";
import { INNER, isShell, languageOf, PREFIX, readCommands, skipOptions, TIMEOUT_VALUES } from "./shell-commands.mjs";
import { nameOf } from "./work-place.mjs";

const BLOCK = 2;

// コマンドの先頭（行頭・; && || | ( { のあと）にある呼び出しだけを見る。コミットの文などの説明の中の言葉では止めない
const AT_COMMAND = String.raw`(?:^|[;&|({]\s*|\n\s*)`;

// up は -d（裏で起動）がなければ、止めるまで終わらない
const UP_LABEL = "docker compose up（-d なし）";
const COMPOSE_UP = new RegExp(
  AT_COMMAND + PREFIX + String.raw`docker\s+compose\b(?![^\n;&|]*\s(?:-d|--detach)\b)[^\n;&|]*\sup\b`,
);

// このプロジェクトの長い処理：全体の検査（tools/check.sh）、pytest、docker compose のビルド・前面での起動、
// C のビルドとテスト（cmake --build・make・ninja・ctest）、コンテナの中の検査（docker compose run）。
// npm run と playwright は、流用したときのために残す
const LONG_COMMANDS = [
  [new RegExp(AT_COMMAND + PREFIX + String.raw`npm\s+run\s+(?:check|e2e)\b`), "npm run check / e2e"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`npx\s+playwright\s+test\b`), "playwright test"],
  [new RegExp(AT_COMMAND + PREFIX + String.raw`(?:(?:ba)?sh\s+)?(?:\./)?tools/check(?:\.sh|\.ps1)?\b`), "tools/check"],
  // コミットの前の速い検査。--list は、選ぶだけですぐ終わる
  [
    new RegExp(AT_COMMAND + PREFIX + String.raw`(?:uv\s+run\s+(?:--\S+\s+)*)?python\s+(?:\./)?tools/quick\.py\b(?!\s+--list)`),
    "tools/quick.py",
  ],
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

// 検査の出力をパイプ（| 。|| は除く）で別の命令につなぐもの。同じ命令の中（; && || 改行の前）だけを見る。
// 2>&1・&> の & は区切りではないので、命令の続きとして読む
const REDIRECT_OR_ARG = String.raw`(?:[^\n;&|]|[0-9]?>&[0-9]?|&>)*`;
// 検査の命令（このプロジェクトでは tools/check.sh・pytest・ctest・守りを外す確かめ）。npm の検査は、流用したときのために残す。
// コンテナの中で流す形（docker compose run … dev sh tools/check.sh）も見る
const CHECK = String.raw`(?:docker\s+compose\b[^\n;&|]*\srun\b[^\n;&|]*\s["']?)?(?:npm\s+run\s+check|(?:(?:ba)?sh\s+)?(?:\./)?tools/check(?:\.sh|\.ps1)?|ctest|cmake\s+--build|(?:uv\s+run\s+)?python\s+\S*(?:mutate|quick)\.py|(?:uv\s+run\s+(?:--\S+\s+)*)?(?:python\s+-m\s+)?pytest)\b`;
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

/** 検査をパイプにつないでいれば止める理由（文字列）、なければ null。裏で動かすかどうかによらない */
export const findCheckPipe = (command, tool = "Bash") => {
  if (typeof command !== "string") return null;
  const code = hideSearchText(normalize(command), tool);
  const at = Math.min(...CHECK_PIPES.map((p) => code.search(p)).filter((i) => i >= 0));
  if (!Number.isFinite(at)) return null;
  for (const m of code.matchAll(PIPEFAIL)) {
    if (m.index < at && !/\+o\s*$/.test(m[1])) return null;
  }
  return "検査（tools/check・tools/quick.py・pytest・ctest・mutate.py・npm run check）をパイプ（|）につないでいる";
};

// sleep をくり返す待ち（Bash の for・while・until 〜 done、PowerShell の for・foreach・while・do・ForEach-Object の { }）。
// 短い sleep でも、くり返せば前で待つことになり、オーナーのメッセージに答えるのが遅れる。
// 文字列の中は文章と区別できないので見ない。限界：bash -c "…" の中の上限のあるくり返し（上限のないものは findEndlessWait が見る）・スクリプトのファイルの中のくり返し、
// sleep を使わずに同じ確かめを何度も呼ぶことは見つけられない
// 文字列とコメントを取り除く形。引用符の書き方が、Bash（\"・引用の外の \'）と PowerShell（`"・""・''・@' 〜 '@）で違う
const STRINGS = {
  Bash: /\\[\s\S]|"(?:\\[\s\S]|[^"\\])*"|'[^']*'|(?<![^\s;])#[^\n]*/g,
  PowerShell: /@'[\s\S]*?\n'@|@"[\s\S]*?\n"@|<#[\s\S]*?#>|"(?:`[\s\S]|""|[^"`])*"|'(?:''|[^'])*'|(?<![^\s;])#[^\n]*/g,
};

// 引用の直前までの文が、grep・rg の引数の途中か
const IN_SEARCH = new RegExp(String.raw`^\s*${PREFIX}(?:git\s+grep|[ef]?grep|rg)\s`);
// 引用の終わりを決められないもの：二重引用の中の $( )・${ }・` `（中にも引用を書ける）と、$'…'・`"（前の1文字で読み方が変わる）
const hasInnerCommand = (token) => token[0] === '"' && /\$[({]|`/.test(token);
// 引用の外にあると、そこから後ろの引用符の読み方を決められないもの。
// Bash：normalize が本文を残した heredoc（本文の don't の ' を、引用の始まりと数える）。1行で渡す <<< は除く。
// PowerShell：曲がった引用符（引用として働くが、STRINGS は数えない）
const UNREADABLE = { Bash: /(?<!<)<<(?!<|heredoc)/, PowerShell: /[\u2018-\u201e]/ };
/**
 * grep・rg の引数の引用の中を、TEXT に置きかえた文。中の | や検査の名前は、命令ではない。
 * 引用の開き閉じは、文の先頭から追う（途中から読むと、閉じる引用符を始まりと取り違え、後ろの命令まで消す）。
 * 終わりを決められない引用があれば、そこから後ろは何も外さない（止める側に倒す）
 */
const hideSearchText = (code, tool) => {
  let out = "";
  let outside = ""; // 引用の中を除いた文
  let from = 0;
  for (const m of code.matchAll(STRINGS[tool])) {
    const between = code.slice(from, m.index);
    if (UNREADABLE[tool].test(between)) break;
    const isQuote = /^["']/.test(m[0]);
    if (isQuote && (/[$`]$/.test(between) || hasInnerCommand(m[0]))) break;
    outside += between;
    const isSearch = isQuote && IN_SEARCH.test(outside.match(/[^\n;&|(){}`]*$/)[0]);
    out += between + (isSearch ? "TEXT" : m[0]);
    outside += "''";
    from = m.index + m[0].length;
  }
  return out + code.slice(from);
};

// 命令の前に付くもの（PREFIX）は飛ばす
const BASH_TOKENS = new RegExp(
  String.raw`(?<=^|[;&|(){\n]|\b(?:do|then|else|if|while|until)\s)\s*` +
    PREFIX +
    String.raw`(?:(for|while|until)\b|(done)\b|(?:\S*\/)?(sleep)\s|(case|esac)\b)`,
  "g",
);
const PS_TOKENS = /(?<=^|[;&|(){\n])\s*(sleep|start-sleep)\s|([{}])/gi;
// 前に代入（$r =）・札（:wait）があるものと、ForEach-Object の値つきの指定（-ThrottleLimit 1）も見る
const PS_LOOP =
  /(?:^|[;{}|\n(=]|:\w+\s)\s*(?:(for|foreach|while|do)|(?:foreach-object|%)(?:\s+-\w+(?:\s+[^\s;|{}-][^\s;|{}]*)?)*)\s*$/i;

// くり返しの種類。終わりが決まっているのは、並びを順に使うものと、条件のある for だけ。
// while・until・do は、中で数えていても見分けない（見分けを誤ると止まり続ける。for に書き直せる）
const ENDLESS = "endless";
const LIMITED = "limited";
/** for の（…）の中の、2つ目の条件が、ないか、いつも真か（PowerShell は、; の代わりに改行でも区切れる） */
const lacksCondition = (inside) => {
  const parts = inside.split(";");
  if (parts.length === 1) return !inside.trim().includes("\n");
  return /^(?:1|\$?true)?$/i.test(parts[1].trim());
};
/** ( で始まる文の、対になる ) までの中身。( で始まらなければ null */
const insideParens = (text) => {
  if (text[0] !== "(") return null;
  let depth = 0;
  for (let i = 0; i < text.length; i += 1) {
    if (text[i] === "(") depth += 1;
    else if (text[i] === ")") depth -= 1;
    if (depth === 0) return text.slice(1, i);
  }
  return text.slice(1);
};
/** Bash の for の後ろの文から見て、終わりが決まっていないか（for i in … は決まっている） */
const isEndlessFor = (rest) => {
  const inside = insideParens(insideParens(rest.trimStart()) ?? "");
  return inside !== null && lacksCondition(inside);
};

/** { の前が PowerShell のくり返しなら種類、違えば null。（…）の条件は、かっこの対応を数えて飛ばす */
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
  const loop = before.slice(0, end).match(PS_LOOP);
  if (loop === null) return null;
  const name = loop[1]?.toLowerCase() ?? "foreach-object";
  if (name === "for") return lacksCondition(insideParens(before.slice(end)) ?? "") ? ENDLESS : LIMITED;
  return name.startsWith("foreach") ? LIMITED : ENDLESS;
};

const blankStrings = (code, tool) => code.replace(STRINGS[tool], (m) => (/^["'@\\]/.test(m) ? "''" : ""));

/** sleep を囲むくり返しの種類の一覧（1つの sleep に1つ。どれかの囲みに終わりがなければ endless） */
const bashSleepLoops = (command) => {
  const code = blankStrings(normalize(command), "Bash");
  const loops = []; // 囲んでいる for・while・until の種類（done で戻る）
  const found = [];
  let cases = 0; // case 〜 esac の深さ
  for (const m of code.matchAll(BASH_TOKENS)) {
    const rest = code.slice(m.index + m[0].length);
    if (m[1]) loops.push(m[1] === "for" && !isEndlessFor(rest) ? LIMITED : ENDLESS);
    else if (m[4]) cases = Math.max(0, cases + (m[4] === "case" ? 1 : -1));
    else if (m[2]) {
      // case の中の「done)」「done|」は選び分けの言葉で、くり返しの終わりではない
      if (cases === 0 || !/^\s*(?:\)|\|(?!\|))/.test(rest)) loops.pop();
    } else if (loops.length > 0 && /\bdone\b/.test(rest)) found.push(loops.includes(ENDLESS) ? ENDLESS : LIMITED);
  }
  return found;
};

const powerShellSleepLoops = (command) => {
  // 行の続きは逆引用符。行の終わりの \ は場所の一部なので、つながない
  const code = blankStrings(command, "PowerShell").replace(/`\r?\n\s*/g, " ");
  const braces = []; // { } ごとの、くり返しの種類（くり返しでなければ null）
  const found = [];
  for (const m of code.matchAll(PS_TOKENS)) {
    if (m[2] === "{") braces.push(opensLoop(code.slice(0, m.index)));
    else if (m[2] === "}") braces.pop();
    else if (braces.includes(ENDLESS)) found.push(ENDLESS);
    else if (braces.includes(LIMITED)) found.push(LIMITED);
  }
  return found;
};

const sleepLoops = (command, tool) =>
  tool === "PowerShell" ? powerShellSleepLoops(command) : bashSleepLoops(command);

const SLEEP_LOOP = "sleep をくり返す待ち";

// 状態を変える git・gh。長い命令と一緒に裏へ回すと、あとから、別のブランチや変わった中身でコミットされる。
// 読むだけと分かるもののほかは、変えるものとみなす（止める側に倒す）
const READ_GIT = new Set(["status", "log", "diff", "show", "rev-parse", "ls-files", "merge-base", "describe"]);
const READ_GH = /^(?:pr (?:checks|view|list|diff|status)|run (?:view|watch|list|download))$/;

/** 状態を変える git・gh があるか。timeout・xargs・if などが前に付いても、sh -c "…" の中でも見つける */
const changesState = (command, tool) =>
  readCommands(command, tool).some((found) => {
    const git = gitCall(found);
    if (git !== null && git.sub !== undefined && !READ_GIT.has(git.sub)) return true;
    const gh = commandAt(found.words, "gh");
    return gh >= 0 && found.words[gh + 1] !== undefined && !READ_GH.test(found.words.slice(gh + 1, gh + 3).join(" "));
  });

/** 語の並びの中に、上限のある timeout があるか（0 は上限なしの意味） */
const hasTimeout = (words) => {
  const at = words.map(nameOf).indexOf("timeout");
  if (at < 0) return false;
  const limit = skipOptions(words.slice(at + 1), TIMEOUT_VALUES)[0] ?? "";
  return /^\d*\.?\d+[smhd]?$/.test(limit) && Number.parseFloat(limit) > 0;
};

/** 上限のない docker compose up があるか */
const hasEndlessUp = (command, tool) =>
  readCommands(command, tool).some(({ words }) => COMPOSE_UP.test(words.join(" ")) && !hasTimeout(words.slice(0, words.map(nameOf).indexOf("docker"))));

/**
 * 長い処理を & で始めて、待たずに終わるコマンドなら、その処理の名前。違えば null。
 * シェルだけが先に終わるので、終わりの通知が処理の途中で来る。2>&1・&> の & は、区切りではない
 */
export const findUnwaited = (command, tool) => {
  if (typeof command !== "string") return null;
  const code = blankStrings(normalize(command), tool === "PowerShell" ? tool : "Bash");
  for (const [pattern, label] of LONG_COMMANDS) {
    for (const m of code.matchAll(new RegExp(pattern, "g"))) {
      const after = code.slice(m.index + m[0].length).match(/^(?:[^\n;&]|&&|>&|&>)*(?<![&>])&(?![&>])([\s\S]*)$/);
      if (after && !/(?:^|[\n;&|({])\s*wait\b/.test(after[1])) return label;
    }
  }
  return null;
};

/** 上限のないシェルを動かす命令なら、その語の位置。違えば -1（前に置いた A=/bin/bash は、シェルでない） */
const unlimitedShellAt = (words) => {
  const at = words.findIndex((w) => !/^\w+=/.test(w) && isShell(nameOf(w)));
  return at >= 0 && hasTimeout(words.slice(0, at)) ? -1 : at;
};

/** ほかのシェルに渡す文の中を除いた命令。中は、上限（timeout）があるかを見てから、別に読む */
const outerCommands = (command, tool) => readCommands(command, tool).filter((c) => c.kind !== INNER);

/** Bash の heredoc を取り除いた文と、上限のないシェルに渡している中身。cat <<EOF | bash の形も見る */
const takeHeredocs = (command) => {
  const scripts = [];
  const code = command.replace(
    /(?<!<)<<(?!<)-?[ \t]*(['"]?)\\?([\w.-]+)\1([^\n]*)\n((?:[^\n]*\n)*?)[ \t]*\2[ \t]*(?=\n|$)/g,
    (_match, _quote, _tag, rest, body, offset) => {
      const before = outerCommands(command.slice(0, offset), "Bash");
      // $( ) の途中なら、いちばん内側の命令が受け取る（内側から順に読み終わる）
      const receiver = [before.find((c) => c.open) ?? before.at(-1)].filter((c) => c !== undefined);
      const after = outerCommands(`x ${rest}`, "Bash").slice(1);
      const end = after.findIndex(({ ops }) => ops.join() !== "|");
      const piped = end < 0 ? after : after.slice(0, end);
      for (const { words } of [...receiver, ...piped]) {
        const at = unlimitedShellAt(words);
        if (at >= 0) scripts.push([body, languageOf(nameOf(words[at]))]);
      }
      return rest;
    },
  );
  return { code, scripts };
};

/** 終わりが決まっていない待ちか。sh -c "…" や heredoc のように、別のシェルに渡す文の中も見る */
export const findEndlessWait = (command, tool) => {
  if (typeof command !== "string") return false;
  const { code, scripts } = tool === "PowerShell" ? { code: command, scripts: [] } : takeHeredocs(command);
  if (sleepLoops(code, tool).includes(ENDLESS)) return true;
  if (scripts.some(([body, language]) => findEndlessWait(body, language))) return true;
  return outerCommands(code, tool).some(({ words, given }) => {
    const at = unlimitedShellAt(words);
    // given は、<<< で渡す文
    return at >= 0 && [...words.slice(at + 1), ...given].some((w) => /\s/.test(w) && findEndlessWait(w, languageOf(nameOf(words[at]))));
  });
};

const WAIT_ADVICE =
  "上限を付けて、run_in_background: true で裏で動かしてください。Bash：timeout 600 sh -c 'until test -f 印; do sleep 5; done' か、" +
  "for i in $(seq 60); do test -f 印 && break; sleep 5; done。" +
  "PowerShell：for ($i = 0; $i -lt 60; $i++) { if (Test-Path 印) { break }; Start-Sleep 5 }。" +
  "待つものは、ログの日本語の文でなく、終了コードか、終わりに作るファイルにします（文字コードが違うと、いつまでも見つからない）。上限は、変数でなく数字で書きます";

const ENDLESS_WAIT =
  "終わりが決まっていない待ちのくり返しがあります。条件が満たされないと、裏でも終わらず、通知も来ません。" + WAIT_ADVICE;

/** 裏へ回さずに止める理由と直し方（文字列）か、裏へ回してよければ null */
const findBlockReason = (command, reason, tool) => {
  if (reason === SLEEP_LOOP) return `${reason} は長い処理です。${WAIT_ADVICE}`;
  if (findEndlessWait(command, tool)) return ENDLESS_WAIT;
  if (hasEndlessUp(command, tool)) return `${UP_LABEL}は、止めるまで終わらず、終わりの通知も来ません。-d を付けてください`;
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
  if (sleepLoops(command, tool).length > 0) return SLEEP_LOOP;
  const code = hideSearchText(normalize(command), tool);
  for (const [pattern, label] of LONG_COMMANDS) {
    if (pattern.test(code)) return label;
  }
  return null;
};

const NEXT =
  "待つ間に、オーナーへ「何を・いつまでに」と「待つ間に進める作業項目」を1行で伝え、その作業項目を進めます（CLAUDE.md「応答を遅くしない」）。" +
  "裏の処理の終わりは通知で分かるので、待つためのくり返しは要りません。";

/**
 * 裏で動かす指定があっても止める理由。なければ null。
 * パイプ・上限のない待ち・& で始めて待たないものは、結果を読み違えるか、終わりの通知が役に立たない
 */
const findAlwaysBlocked = ({ command, run_in_background: background }, tool) => {
  const pipe = findCheckPipe(command, tool);
  if (pipe !== null)
    return (
      `${pipe}。終了コードがパイプの最後の命令（tail など）のものになり、検査が落ちても 0（緑）に見えます。` +
      '出力はファイル（tmp/ の下）に書き、終了コードを見てから、ファイルを読んでください。Bash：uv run pytest > tmp/check.txt 2>&1; echo "exit=$?"。' +
      'PowerShell：uv run pytest *> tmp/check.txt; "exit=$LASTEXITCODE"。検査は長い処理なので、run_in_background: true で裏で動かします。'
    );
  if (background === true && findEndlessWait(command, tool)) return `${ENDLESS_WAIT}。`;
  const unwaited = findUnwaited(command, tool);
  if (unwaited === null) return null;
  return (
    `${unwaited} を & で始めて待たないので、終わる前に終わりの通知が来ます。& と nohup を外して run_in_background: true で動かすか、` +
    `いくつかを同時に流すなら、最後に wait を付けてください。${NEXT}`
  );
};

const stop = (reason) => {
  process.stderr.write(`止めました：${reason}\n`);
  process.exit(BLOCK);
};

const main = async () => {
  const input = JSON.parse((await readStdin()) || "{}");
  const { tool_name: tool, tool_input: given = {} } = input;
  if (tool === "Skill" && isReview(given) && !input.agent_id)
    stop(`会話の本体で /code-review を呼ぶと、終わるまでオーナーに返事ができません。${HOW_TO_REVIEW}${NEXT}`);
  if (!["Bash", "PowerShell"].includes(tool)) return;
  const always = findAlwaysBlocked(given, tool);
  if (always !== null) stop(always);
  const reason = findLongForeground(given.command, given.run_in_background, tool);
  if (reason === null) return;
  const block = findBlockReason(given.command, reason, tool);
  if (block !== null) stop(`${block}。${NEXT}`);
  // permissionDecision は書かない（"allow" にすると、許可の確認を飛ばしてしまう）。
  // updatedInput は中身を丸ごと置きかえるので、ほかの欄もそのまま入れる
  process.stdout.write(
    JSON.stringify({
      hookSpecificOutput: {
        hookEventName: "PreToolUse",
        updatedInput: { ...given, run_in_background: true },
        additionalContext: `${reason} は長い処理なので、裏で動かしました。まだ終わっていないので、結果は終わりの通知のあとに読みます。${NEXT}`,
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
