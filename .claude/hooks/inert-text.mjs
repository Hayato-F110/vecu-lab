// protect-secrets の部品：コマンドの文から、「ファイルに触れない」と構文から言える部分だけを空白に変える。
// 外すのは次の2つだけ。どちらも、書いてある文字がファイルの名前として使われることがない。
//   1) Python に渡すコードの、文字列とコメントの外（`bench.key`・`import secrets`）
//   2) grep などに渡す、引用符でくくった探す文字（`grep '\.key' docs`）
// 読み取れない書き方（$( )・バッククォートなど）に当たったら、そこから先は何も外さない（止める側に倒す）。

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
    // f"{open("a")}" のように、f 文字列の中に同じ引用符があると、文字列の終わりを読み違える
    const prefix = /[A-Za-z]*$/.exec(code.slice(0, i))[0];
    const body = code.slice(i + quote.length, j);
    if (/[ft]/i.test(prefix) && body.split("{").length !== body.split("}").length) return out + code.slice(i);
    out += code.slice(i, j + quote.length);
    i = j + quote.length;
  }
  return out;
};

const newSegment = () => ({ words: [], redirects: [] });

// コマンドを、区切り（; | & 改行 かっこ）ごとの語に分ける。語は元の文での位置を持つ
const readShell = (text, isPowerShell) => {
  const segments = [];
  const heredocs = [];
  let segment = newSegment();
  let pending = [];
  let redirect = null;
  let i = 0;
  const endSegment = () => {
    segments.push(segment);
    segment = newSegment();
    redirect = null;
  };
  const finish = () => {
    endSegment();
    return { segments, heredocs };
  };
  // ここから先は読めない、という書き方
  const unreadable = (at) => {
    const rest = text.slice(at, at + 2);
    if (text[at] === "`" || rest === "$(" || rest === "((") return true;
    if (text[at] === "$" && !isPowerShell && text[at + 1] === "'") return true;
    if (rest === "${" && !/^\$\{\w+\}/.test(text.slice(at))) return true;
    return isPowerShell && (rest === "<#" || rest === "@'" || rest === '@"' || /[\u2018-\u201f]/.test(text[at]));
  };

  while (i < text.length) {
    const c = text[i];
    if (c === "\n") {
      endSegment();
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
        if (end === -1) return finish();
        heredocs.push({ segment: doc.segment, literal: doc.literal, start, end });
      }
      pending = [];
      continue;
    }
    if (/\s/.test(c)) {
      i++;
      continue;
    }
    if (!isPowerShell && c === "\\" && text[i + 1] === "\n") {
      i += 2;
      continue;
    }
    if (c === "#") {
      const end = text.indexOf("\n", i);
      i = end === -1 ? text.length : end;
      continue;
    }
    if (unreadable(i)) return finish();
    if (!isPowerShell && text.startsWith("<<", i) && text[i + 2] !== "<") {
      const found = /^<<(-?)[ \t]*(?:'([^'\n]+)'|"([^"\n\\$`]+)"|(\w+))(?=[\s;|&<>)]|$)/.exec(text.slice(i));
      if (found === null) return finish();
      // 名前を引用符でくくったときだけ、シェルが中身を展開しない
      pending.push({ segment, tabs: found[1] === "-", name: found[2] ?? found[3] ?? found[4], literal: !found[4] });
      i += found[0].length;
      continue;
    }
    if (c === "<" || c === ">") {
      const op = /^(<<<|>>|>&|<&|>\||<>|<|>)/.exec(text.slice(i))[0];
      redirect = op;
      i += op.length;
      continue;
    }
    if (/[;|&()]/.test(c)) {
      endSegment();
      i++;
      continue;
    }
    // 1つの語
    const start = i;
    let quote = null;
    while (i < text.length && (quote !== null || !/[\s;|&()<>]/.test(text[i]))) {
      const d = text[i];
      if (quote !== "'" && unreadable(i)) return finish();
      if (quote === null && (d === "'" || d === '"')) quote = d;
      else if (d === quote) quote = null;
      else if (d === "\\" && !isPowerShell && quote !== "'") i++;
      i++;
    }
    if (quote !== null) return finish();
    const word = { raw: text.slice(start, i), start, end: i };
    if (redirect !== null) segment.redirects.push({ op: redirect, ...word });
    else segment.words.push(word);
    redirect = null;
  }
  return finish();
};

const PYTHON =
  "^(?:PYTHON(?:IOENCODING|UTF8)=[\\w-]+ )?(?:uv run |docker compose run (?:-T |--rm )*dev )*" +
  "python[\\d.]*(?:\\.exe)?(?: -[IuBs]+| -X utf8)*";
const PYTHON_STDIN = new RegExp(`${PYTHON}(?: -(?: .*)?)?$`);
const PYTHON_CODE = new RegExp(`${PYTHON} -c$`);

// 1組の引用符だけでできた語か（" の中は、シェルが読み替える文字がないものだけ）
const SINGLE_QUOTED = /^'[^']*'$/;
const PLAIN_DOUBLE_QUOTED = /^"[^"\\$`]*"$/;

const GREP_FLAGS =
  /^(?: -[rRnilLcowvhHEFPqsazxIuU]+| -[ABCm] ?\d+| --(?:hidden|line-number|count|ignore-case|recursive|files-with-matches)| --(?:include|exclude|exclude-dir|color)=['\w*.-]+)*$/;

const joinRaw = (words) => words.map((w) => w.raw).join(" ");

// 引数の中で、探す文字の位置にある語か
const isSearchPattern = (words, k) => {
  const verb = words[0].raw.toLowerCase();
  const previous = words[k - 1].raw;
  if (verb === "select-string" || verb === "sls") return previous.toLowerCase() === "-pattern";
  const first = verb === "git" && words[1]?.raw === "grep" ? 2 : 1;
  if (first === 1 && !["grep", "egrep", "rg"].includes(verb)) return false;
  if (k < first) return false;
  const before = words.slice(first, k);
  const isFlagsOnly = (list) => GREP_FLAGS.test(list.map((w) => ` ${w.raw}`).join(""));
  if (previous === "-e") return isFlagsOnly(before.slice(0, -1));
  return isFlagsOnly(before);
};

/** コマンドの文から、ファイルに触れない部分を空白に変えて返す（長さは変わらない） */
export const withoutInertText = (command, toolName) => {
  const { segments, heredocs } = readShell(command, toolName === "PowerShell");
  const changes = [];
  const addPython = (start, end) => changes.push([start, end, keepPythonStrings(command.slice(start, end))]);

  for (const { words } of segments) {
    for (let k = 1; k < words.length; k++) {
      const { raw, start, end } = words[k];
      if (
        PYTHON_CODE.test(joinRaw(words.slice(0, k))) &&
        (SINGLE_QUOTED.test(raw) || PLAIN_DOUBLE_QUOTED.test(raw))
      )
        addPython(start + 1, end - 1);
      else if (/^(['"])[^'"]*\\\.[^'"]*\1$/.test(raw) && isSearchPattern(words, k))
        changes.push([start, end, blank(raw)]);
    }
  }
  for (const { segment, literal, start, end } of heredocs) {
    if (!literal) continue;
    const verb = joinRaw(segment.words);
    // cat は、書く先が .py のファイルのときだけ（画面やパイプに出す形は、シェルで動かせるため）
    const writesPython =
      verb === "cat" &&
      segment.redirects.length === 1 &&
      /^>>?$/.test(segment.redirects[0].op) &&
      /^[\w./-]+\.py$/.test(segment.redirects[0].raw);
    if (writesPython || PYTHON_STDIN.test(verb)) addPython(start, end);
  }

  let out = command;
  for (const [start, end, text] of changes) out = out.slice(0, start) + text + out.slice(end);
  return out;
};
