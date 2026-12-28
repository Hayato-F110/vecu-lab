// コマンドの文を読む部品。守りの Hook が共通で使う（読み方が Hook ごとに違うと、片方だけが見逃すため）。
// 1. 区切り：引用符・heredoc・かっこ・行の続きを読み分け、命令ごとの語の並びにする（readCommands）
// 2. 命令ごとに、働く場所（work-place.mjs が追う）と、そこで効いている設定を付ける（dir・env）
// Bash と PowerShell で読み方が違うので、道具の名前（tool_name）を必ず渡す。
// 読み違えたときは「命令として読む」側に倒す（終わりのない heredoc は、捨てずに命令として読む）。
// 使わないもの：protect-secrets.mjs と inert-text.mjs。あちらは「確実に無害と読めた所だけを外し、
// 読めなければ全部を調べる」役で、ここの読み違いが秘密情報の見逃しになるのを避けるため、分けておく。
// 読めないもの：変数・別名・スクリプトのファイルの中・-EncodedCommand（実行しないと分からない）。
import { nameOf, Place } from "./work-place.mjs";

const POWERSHELL = "PowerShell";
const CMD = "cmd";

/** 命令の種類。inner は、ほかのシェルに渡す文の中。quoted は、二重引用符の中の $( ) */
export const OUTER = "outer";
export const QUOTED = "quoted";
export const INNER = "inner";

/** 指定（-x・--xx。値を取るものは値も）を飛ばした残り */
export const skipOptions = (words, withValue) => {
  let i = 0;
  while ((words[i] ?? "").startsWith("-")) i += withValue.includes(words[i]) ? 2 : 1;
  return words.slice(i);
};

/** 指定の値（-x 値・--xx 値・--xx=値・-x値）。names は、同じ意味の指定。flags は、値を取らない短い指定の文字。なければ null */
export const optionValue = (words, names, flags = "") => {
  const bundle = flags === "" ? null : new RegExp(`^-[${flags}]+(?=[^-])`);
  for (const [i, written] of words.entries()) {
    const word = bundle === null ? written : written.replace(bundle, "-"); // -dH を -H にする
    if (names.includes(word)) return words[i + 1] ?? null;
    for (const name of names) {
      if (name.startsWith("--") ? word.startsWith(`${name}=`) : !word.startsWith("--") && word.startsWith(name))
        return word.slice(name.length).replace(/^=/, "");
    }
  }
  return null;
};

// ---- ほかのシェルに渡す文 ----

const SHELLS = ["bash", "sh", "zsh", "dash", "ash", "ksh", "mksh", "csh", "tcsh", "fish"];
// 後ろの4つはシェルではないが、-c の文をシェルに渡す
const POSIX_SHELLS = new Set([...SHELLS, "su", "runuser", "sg", "flock"]);
const PS_SHELLS = new Set(["pwsh", "powershell"]);
const EVALS = new Set(["eval", "iex", "invoke-expression"]);
// ssh の、値を取る指定
const SSH_VALUES = [..."pilomFJLRDbcEeIOQSWw"].map((letter) => `-${letter}`);
/** 次の語が、動かす文になる指定か。Bash などは -c をまとめた短い指定（-ec・-lc）も、PowerShell は -Command を省いた形も */
const isRunOption = (word, isPs) =>
  isPs ? word.length > 1 && "-command".startsWith(word.toLowerCase()) : /^-[a-z]{0,3}c[a-z]{0,3}$/i.test(word) || word === "--command";
/** シェルの名前が入っている変数か（$SHELL -c）。命令の先頭なら、どの変数も */
const isShellVariable = (word, i) => /^\$\{?(?:SHELL|BASH|SH)\}?$/.test(word) || (i === 0 && /^\$\{?\w+\}?$/.test(word));

/** 渡された文を命令として動かす、シェルの名前か（nameOf でそろえた名前。eval も含む） */
export const isShell = (name) => SHELLS.includes(name) || PS_SHELLS.has(name) || name === "eval";
/** そのシェルが読む言葉 */
export const languageOf = (name) => (PS_SHELLS.has(name) ? POWERSHELL : "Bash");
/** 標準入力の文を命令として動かすもの（ssh の先も、シェルが読む）の言葉。なければ null */
const stdinLanguage = (words) => {
  const name = words.map(nameOf).find((n) => POSIX_SHELLS.has(n) || PS_SHELLS.has(n) || n === "ssh");
  return name === undefined ? null : languageOf(name);
};

/** cmd の /d /s /c のように並ぶ指定の、/c か /k の位置。なければ -1 */
const cmdRunAt = (words) => {
  const end = words.findIndex((w) => !/^(?:\/{1,2}[a-z](?::\w+)?)+$/i.test(w));
  return (end < 0 ? words : words.slice(0, end)).findIndex((w) => /\/[ck]$/i.test(w));
};
/** git rebase の -x・--exec に渡す文 */
const rebaseScripts = (words) =>
  words[0] === "rebase" || words.includes("rebase")
    ? words.flatMap((w, i) => (w === "-x" || w === "--exec" ? [words[i + 1] ?? ""] : w.startsWith("--exec=") ? [w.slice(7)] : []))
    : [];

/** 命令がほかのシェルに渡す文 [{ text, tool, stays }]。stays は、同じシェルで動き、移動が外に残るもの */
const scriptsIn = (words, tool) => {
  const scripts = [];
  words.forEach((word, i) => {
    const name = nameOf(word);
    const rest = words.slice(i + 1);
    if (EVALS.has(name)) {
      const text = rest.filter((w) => !/^-command$/i.test(w)).join(" ");
      scripts.push({ text, tool: name === "eval" ? "Bash" : tool, stays: true });
    } else if (name === "cmd" && cmdRunAt(rest) >= 0) {
      scripts.push({ text: rest.slice(cmdRunAt(rest) + 1).join(" "), tool: CMD, stays: false });
    } else if (name === "ssh") {
      scripts.push({ text: skipOptions(rest, SSH_VALUES).slice(1).join(" "), tool: "Bash", stays: false });
    } else if (name === "trap") {
      scripts.push({ text: skipOptions(rest, [])[0] ?? "", tool: "Bash", stays: false });
    } else if (name === "git") {
      for (const text of rebaseScripts(rest)) scripts.push({ text, tool: "Bash", stays: false });
    } else if (POSIX_SHELLS.has(name) || PS_SHELLS.has(name) || isShellVariable(word, i)) {
      const isPs = PS_SHELLS.has(name);
      const at = rest.findIndex((w) => isRunOption(w, isPs));
      if (at < 0) return;
      const text = isPs ? rest.slice(at + 1).join(" ") : (rest[at + 1] ?? "");
      scripts.push({ text, tool: languageOf(name), stays: false });
    }
  });
  return scripts.filter((s) => s.text !== "");
};

// ---- 区切り ----

// Bash の算術。$((1<<2)) と (( x = 1<<2 ))。中に命令は書けない
const ARITHMETIC = /^\$\(\([^\n"'`;|&)]*\)\)/;
const BARE_ARITHMETIC = /^\(\([^\n"'`;|&)]*<<[^\n"'`;|&)]*\)\)/;
const HEREDOC = /^<<-?[ \t]*(?:'([^'\n]+)'|"([^"\n]+)"|\\?([\w.-]+))/;

/**
 * 文を頭から読む。steps の並びの順に試し、読めたものが読む位置（i）を進める。
 * commands は、読んだ順の命令の並び（中のシェルの命令も同じ並びに入れる）
 */
class Reader {
  constructor(text, tool, { from = 0, stop = null, place = new Place(), kind = OUTER, commands = [], nested = false } = {}) {
    this.s = text;
    this.i = from;
    this.tool = tool;
    this.ps = tool !== "Bash";
    this.escape = this.ps ? "`" : "\\";
    this.stop = stop; // 読み終わる文字（$( ) の「)」、バッククォート）
    this.places = [place]; // かっこごとの場所。最後が今の場所
    this.kind = kind;
    this.commands = commands;
    this.nested = nested; // $( ) の中か
    this.output = []; // $( ) の中の heredoc の文。外の命令の引数になる
    this.heredocs = []; // 次の改行のあとに始まる heredoc
    this.clear();
    this.ops = [];
    this.word = null;
  }

  clear() {
    this.words = [];
    this.redirect = null; // 次の語は、つなぎ先のファイル（file）か、渡す文（text）
    this.given = []; // <<< で渡す文
    this.texts = []; // 引数の $( ) が出す文（中の heredoc）
  }
  get place() {
    return this.places.at(-1);
  }
  starts(text) {
    return this.s.startsWith(text, this.i);
  }
  match(pattern) {
    return this.s.slice(this.i).match(pattern);
  }
  /** text が見つかる所までの文。読む位置は、text のあとへ進める。なければ終わりまで */
  until(text, from) {
    const end = this.s.indexOf(text, from);
    this.i = end < 0 ? this.s.length : end + text.length;
    return this.s.slice(from, end < 0 ? this.s.length : end);
  }

  add(text) {
    this.word = (this.word ?? "") + text;
  }
  endWord() {
    if (this.word === null) return;
    if (this.redirect === "text") this.given.push(this.word);
    else if (this.redirect === null) this.words.push(this.word);
    this.redirect = null;
    this.word = null;
  }

  /** 命令を1つ終える。op は、次の命令との間のつなぎ。open は、文の終わりで途切れた命令 */
  endCommand(op, open = false) {
    this.endWord();
    if (this.words.length > 0) {
      const { words, ops, kind, place, given, nested } = this;
      const { folder } = readPrefix(words);
      // env -C などが決めた場所は、この命令と、この命令がほかのシェルに渡す文にだけ効く
      const own = folder === null ? place : place.copy();
      if (folder !== null) own.enter(folder);
      this.commands.push({ words, ops, kind, tool: this.tool, ...own.here, env: place.env, given, nested, open });
      this.readScripts(words, given, own);
      // Bash の | と & の前の命令は、別のシェルで動くので、移動も設定も残らない
      if (this.ps || (op !== "|" && op !== "&")) {
        place.follow(withoutPrefix(words));
        place.remember(this.ps ? words : withoutPrefix(words));
      }
      this.ops = [];
    }
    this.clear();
    if (op) this.ops.push(op);
  }

  readScripts(words, given, place) {
    for (const { text, tool, stays } of scriptsIn(words, this.tool)) {
      const inner = stays ? place : place.copy();
      this.readInner(text, tool, inner);
      for (const output of this.texts) this.readInner(output, tool, inner);
    }
    this.output.push(...this.texts);
    const language = given.length > 0 ? stdinLanguage(words) : null;
    if (language !== null) for (const text of given) this.readInner(text, language, place.copy());
  }
  readInner(text, tool, place) {
    new Reader(text, tool, { place, kind: INNER, commands: this.commands }).read();
  }

  /**
   * $( ) やバッククォートの中を読み、終わりの次へ進む。語には、元の書き方のまま残す
   * （消すと、実行しないと分からない場所や番号を「書いていない」と取り違え、今の場所を調べて通してしまう）
   */
  readSubstitution(from, stop, kind) {
    const { s, tool, commands, i: start } = this;
    const place = this.place.copy();
    const inner = new Reader(s, tool, { from, stop, place, kind: this.kind === OUTER ? kind : this.kind, commands, nested: true });
    this.i = inner.read();
    this.texts.push(...inner.output);
    this.add(s.slice(start, this.i));
  }
  /** 文の中の $( ) とバッククォートだけを、命令として読む（シェルが、文を渡す前に中を動かすため） */
  readExpansions(text) {
    const { tool, kind, commands } = this;
    const inner = new Reader(text, tool, { place: this.place.copy(), kind, commands });
    while (inner.i < text.length) readInsideQuotes(inner);
  }

  read() {
    while (this.i < this.s.length) {
      if (this.places.length === 1 && this.s[this.i] === this.stop) {
        this.endCommand(null);
        return this.i + 1;
      }
      STEPS.find((step) => step(this));
    }
    this.endCommand(null, true);
    return this.i;
  }
}

/** PowerShell だけの書き方：ヒアストリングと、範囲の注釈 */
const readPowerShellBlock = (r) => {
  if (!r.ps) return false;
  const here = r.match(/^@(['"])[ \t]*\n/);
  if (here) {
    const text = r.until(`\n${here[1]}@`, r.i + here[0].length - 1);
    if (here[1] === '"') r.readExpansions(text);
    r.add("");
    return true;
  }
  if (!r.starts("<#")) return false;
  r.until("#>", r.i);
  return true;
};

/** 逃がしの記号。改行の前なら、次の行へ続ける */
const readEscape = (r) => {
  if (r.s[r.i] !== r.escape) return false;
  const next = r.s[r.i + 1] ?? "";
  if (next !== "\n") r.add(next);
  else if (r.ps) r.endWord();
  r.i += 2;
  return true;
};

/** '…' と、Bash の $'…'。中は文字だけ */
const readSingleQuote = (r) => {
  if (!r.ps && r.starts("$'")) {
    const text = r.match(/^\$'((?:\\[\s\S]|[^'\\])*)'?/);
    r.add(text[1].replace(/\\([\s\S])/g, "$1"));
    r.i += text[0].length;
    return true;
  }
  if (r.s[r.i] !== "'") return false;
  r.add(r.until("'", r.i + 1));
  return true;
};

/** "…" の中の1つ分。$( ) とバッククォートの中は、命令として読む */
const readInsideQuotes = (r) => {
  const c = r.s[r.i];
  const arithmetic = r.ps ? null : r.match(ARITHMETIC);
  if (arithmetic) r.i += arithmetic[0].length;
  else if (r.starts("$(")) r.readSubstitution(r.i + 2, ")", QUOTED);
  else if (c === "`" && !r.ps) r.readSubstitution(r.i + 1, "`", QUOTED);
  else if (c === r.escape && (r.ps || /^\\[$`"\\\n]/.test(r.s.slice(r.i, r.i + 2)))) {
    // Bash の "…" の中の \ は、この5つの前だけで逃がしになる（C:\Program Files の \ は残る）
    const next = r.s[r.i + 1] ?? "";
    if (next !== "\n") r.add(next);
    r.i += 2;
  } else {
    r.add(c);
    r.i += 1;
  }
};
const readDoubleQuote = (r) => {
  if (r.s[r.i] !== '"') return false;
  r.add("");
  r.i += 1;
  while (r.i < r.s.length && r.s[r.i] !== '"') readInsideQuotes(r);
  r.i += 1;
  return true;
};

const readComment = (r) => {
  if (r.s[r.i] !== "#" || r.word !== null) return false;
  // バッククォートの中の注釈は、閉じるバッククォートで終わる（`# 注釈`）
  const isEnd = (c) => c === "\n" || (c === "`" && r.stop === "`");
  while (r.i < r.s.length && !isEnd(r.s[r.i])) r.i += 1;
  return true;
};

/** Bash の ${x:-…}。中の引用符・$( )・${ } も読む。終わりが見つからなければ、読む前に戻して false */
const readBraces = (r) => {
  if (r.ps || !r.starts("${")) return false;
  const { i: start, word } = r;
  r.i += 2;
  while (r.i < r.s.length && r.s[r.i] !== "}") {
    INSIDE_BRACES.find((step) => step(r));
  }
  const isClosed = r.s[r.i] === "}";
  r.i = isClosed ? r.i + 1 : start;
  r.word = word;
  if (isClosed) r.add(r.s.slice(start, r.i));
  return isClosed;
};

/** 命令を書けない所：算術と、終わりの分からない ${x#'}・PowerShell の @{u} の中 */
const readPlainBlock = (r) => {
  const block =
    (r.ps ? null : (r.match(ARITHMETIC) ?? r.match(BARE_ARITHMETIC))) ??
    r.match(/^\$\{[^\n}]*\}/) ??
    (r.word === null ? null : r.match(/^\{[\w.-]*\}/));
  if (!block) return false;
  r.add(block[0]);
  r.i += block[0].length;
  return true;
};

const readSubstitutions = (r) => {
  const c = r.s[r.i];
  if (c === "$" && r.s[r.i + 1] === "(") r.readSubstitution(r.i + 2, ")", OUTER);
  else if (c === "`" && !r.ps) r.readSubstitution(r.i + 1, "`", OUTER);
  // 語のあとの（…）は、引数の1つ（PowerShell の (Get-Date)、Bash の <( ) と x=( )）
  else if (c === "(" && (r.word !== null || r.words.length > 0)) r.readSubstitution(r.i + 1, ")", OUTER);
  else return false;
  return true;
};

const readHeredocMark = (r) => {
  if (r.ps || !r.starts("<<")) return false;
  r.endWord();
  if (r.starts("<<<")) {
    r.redirect = "text";
    r.i += 3;
    return true;
  }
  const mark = r.match(HEREDOC);
  // 印に引用符も \ もなければ、シェルが中の $( ) を動かす
  const expands = mark?.[3] !== undefined && !mark[0].includes("\\");
  // (bash) <<EOF・done <<EOF は、囲みの中の命令が受け取る。どれかは決められないので、前の命令を全部見る
  const isGroup = r.words.length === 0 || /^(?:done|fi|esac)$/.test(r.words[0]);
  if (mark) r.heredocs.push({ tag: mark[1] ?? mark[2] ?? mark[3], from: isGroup ? 0 : r.commands.length, expands });
  r.i += mark ? mark[0].length : 2;
  return true;
};

/** heredoc の中身を1つ読む。シェルに渡すものは、命令として読む。終わりの行がなければ、捨てずに次の行から命令として読む */
const readHeredocBody = (r, { tag, from, expands }) => {
  const lines = r.s.slice(r.i).split("\n");
  const end = lines.findIndex((line) => line.trim() === tag);
  if (end < 0) return;
  const body = lines.slice(0, end).join("\n");
  r.i += lines.slice(0, end + 1).join("\n").length + 1;
  // cat <<EOF | bash のように、同じ行の後ろの命令がシェルのこともある
  const receiver = r.commands.slice(from).find((c) => stdinLanguage(c.words) !== null);
  if (receiver !== undefined) {
    const { dir, lost, env, words } = receiver;
    r.readInner(body, stdinLanguage(words), new Place({ here: { dir, lost }, last: r.place.last, pushed: r.place.pushed, env }));
  } else {
    r.output.push(body);
    if (expands) r.readExpansions(body);
  }
};
const readNewline = (r) => {
  if (r.s[r.i] !== "\n") return false;
  r.endCommand("\n");
  r.i += 1;
  for (const heredoc of r.heredocs.splice(0)) readHeredocBody(r, heredoc);
  return true;
};

/** つなぎ先のファイル（> 2>&1 &> <）。次の語を、命令の語に数えない。& は区切りではない */
const readRedirect = (r) => {
  const mark = r.match(/^(?:&>>?|>[>&|]*|<&?)/);
  if (!mark) return false;
  if (/^[\d*]$/.test(r.word ?? "")) r.word = null;
  r.endWord();
  r.redirect = "file";
  r.i += mark[0].length;
  return true;
};

const readSeparator = (r) => {
  const mark = r.match(/^(?:&&|\|\||[;|&])/);
  if (!mark) return false;
  const isCall = r.ps && mark[0] === "&" && r.word === null && r.words.length === 0; // PowerShell の呼び出し（& 命令）
  if (!isCall) r.endCommand(mark[0]);
  r.i += mark[0].length;
  return true;
};

/** ( ) と { }。Bash の ( ) の中の移動は、外に残らない */
const readGroup = (r) => {
  const c = r.s[r.i];
  if (c === "(") {
    r.endCommand(null);
    r.places.push(r.ps ? r.place : r.place.copy());
  } else if (c === ")") {
    r.endCommand(null);
    if (r.places.length > 1) r.places.pop();
  } else if (r.ps && (c === "{" || c === "}")) {
    r.endCommand(";"); // try { … } finally { … } は、前の結果によらずに進む
  } else if (r.word === null && r.match(/^[{}](?=[\s;&|)]|$)/)) {
    r.endCommand(null); // Bash の { } は、1つの語のときだけ囲みになる（find の {} は引数）
  } else return false;
  r.i += 1;
  return true;
};

const readRest = (r) => {
  const c = r.s[r.i];
  if (/\s/.test(c)) r.endWord();
  else r.add(c);
  r.i += 1;
  return true;
};

// ${ } の中で試す順番
const INSIDE_BRACES = [
  readEscape,
  readSingleQuote,
  readDoubleQuote,
  readBraces,
  readSubstitutions,
  (r) => {
    r.i += 1;
    return true;
  },
];

// 試す順番。長い記号を先に見る（<<< は < より前、&& は & より前）
const STEPS = [
  readPowerShellBlock,
  readEscape,
  readSingleQuote,
  readDoubleQuote,
  readComment,
  readBraces,
  readPlainBlock,
  readSubstitutions,
  readHeredocMark,
  readNewline,
  readRedirect,
  readSeparator,
  readGroup,
  readRest,
];

/**
 * コマンドを、読んだ順の命令の並びにする：{ words, ops, kind, tool, dir, lost, env, given, nested, open }。
 * ops は前の命令との間のつなぎ、tool はその命令を動かすシェル、dir は働く場所（null は、始めた場所）、env は決めた設定、
 * given は <<< で渡す文、nested は $( ) の中の命令、open は文の終わりで途切れた命令
 */
export const readCommands = (command, tool = "Bash") => {
  if (typeof command !== "string") return [];
  const reader = new Reader(command.replace(/\r\n/g, "\n"), tool === POWERSHELL ? POWERSHELL : "Bash");
  reader.read();
  return reader.commands;
};

// ---- 前に付けて、ほかの命令を動かすもの ----

const KEYWORDS = new Set(["if", "then", "else", "elif", "do", "while", "until", "!", "{", "}"]);
/** timeout の、値を取る指定 */
export const TIMEOUT_VALUES = ["-k", "-s", "--kill-after", "--signal"];
// 前に付ける命令 → 値を取る指定。足すときは、ここだけを直す（Hook は withoutPrefix か PREFIX を使う）
const WRAPPERS = new Map([
  ["command", []],
  ["exec", ["-a"]],
  ["time", ["-f", "-o", "--format", "--output"]],
  ["nohup", []],
  ["winpty", []],
  ["nice", ["-n", "--adjustment"]],
  ["sudo", [
    "-u", "-g", "-h", "-p", "-C", "-D", "-R", "-r", "-t", "-T", "-U",
    "--user", "--group", "--host", "--prompt", "--close-from", "--chdir", "--chroot", "--role", "--type", "--command-timeout",
  ]],
  ["env", ["-u", "-C", "--unset", "--chdir"]],
  ["xargs", [
    "-n", "-I", "-P", "-L", "-d", "-s", "-E", "-a",
    "--max-args", "--max-procs", "--delimiter", "--arg-file", "--max-chars", "--process-slot-var",
  ]],
  ["timeout", TIMEOUT_VALUES],
]);
// 動かす命令の場所を変える指定
const FOLDER_OPTIONS = { env: ["-C", "--chdir"], sudo: ["-D", "--chdir"] };
// command -v・-V は、命令を探すだけで動かさない
const ONLY_LOOKS = /^-[a-zA-Z]*[vV]/;

const WRAPPER_PATTERNS = [...WRAPPERS].map(([name, values]) => {
  // 値を取る指定は、値ごと1つに読む（読み方を1通りにして、長い文でも遅くしない）
  const [valued, others] =
    values.length > 0 ? [String.raw`(?:${values.join("|")})\s+[^\s;&|]+|`, String.raw`(?!(?:${values.join("|")})\s)`] : ["", ""];
  const limit = name === "timeout" ? String.raw`\s+\d[^\s;&|]*` : "";
  const runs = name === "command" ? String.raw`(?!\s+-[a-zA-Z]*[vV])` : "";
  return String.raw`${name}${runs}(?:\s+(?:${valued}${others}-[^\s;&|]+))*${limit}`;
});
/** 前に付くもの（環境の指定・WRAPPERS）の、正規表現の文。文のまま探す Hook が使う（パイプのつなぎ方や、くり返しの中を見るため） */
export const PREFIX = String.raw`(?:(?:[A-Za-z_]\w*=\S*|${WRAPPER_PATTERNS.join("|")})\s+)*`;

/** 先頭の環境の指定（A=1）・シェルの語・PowerShell の代入・timeout などを除いた語の並びと、env -C などが決めた場所 */
const readPrefix = (words) => {
  let w = words;
  let folder = null;
  for (;;) {
    if (KEYWORDS.has(w[0]) || /^[A-Za-z_]\w*=/.test(w[0] ?? "")) w = w.slice(1);
    else if (/^\$[\w:]+$/.test(w[0] ?? "") && w[1] === "=") w = w.slice(2);
    else if (WRAPPERS.has(nameOf(w[0]))) {
      const name = nameOf(w[0]); // 場所つき（/usr/bin/timeout）でも、最後の名前で見る
      if (name === "command" && ONLY_LOOKS.test(w[1] ?? "")) return { words: w, folder };
      const rest = skipOptions(w.slice(1), WRAPPERS.get(name));
      folder = optionValue(w.slice(1, w.length - rest.length), FOLDER_OPTIONS[name] ?? []) ?? folder;
      w = rest;
      if (name === "timeout") w = w.slice(1);
    } else return { words: w, folder };
  }
};
export const withoutPrefix = (words) => readPrefix(words).words;
