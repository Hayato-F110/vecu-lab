// protect-secrets の部品：Bash のコマンドの文から、「ファイルに触れない」と構文から言える部分だけを空白に変える。
// 外すのは次の2つだけ。
//   1) python に直接渡すコードの、文字列とコメントの外（`bench.key`・`import secrets`）
//   2) grep に渡す、引用符でくくった探す文字（`grep '\.key' docs`）。結果をほかのコマンドに渡すときは外さない
// 読み取れない書き方（かっこ・$( ) など）や、一覧にないコマンドに当たったら、そこから先は何も外さない
// （止める側に倒す）。PowerShell は引用符とコメントの決まりが違うので、対象にしない。

const blank = (text) => text.replace(/[^\n]/g, " ");

/** Python のコードの、文字列とコメントの外を空白に変える */
const keepPythonStrings = (code) => {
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

// 前に来てもよいコマンド。シェルの状態（関数・別名・PATH など）を変えず、まとまり（{ …; } など）も始めないもの。
// 一覧にない語で始まるコマンドが出たら、そこから先は何も外さない
const KNOWN_COMMAND =
  /^(?:cat|cd|date|docker|echo|egrep|find|gh|git|grep|head|ls|mkdir|node|pwd|python[\d.]*(?:\.exe)?|rg|tail|uv|wc|PYTHON(?:IOENCODING|UTF8)=[\w-]+)$/;

// ここから先は読めない、という書き方
const isUnreadable = (text, at) =>
  text[at] === "`" ||
  /^\$[([']/.test(text.slice(at, at + 2)) ||
  (text.startsWith("${", at) && !/^\$\{\w+\}/.test(text.slice(at)));

// 名前を引用符でくくった heredoc だけ。くくらないと、シェルが中身を展開し、行末の \ で行をつなぐ
const HEREDOC = /^<<(-?)[ \t]*(?:'([^'\n]+)'|"([^"\n\\$`]+)")(?=[ \t\n;|&<>]|$)/;
const REDIRECT = /^(?:<<<|>>|>&|<&|>\||<>|<|>)/;
const newSegment = () => ({ words: [], redirects: [], end: "" });

/** i から始まる heredoc の中身を読む。{ start, end, next }。終わりの行がなければ null */
const readHeredoc = (text, i, { tabs, name }) => {
  for (let at = i; at < text.length; ) {
    const next = text.indexOf("\n", at);
    const stop = next === -1 ? text.length : next;
    const line = text.slice(at, stop);
    const after = next === -1 ? text.length : next + 1;
    if ((tabs ? line.replace(/^\t+/, "") : line) === name) return { start: i, end: at, next: after };
    at = after;
  }
  return null;
};

/** i から始まる1つの語の終わりの位置。読めない書き方なら -1 */
const wordEnd = (text, from) => {
  let quote = null;
  let i = from;
  while (i < text.length && (quote !== null || !/[ \t\n;|&()<>]/.test(text[i]))) {
    const c = text[i];
    if (quote !== "'" && isUnreadable(text, i)) return -1;
    if (quote === null && (c === "'" || c === '"')) quote = c;
    else if (c === quote) quote = null;
    else if (c === "\\" && quote !== "'") i++;
    i++;
  }
  return quote === null ? i : -1;
};

/** コマンドを、区切り（; | & 改行）ごとの語に分ける。語は元の文での位置を持つ。end は、すぐあとの区切り */
class ShellReader {
  constructor(text) {
    this.text = text;
    this.i = 0;
    this.segments = [];
    this.heredocs = [];
    this.segment = newSegment();
    this.pending = []; // 次の改行のあとに始まる heredoc
    this.redirect = null;
  }

  /** 区切りまで読めたものだけを残す。続けてよければ true */
  endSegment(end) {
    const { words } = this.segment;
    if (words.length > 0 && !KNOWN_COMMAND.test(words[0].raw)) return false;
    this.segments.push({ ...this.segment, end });
    this.segment = newSegment();
    this.redirect = null;
    this.i += end.length;
    return true;
  }
  readHeredocs() {
    for (const doc of this.pending.splice(0)) {
      const found = readHeredoc(this.text, this.i, doc);
      if (found === null) return false;
      this.heredocs.push({ words: doc.words, start: found.start, end: found.end });
      this.i = found.next;
    }
    return true;
  }
  /** << と、> < などのつなぎ先 */
  readRedirect() {
    const rest = this.text.slice(this.i);
    if (rest.startsWith("<<") && rest[2] !== "<") {
      const found = HEREDOC.exec(rest);
      if (found === null) return false;
      this.pending.push({ words: this.segment.words, tabs: found[1] === "-", name: found[2] ?? found[3] });
      this.i += found[0].length;
      return true;
    }
    this.redirect = REDIRECT.exec(rest)[0];
    this.i += this.redirect.length;
    return true;
  }
  readWord() {
    const start = this.i;
    const end = wordEnd(this.text, start);
    if (end < 0) return false;
    const raw = this.text.slice(start, end);
    if (this.redirect !== null) this.segment.redirects.push({ op: this.redirect, raw });
    else this.segment.words.push({ raw, start, end });
    this.redirect = null;
    this.i = end;
    return true;
  }
  skipComment() {
    const end = this.text.indexOf("\n", this.i);
    this.i = end === -1 ? this.text.length : end;
    return true;
  }
  /** 1つ分を読む。読めない書き方なら false */
  step() {
    const { text, i } = this;
    const c = text[i];
    if (c === "\n") return this.endSegment(c) && this.readHeredocs();
    if (c === " " || c === "\t") return (this.i += 1) > 0;
    if (c === "#") return this.skipComment();
    if (c === "(" || c === ")" || text.startsWith("&>", i)) return false;
    if (c === "<" || c === ">") return this.readRedirect();
    const mark = /^(?:\|\||&&|[;|&])/.exec(text.slice(i, i + 2));
    return mark === null ? this.readWord() : this.endSegment(mark[0]);
  }
  /** 読めた所までを返す。読めない書き方に当たったら、そこでやめる（そこから先は何も外さない） */
  read() {
    while (this.i < this.text.length) if (!this.step()) return this;
    this.endSegment("");
    return this;
  }
}
const readShell = (text) => new ShellReader(text).read();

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
// 探す文字のあとの語。-e や -f があると、探す文字の位置の語がファイルとして開かれるので、知っている形だけにする
const isPlainRest = (words) =>
  words.every((w) => w.raw === "--" || /^[\w./*][\w./*-]*$/.test(w.raw) || isFlagsOnly([w]));

// words の k 番目が、grep の探す文字の位置にあるか
const isSearchPattern = (words, k) => {
  const first = words[0].raw === "git" && words[1]?.raw === "grep" ? 2 : 1;
  if (first === 1 && !["grep", "egrep", "rg"].includes(words[0].raw)) return false;
  if (k < first) return false;
  const before = words.slice(first, k);
  if (!isPlainRest(words.slice(k + 1))) return false;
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
  for (const { words, start, end } of heredocs)
    if (PYTHON_STDIN.test(joinRaw(words))) addPython(start, end);

  let out = command;
  for (const [start, end, text] of changes) out = out.slice(0, start) + text + out.slice(end);
  return out;
};
