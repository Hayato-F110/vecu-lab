// コマンドの文を読む部品。守りの Hook が共通で使う（読み方が Hook ごとに違うと、片方だけが見逃すため）。
// 1. 区切り：引用符・heredoc・かっこ・行の続きを読み分け、命令ごとの語の並びにする（readCommands）
// 2. git の前の指定：-C・--git-dir などを飛ばし、サブコマンドと場所を返す（gitCall）
// 3. 場所の移動：cd・Push-Location などを追い、命令ごとに働く場所を付ける（dir）
// Bash と PowerShell で読み方が違うので、道具の名前（tool_name）を必ず渡す。
// 読み違えたときは「命令として読む」側に倒す（終わりのない heredoc は、捨てずに命令として読む）。
// 使わないもの：protect-secrets.mjs と inert-text.mjs。あちらは「確実に無害と読めた所だけを外し、
// 読めなければ全部を調べる」役で、ここの読み違いが秘密情報の見逃しになるのを避けるため、分けておく。
// 読めないもの：変数・別名・スクリプトのファイルの中・-EncodedCommand（実行しないと分からない）。
import os from "node:os";

const POWERSHELL = "PowerShell";
const CMD = "cmd";

/** 命令の種類。inner は、ほかのシェルに渡す文の中。quoted は、二重引用符の中の $( ) */
export const OUTER = "outer";
export const QUOTED = "quoted";
export const INNER = "inner";

/** 場所や .exe・.cmd を外した、命令の名前（小文字） */
export const nameOf = (word) =>
  String(word ?? "")
    .replace(/\\/g, "/")
    .split("/")
    .pop()
    .toLowerCase()
    .replace(/\.(exe|cmd)$/, "");

/** 指定（-x・--xx。値を取るものは値も）を飛ばした残り */
export const skipOptions = (words, withValue) => {
  let i = 0;
  while ((words[i] ?? "").startsWith("-")) i += withValue.includes(words[i]) ? 2 : 1;
  return words.slice(i);
};

// ---- 場所の移動 ----

const MOVES = new Set(["cd", "chdir", "sl", "set-location", "pushd", "push-location"]);
const PUSHES = new Set(["pushd", "push-location"]);
const POPS = new Set(["popd", "pop-location"]);
export const isMove = (word) => MOVES.has(nameOf(word)) || POPS.has(nameOf(word));

const isAbsolute = (place) => /^(?:[A-Za-z]:)?[\\/]/.test(place);
/** Git Bash の /c/… は c:/…、~ は自分のフォルダにする（そのまま渡すと、場所が見つからないため） */
const plainPlace = (place) => {
  const drive = place.match(/^\/([a-zA-Z])(\/.*)?$/);
  if (drive) return `${drive[1]}:${drive[2] ?? "/"}`;
  return /^~(?=[\\/]|$)/.test(place) ? os.homedir() + place.slice(1) : place;
};
/** 場所をつなぐ（あとが絶対の場所なら、あとだけ） */
const joinPlace = (base, next) => {
  const place = plainPlace(next);
  return base === null || isAbsolute(place) ? place : `${base}/${place}`;
};

/** 今いる場所。dir が null なら、コマンドを始めた場所。lost は、戻った先が分からない */
class Place {
  constructor({ dir, last, pushed, lost } = { dir: null, last: undefined, pushed: [], lost: false }) {
    this.dir = dir;
    this.last = last;
    this.pushed = [...pushed];
    this.lost = lost;
  }
  copy() {
    return new Place(this);
  }
  go(dir) {
    this.last = this.dir;
    this.lost = dir === undefined;
    this.dir = dir ?? null;
  }
  /** 移動の命令なら、場所を変える */
  follow(words) {
    const name = nameOf(words[0]);
    if (POPS.has(name)) this.go(this.pushed.pop());
    if (!MOVES.has(name)) return;
    const target = words.slice(1).find((w) => w === "-" || (!w.startsWith("-") && w.toLowerCase() !== "/d"));
    if (PUSHES.has(name)) this.pushed.push(this.dir);
    if (target === undefined) this.go(PUSHES.has(name) ? undefined : os.homedir());
    else this.go(target === "-" ? this.last : joinPlace(this.dir, target));
  }
}

// ---- ほかのシェルに渡す文 ----

const POSIX_SHELLS = new Set(["bash", "sh", "zsh", "dash", "ash"]);
const PS_SHELLS = new Set(["pwsh", "powershell"]);
const EVALS = new Set(["eval", "iex", "invoke-expression"]);
// -c をまとめた短い指定（-ec・-lc）も含める。-NonInteractive などを取り違えないよう、短いものだけ
const RUN_OPTION = /^(?:-[a-z]{0,3}c[a-z]{0,3}|-command)$/i;

const languageOf = (name) => (PS_SHELLS.has(name) ? POWERSHELL : "Bash");
/** 標準入力の文を命令として動かすもの（ssh の先も、シェルが読む）の言葉。なければ null */
const stdinLanguage = (words) => {
  const name = words.map(nameOf).find((n) => POSIX_SHELLS.has(n) || PS_SHELLS.has(n) || n === "ssh");
  return name === undefined ? null : languageOf(name);
};

/** 命令がほかのシェルに渡す文 [{ text, tool, stays }]。stays は、同じシェルで動き、移動が外に残るもの */
const scriptsIn = (words, tool) => {
  const scripts = [];
  words.forEach((word, i) => {
    const name = nameOf(word);
    const rest = words.slice(i + 1);
    if (EVALS.has(name)) {
      const text = rest.filter((w) => !/^-command$/i.test(w)).join(" ");
      scripts.push({ text, tool: name === "eval" ? "Bash" : tool, stays: true });
    } else if (name === "cmd" && /^\/{1,2}[ck]$/i.test(rest[0] ?? "")) {
      scripts.push({ text: rest.slice(1).join(" "), tool: CMD, stays: false });
    } else if (POSIX_SHELLS.has(name) || PS_SHELLS.has(name)) {
      const at = rest.findIndex((w) => RUN_OPTION.test(w));
      if (at < 0) return;
      const text = PS_SHELLS.has(name) ? rest.slice(at + 1).join(" ") : (rest[at + 1] ?? "");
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
  constructor(text, tool, { from = 0, stop = null, place = new Place(), kind = OUTER, commands = [] } = {}) {
    this.s = text;
    this.i = from;
    this.tool = tool;
    this.ps = tool !== "Bash";
    this.escape = this.ps ? "`" : "\\";
    this.stop = stop; // 読み終わる文字（$( ) の「)」、バッククォート）
    this.places = [place]; // かっこごとの場所。最後が今の場所
    this.kind = kind;
    this.commands = commands;
    this.heredocs = []; // 次の改行のあとに始まる heredoc
    this.clear();
    this.ops = [];
    this.word = null;
  }

  clear() {
    this.words = [];
    this.redirect = null; // 次の語は、つなぎ先のファイル（file）か、渡す文（text）
    this.given = []; // <<< で渡す文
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

  /** 命令を1つ終える。op は、次の命令との間のつなぎ */
  endCommand(op) {
    this.endWord();
    if (this.words.length > 0) {
      const { words, ops, kind, place, given } = this;
      this.commands.push({ words, ops, kind, tool: this.tool, dir: place.dir, lost: place.lost });
      this.readScripts(words, given);
      // Bash の | と & の前の命令は、別のシェルで動くので、移動が残らない
      if (this.ps || (op !== "|" && op !== "&")) place.follow(words);
      this.ops = [];
    }
    this.clear();
    if (op) this.ops.push(op);
  }

  readScripts(words, given) {
    for (const { text, tool, stays } of scriptsIn(words, this.tool)) this.readInner(text, tool, stays);
    const language = given.length > 0 ? stdinLanguage(words) : null;
    if (language !== null) for (const text of given) this.readInner(text, language, false);
  }
  readInner(text, tool, stays) {
    const place = stays ? this.place : this.place.copy();
    new Reader(text, tool, { place, kind: INNER, commands: this.commands }).read();
  }

  /** $( ) やバッククォートの中を読み、終わりの次へ進む */
  readSubstitution(from, stop, kind) {
    const { s, tool, commands } = this;
    const place = this.place.copy();
    this.i = new Reader(s, tool, { from, stop, place, kind: this.kind === OUTER ? kind : this.kind, commands }).read();
    this.add("");
  }

  read() {
    while (this.i < this.s.length) {
      if (this.places.length === 1 && this.s[this.i] === this.stop) {
        this.endCommand(null);
        return this.i + 1;
      }
      STEPS.find((step) => step(this));
    }
    this.endCommand(null);
    return this.i;
  }
}

/** PowerShell だけの書き方：ヒアストリングと、範囲の注釈 */
const readPowerShellBlock = (r) => {
  if (!r.ps) return false;
  const here = r.match(/^@(['"])\n/);
  if (here) {
    r.until(`\n${here[1]}@`, r.i + 2);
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
  while (r.i < r.s.length && r.s[r.i] !== "\n") r.i += 1;
  return true;
};

/** 命令を書けない所：算術と、${x#'}・PowerShell の @{u} の中 */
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
  if (mark) r.heredocs.push({ tag: mark[1] ?? mark[2] ?? mark[3], from: r.commands.length });
  r.i += mark ? mark[0].length : 2;
  return true;
};

/** heredoc の中身を1つ読む。シェルに渡すものは、命令として読む。終わりの行がなければ、捨てずに次の行から命令として読む */
const readHeredocBody = (r, { tag, from }) => {
  const lines = r.s.slice(r.i).split("\n");
  const end = lines.findIndex((line) => line.trim() === tag);
  if (end < 0) return;
  const body = lines.slice(0, end).join("\n");
  r.i += lines.slice(0, end + 1).join("\n").length + 1;
  // cat <<EOF | bash のように、同じ行の後ろの命令がシェルのこともある
  const language = r.commands.slice(from).map((c) => stdinLanguage(c.words)).find((l) => l !== null);
  if (language !== undefined) r.readInner(body, language, false);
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

// 試す順番。長い記号を先に見る（<<< は < より前、&& は & より前）
const STEPS = [
  readPowerShellBlock,
  readEscape,
  readSingleQuote,
  readDoubleQuote,
  readComment,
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
 * コマンドを、読んだ順の命令の並びにする：{ words, ops, kind, tool, dir, lost }。
 * ops は前の命令との間のつなぎ、tool はその命令を動かすシェル、dir は働く場所（null は、始めた場所）
 */
export const readCommands = (command, tool = "Bash") => {
  if (typeof command !== "string") return [];
  const reader = new Reader(command.replace(/\r\n/g, "\n"), tool === POWERSHELL ? POWERSHELL : "Bash");
  reader.read();
  return reader.commands;
};

// ---- 前に付けて、ほかの命令を動かすもの ----

const KEYWORDS = new Set(["if", "then", "else", "elif", "do", "while", "until", "!", "{", "}", "command", "exec"]);
// 値を取る指定
const WRAPPERS = new Map([
  ["time", []],
  ["nohup", []],
  ["nice", ["-n"]],
  ["sudo", ["-u"]],
  ["env", ["-u"]],
  ["timeout", ["-k", "-s", "--kill-after", "--signal"]],
]);

/** 先頭の環境の指定（A=1）・シェルの語・PowerShell の代入・timeout などを除いた語の並び */
export const withoutPrefix = (words) => {
  let w = words;
  for (;;) {
    if (KEYWORDS.has(w[0]) || /^[A-Za-z_]\w*=/.test(w[0] ?? "")) w = w.slice(1);
    else if (/^\$[\w:]+$/.test(w[0] ?? "") && w[1] === "=") w = w.slice(2);
    else if (WRAPPERS.has(w[0])) {
      const name = w[0];
      w = skipOptions(w.slice(1), WRAPPERS.get(name));
      if (name === "timeout") w = w.slice(1);
    } else return w;
  }
};

// ---- git ----

/** git の、サブコマンドの前に置く、次の語を値に取る指定（--exec-path は = の形だけが値を取る） */
export const GIT_VALUES = ["-C", "-c", "--git-dir", "--work-tree", "--namespace", "--config-env", "--attr-source"];

/**
 * 命令の中の git の呼び出し。なければ null。先頭でなくても見る（timeout 60 git …・xargs git … を見逃さないため）。
 * sub：サブコマンド、args：その後ろの語、configs：-c の値、dir：働く場所、
 * unknown：--git-dir・--work-tree があるか、移動を追えず、どこの設定で動くかを決められない
 */
export const gitCall = ({ words, dir = null, lost = false }) => {
  const at = words.findIndex((w) => nameOf(w) === "git");
  if (at < 0) return null;
  const call = { sub: undefined, args: [], configs: [], dir, unknown: lost };
  let i = at + 1;
  while ((words[i] ?? "").startsWith("-")) {
    const option = words[i];
    const value = words[i + 1] ?? "";
    if (option === "-C" && value !== "") call.dir = joinPlace(call.dir, value);
    if (option === "-c") call.configs.push(value);
    if (/^--(git-dir|work-tree)(=|$)/.test(option)) call.unknown = true;
    i += GIT_VALUES.includes(option) ? 2 : 1;
  }
  call.sub = words[i];
  call.args = words.slice(i + 1);
  return call;
};
