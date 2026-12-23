// protect-secrets の部品：Bash のコマンドの文から、「ファイルに触れない」と構文から言える部分だけを空白に変える。
// 外すのは次の2つだけ。
//   1) python に直接渡すコードの、文字列とコメントの外（`bench.key`・`import secrets`）
//   2) grep に渡す、引用符でくくった探す文字（`grep '\.key' docs`）。結果をほかのコマンドに渡すときは外さない
// 読み取れない書き方・コマンドの意味を変えうる書き方（かっこ・$( )・関数・別名・変数の代入など）に当たったら、
// そこから先は何も外さない（止める側に倒す）。PowerShell は引用符とコメントの決まりが違うので、対象にしない。

const blank = (text) => text.replace(/[^\n]/g, " ");

/** Python のコードの、文字列とコメントの外を空白に変える */
export const keepPythonStrings = (code) => {
  let out = "";
  let i = 0;
  while (i < code.length) {
    if (code[i] === "#") {
      const end = code.indexOf("\n", i);
      const stop = end === -1 ? code.length : end;
      out += code.slice(i, stop);
      i = stop;
      continue;
    }
    if (code[i] !== '"' && code[i] !== "'") {
      out += blank(code[i++]);
      continue;
    }
    const quote = code.startsWith(code[i].repeat(3), i) ? code[i].repeat(3) : code[i];
    let j = i + quote.length;
    while (j < code.length && !code.startsWith(quote, j)) {
      if (quote.length === 1 && code[j] === "\n") return out + code.slice(i);
      j += code[j] === "\\" ? 2 : 1;
    }
    // f"{open("a")}" のように、式の中に引用符があると、文字列の終わりを読み違える。式が単純なときだけ先へ進む
    const isFormat = /[ft]/i.test(/[A-Za-z]*$/.exec(code.slice(0, i))[0]);
    const body = code.slice(i + quote.length, j).replace(/\{\{|\}\}/g, "");
    if (isFormat && !/^(?:[^{}]|\{[^{}'"]*\})*$/.test(body)) return out + code.slice(i);
    out += code.slice(i, j + quote.length);
    i = j + quote.length;
  }
  return out;
};

// あとのコマンドの意味を変えうる語（python や grep を、別のものに置き換えられる）
const CHANGES_COMMANDS =
  /^(?:alias|function|eval|source|hash|shopt|enable|export|declare|typeset|local|readonly|set|trap|exec)$/;
// まとまりの始まり（中の結果を、まとまりの外でほかのコマンドに渡せる）と、ファイルを読み込む「.」
const OPENS_GROUP = /^(?:[.{}!]|\[\[|if|then|elif|else|fi|for|while|until|select|do|done|case|esac|coproc)$/;
const isAssignment = (raw) => /^\w+\+?=/.test(raw) && !/^PYTHON(?:IOENCODING|UTF8)=/.test(raw);
const changesCommands = ({ words }) => {
  const names = words.map((w) => w.raw.replace(/['"\\]/g, ""));
  return OPENS_GROUP.test(names[0] ?? "") || names.some((n) => CHANGES_COMMANDS.test(n) || isAssignment(n));
};

// ここから先は読めない、という書き方
const isUnreadable = (text, at) =>
  text[at] === "`" ||
  /^\$[([']/.test(text.slice(at, at + 2)) ||
  (text.startsWith("${", at) && !/^\$\{\w+\}/.test(text.slice(at)));

// コマンドを、区切り（; | & 改行）ごとの語に分ける。語は元の文での位置を持つ。end は、すぐあとの区切り
const readShell = (text) => {
  const segments = [];
  const heredocs = [];
  const done = { segments, heredocs };
  let segment = { words: [], redirects: [], end: "" };
  let pending = [];
  let redirect = null;
  let i = 0;
  // 区切りまで読めたものだけを残す。続けてよければ true
  const endSegment = (end) => {
    if (changesCommands(segment)) return false;
    segments.push({ ...segment, end });
    segment = { words: [], redirects: [], end: "" };
    redirect = null;
    return true;
  };

  while (i < text.length) {
    const c = text[i];
    if (c === "\n") {
      if (!endSegment(c)) return done;
      i++;
      for (const doc of pending) {
        const start = i;
        let end = -1;
        while (i < text.length && end === -1) {
          const next = text.indexOf("\n", i);
          const stop = next === -1 ? text.length : next;
          const line = text.slice(i, stop);
          if ((doc.tabs ? line.replace(/^\t+/, "") : line) === doc.name) end = i;
          i = next === -1 ? text.length : next + 1;
        }
        if (end === -1) return done;
        heredocs.push({ words: doc.words, literal: doc.literal, start, end });
      }
      pending = [];
      continue;
    }
    if (c === " " || c === "\t") {
      i++;
      continue;
    }
    if (c === "#") {
      const end = text.indexOf("\n", i);
      i = end === -1 ? text.length : end;
      continue;
    }
    if (c === "(" || c === ")") return done;
    if (text.startsWith("<<", i) && text[i + 2] !== "<") {
      const found = /^<<(-?)[ \t]*(?:'([^'\n]+)'|"([^"\n\\$`]+)"|(\w+))(?=[ \t\n;|&<>]|$)/.exec(text.slice(i));
      if (found === null) return done;
      // 名前を引用符でくくったときだけ、シェルが中身を展開しない
      pending.push({
        words: segment.words,
        tabs: found[1] === "-",
        name: found[2] ?? found[3] ?? found[4],
        literal: !found[4],
      });
      i += found[0].length;
      continue;
    }
    if (c === "<" || c === ">") {
      redirect = /^(?:<<<|>>|>&|<&|>\||<>|<|>)/.exec(text.slice(i))[0];
      i += redirect.length;
      continue;
    }
    if (/[;|&]/.test(c)) {
      const end = text.startsWith("||", i) || text.startsWith("&&", i) ? text.slice(i, i + 2) : c;
      if (!endSegment(end)) return done;
      i += end.length;
      continue;
    }
    // 1つの語
    const start = i;
    let quote = null;
    while (i < text.length && (quote !== null || !/[ \t\n;|&()<>]/.test(text[i]))) {
      const d = text[i];
      if (quote !== "'" && isUnreadable(text, i)) return done;
      if (quote === null && (d === "'" || d === '"')) quote = d;
      else if (d === quote) quote = null;
      else if (d === "\\" && quote !== "'") i++;
      i++;
    }
    const word = { raw: text.slice(start, i), start, end: i };
    if (quote !== null) return done;
    if (redirect !== null) segment.redirects.push({ op: redirect, raw: word.raw });
    else segment.words.push(word);
    redirect = null;
  }
  endSegment("");
  return done;
};

const joinRaw = (words) => words.map((w) => w.raw).join(" ");

const PYTHON =
  "^(?:PYTHON(?:IOENCODING|UTF8)=[\\w-]+ )?(?:uv run |docker compose run (?:-T |--rm )*dev )*" +
  "python[\\d.]*(?:\\.exe)?(?: -[IuBs]+| -X utf8)*";
const PYTHON_STDIN = new RegExp(`${PYTHON}(?: -(?: .*)?)?$`);
const PYTHON_CODE = new RegExp(`${PYTHON} -c$`);

// 1組の引用符だけでできた語か（" の中は、シェルが読み替える文字がないものだけ）
const ONE_QUOTED = /^(?:'[^']*'|"[^"\\$`]*")$/;
// 引用符でくくった探す文字。シェルが場所として読まないよう「\.」を含むものだけ
const QUOTED_PATTERN = /^(['"])[^'"]*\\\.[^'"]*\1$/;

const GREP_FLAGS =
  /^(?: -[rRnilLcowvhHEFPqsazxIuU]+| -[ABCm] ?\d+| --(?:hidden|line-number|count|ignore-case|recursive|files-with-matches)| --(?:include|exclude|exclude-dir|color)=['\w*.-]+)*$/;
const isFlagsOnly = (words) => GREP_FLAGS.test(words.map((w) => ` ${w.raw}`).join(""));

// words の k 番目が、grep の探す文字の位置にあるか
const isSearchPattern = (words, k) => {
  const first = words[0].raw === "git" && words[1]?.raw === "grep" ? 2 : 1;
  if (first === 1 && !["grep", "egrep", "rg"].includes(words[0].raw)) return false;
  if (k < first) return false;
  const before = words.slice(first, k);
  if (before.at(-1)?.raw === "-e") return isFlagsOnly(before.slice(0, -1));
  // '--file=…' は、引用符でくくっても引数として読まれる
  return words[k].raw[1] !== "-" && isFlagsOnly(before);
};

// segments の k 番目の結果が、画面か、数える・絞るだけのコマンドにしか行かないか
const goesNowhere = (segments, k) => {
  const { redirects, end } = segments[k];
  const isSafe = ({ op, raw }) => (op === ">" && raw === "/dev/null") || (op === ">&" && raw === "1");
  if (!redirects.every(isSafe)) return false;
  if (end !== "|") return true;
  const next = segments[k + 1];
  return (
    next !== undefined && /^(?:head|tail|wc)(?: -[nclw]?\d*| \d+)*$/.test(joinRaw(next.words)) && goesNowhere(segments, k + 1)
  );
};

/** コマンドの文から、ファイルに触れない部分を空白に変えて返す（長さは変わらない） */
export const withoutInertText = (command) => {
  const { segments, heredocs } = readShell(command);
  const changes = [];
  const addPython = (start, end) => changes.push([start, end, keepPythonStrings(command.slice(start, end))]);

  for (const [n, { words }] of segments.entries()) {
    for (let k = 1; k < words.length; k++) {
      const { raw, start, end } = words[k];
      if (PYTHON_CODE.test(joinRaw(words.slice(0, k))) && ONE_QUOTED.test(raw)) addPython(start + 1, end - 1);
      else if (QUOTED_PATTERN.test(raw) && isSearchPattern(words, k) && goesNowhere(segments, n))
        changes.push([start, end, blank(raw)]);
    }
  }
  for (const { words, literal, start, end } of heredocs)
    if (literal && PYTHON_STDIN.test(joinRaw(words))) addPython(start, end);

  let out = command;
  for (const [start, end, text] of changes) out = out.slice(0, start) + text + out.slice(end);
  return out;
};
