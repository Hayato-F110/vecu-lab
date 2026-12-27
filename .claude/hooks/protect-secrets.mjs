// PreToolUse の Hook：秘密情報へのアクセスと、秘密情報の書き込みを、ツールの実行前に止める。
// 1) パス：.env・鍵・~/.ssh・~/.aws・secrets/ を読む・書く・コマンドで触る操作を止める
//    上のフォルダごと、まとめて写す・固める操作も止める
// 2) 内容：Write・Edit・MultiEdit で書き込む文字列と、コマンドの文に、APIキーやトークンらしい文字列があれば止める
// 文字列での判定は完全ではない（変数で組み立てたパスは見抜けない）。permissions の deny と併用する。
// コマンドの文は、1語ずつ場所とみなす。ファイルに触れないと構文から言える部分（Python のコードの変数、
// grep などの探す文字）だけは、先に inert-text.mjs で外す。
// 見分けられずに残る場合：
// - 誤って止める：PowerShell の全部、Python の文字列・コメント・f 文字列の中の「名前.拡張子」の形、
//   Python 以外のコード（node -e、jq）、コミットの文などの文章、かっこ・知らないコマンドなどのあとにあるもの。
//   grep の探す文字のうち、引用符がない・バックスラッシュがない・知らない引数のあと・結果をほかのコマンドに渡すもの
// - 見逃す：コンテナの中の鍵のフォルダを、上のフォルダごと写す・* や波かっこでフォルダの名前を選ぶ・
//   変数で組み立てる・コンテナの中で相対の場所を使う形
// Terraform を使うプロジェクト向けに止めるもの：Terraform の状態ファイル（*.tfstate）と変数のファイル（*.tfvars）、
// infra フォルダをまとめて写す・固める操作。このリポジトリに infra はない（流用したときのために残す）。
// ただし、根などの親のフォルダごと写す操作は、鍵のフォルダ（keys/）も写るので、ここでも止まる。
import { existsSync } from "node:fs";
import { homedir } from "node:os";
import path from "node:path";

import { readStdin } from "./hook-io.mjs";
import { withoutInertText } from "./inert-text.mjs";

// 終了コード2で終わると、Claude Code はツールの実行を止め、標準エラーの文を Claude に渡す
const BLOCK = 2;

const toSlash = (text) => text.replace(/\\/g, "/");

// 守る対象のパスなら理由を返し、そうでなければ null を返す
export const findPathReason = (pathLike, cwd, root) => {
  const expanded = toSlash(pathLike).replace(/^~(?=\/|$)/, toSlash(homedir()));
  // Windows はファイル名の大文字と小文字を区別しないので、小文字にそろえて比べる
  const absolute = toSlash(path.resolve(cwd, expanded)).toLowerCase();
  const segments = absolute.split("/");
  const base = segments.at(-1) ?? "";

  // 先頭にドットのない env.example は、設定の見本の名前なので通す
  if (base === ".env" || base.startsWith(".env.")) return "環境変数のファイル（.env）";
  if (/\.(pem|key|p12|pfx)$/.test(base)) return "鍵のファイル";
  // Terraform の状態ファイルには、RDS のパスワードなどが平文で入る。tfvars には変数の値（秘密を含みうる）が入る
  if (/\.tfstate(\.backup)?$/.test(base) || base.endsWith(".tfvars") || base.endsWith(".tfvars.json"))
    return "Terraform の状態・変数のファイル";
  if (/^id_(rsa|ed25519)/.test(base)) return "SSHの鍵";
  // ECU の暗号の鍵（key_<ECU の名前>_<番号>.bin と、書きかけの .new。ECU の名前がない形・* でまとめて選ぶ形も）。コンテナの中の場所（/work/keys/…）や、cd したあとの名前だけでも止める
  if (/^key[_*?[][\w*?[\]]*\.(bin|new)$/.test(base)) return "ECU の鍵のファイル";
  // 拡張子まで * で選ぶ形（key_*、key_ecu_a_1.*、key_*.b*）
  if (/^key_\w*[*?[][\w*?[\]]*$/.test(base) || /^key_[\w*?[\]]*\.\w*[*?[][\w*?[\]]*$/.test(base))
    return "ECU の鍵のファイル";
  // コンテナの中の鍵のフォルダ（「dev:/work/keys/…」「-C/work/keys」も）。中のファイルは、名前を問わず止める
  if (/(^|[^\w.-])work\/keys($|[^\w.-])/.test(path.posix.normalize(expanded).toLowerCase())) return "鍵のフォルダ（/work/keys）";
  if (segments.includes(".ssh") || segments.includes(".aws")) return "SSH・AWSの認証情報";

  const relative = toSlash(path.relative(root, path.resolve(cwd, expanded))).toLowerCase();
  if (/^secrets(\/|$)/.test(relative)) return "秘密情報のフォルダ";
  // 「keys」だけの語は、YAML の項目の名前などと区別できないので通す（まとめて写すのは findCopyReason が止める）
  if (/^keys(\/|$)/.test(relative) && !/^keys$/i.test(pathLike)) return "鍵のフォルダ（keys/）";
  return null;
};

// --- infra と、その親のフォルダをまとめて写す・固めるコマンド ---
// `cp -r infra tmp/…` では terraform.tfstate（RDS のパスワードが平文で入る）も写る。
// tfstate の名前がコマンドに出ないので、上の findPathReason では止まらない。
// 写す元が infra の下で、フォルダ・* だけのワイルドカード・.terraform の中なら止める。
// 名前・拡張子で選んで写す（main.tf、*.tf）のは通す。
// 一覧を出すコマンド（ls・find・Get-ChildItem）で infra のフォルダを選び、パイプや find -exec で
// 写すコマンドに渡すのも止める。
// 限界：変数で組み立てたパス、cd で infra に入ってから相対のパスで写す（`cd infra && cp -r classic …`）、
// 空白を含むパスを引用符でくくったもの（空白で分けて読む）などは見抜けない。

// 写すコマンド（最後の引数が写す先）と、固めるコマンド（引数はどれも写す元になりうる）
const COPY_VERBS = new Set(["cp", "copy-item", "copy", "cpi", "xcopy", "rsync", "scp"]);
const ARCHIVE_VERBS = new Set(["tar", "zip", "7z", "compress-archive"]);

// PowerShell の引数は、ほかと区別できる長さまで省略できる（-Destin・-LiteralP）。
// 省略の最短は、同じ頭の引数（-Debug・-PassThru・-Force）と区別できる長さにする
const PS_VERBS = new Set(["copy-item", "copy", "cpi", "compress-archive"]);
const psMatches = (name, full, min) => name.length >= min && full.startsWith(name);
const isPsSource = (name) =>
  psMatches(name, "-path", 4) || psMatches(name, "-literalpath", 3) || name === "-lp" || name === "-pspath";
const isPsDest = (name) => psMatches(name, "-destinationpath", 4);
const isPsValue = (name) =>
  ["-include", "-exclude", "-filter", "-credential", "-fromsession", "-tosession"].some((f) =>
    psMatches(name, f, 4),
  );
// 写す先を指す引数の名前（PowerShell 以外）
const DEST_FLAGS = new Set(["-t", "--target-directory"]);
// 値を取るが、写す元でも写す先でもない引数
// （cp -f・-s・-x は値を取らないので入れない。入れると次の引数を読み飛ばし、写す元を見逃す）
const VALUE_FLAGS = new Set(["--suffix"]);
// robocopy で、次の「/」の引数まで値が続く、除く名前の引数
const ROBOCOPY_LIST_FLAGS = new Set(["/xf", "/xd"]);

const stripQuotes = (token) => token.replace(/^["'`]+|["'`]+$/g, "");

// 写す元に infra が入る親のフォルダ（リポジトリの根、.claude、作業場所の置き場・作業場所）か。
// 例：`cp -r . tmp/x`・`tar -czf x.tgz .`・`cp -r .claude/worktrees/<名前> tmp/x`
const containsInfra = (absolute, root) => {
  const rel = toSlash(path.relative(root, absolute)).toLowerCase();
  if (rel === "" || rel === ".claude" || /^\.claude\/worktrees(\/[^/]+)?$/.test(rel)) return true;
  // 根より上（作業場所から見た元のリポジトリ、..）
  if (rel.split("/").every((s) => s === "..")) return true;
  // 隣の作業場所など、すぐ下に infra があるフォルダ
  return existsSync(path.join(absolute, "infra"));
};

// infra の下の、まとめて写すと危ない元か
const riskySource = (arg, cwd, root) => {
  const expanded = toSlash(arg).replace(/^~(?=\/|$)/, toSlash(homedir()));
  const absolute = path.resolve(cwd, expanded);
  const base0 = toSlash(absolute).split("/").at(-1) ?? "";
  // ワイルドカードで名前を選んでいない（* など）なら、そのフォルダを写すのと同じ
  const globParent = /[*?[]/.test(base0) && !/\.[a-z0-9_-]+$/i.test(base0) ? path.dirname(absolute) : null;
  if (containsInfra(absolute, root) || (globParent !== null && containsInfra(globParent, root))) return true;
  const segments = toSlash(absolute).toLowerCase().split("/");
  // tests/infra はテストの置き場の名前なので、状態ファイルはない
  const at = segments.findIndex((s, k) => s === "infra" && segments[k - 1] !== "tests");
  if (at === -1) return false;
  const below = segments.slice(at + 1);
  if (below.some((s) => s === ".terraform" || s.startsWith("terraform.tfstate"))) return true;
  const base = segments.at(-1) ?? "";
  const ext = /\.([a-z0-9_-]+)$/.exec(base)?.[1];
  // 拡張子がない＝フォルダ（infra 自体を含む）。*.* や * も拡張子で選んでいない
  if (ext === undefined) return true;
  return ext.startsWith("tfstate") || ext === "backup";
};

const isFlag = (token, verb) =>
  token.startsWith("-") || ((verb === "xcopy" || verb === "robocopy") && /^\/[a-z]+(:\S*)?$/i.test(token));

// C:\Windows\System32\robocopy.exe のように Windows のパスで書いたコマンド名も読む
const baseName = (token) =>
  toSlash(token ?? "").replace(/^.*\//, "").replace(/\.exe$/i, "").toLowerCase();
// 前に付けてもコマンドの中身が変わらない語（env cp …・nohup cp … など）
const WRAPPERS = new Set(["sudo", "env", "command", "builtin", "nohup", "time", "exec"]);

// 前置き・VAR=値・前置きの引数を飛ばして、コマンド名の位置を返す
const verbIndex = (tokens) => {
  let i = 0;
  let afterWrapper = false;
  while (i < tokens.length) {
    const t = tokens[i];
    if (/^\w+=/.test(t) || WRAPPERS.has(baseName(t)) || (afterWrapper && t.startsWith("-"))) {
      afterWrapper = afterWrapper || WRAPPERS.has(baseName(t));
      i++;
      continue;
    }
    break;
  }
  return i;
};

const ALL_COPY_VERBS = new Set([...COPY_VERBS, ...ARCHIVE_VERBS, "robocopy"]);
const LIST_VERBS = new Set(["ls", "dir", "find", "get-childitem", "gci", "get-item", "gi"]);
// 名前を拡張子で選んでいるか（*.tf・main.tf。状態ファイルの拡張子は選んだことにしない）
const selectsByExt = (pattern) => {
  const ext = /\.([a-z0-9_-]+)$/i.exec(stripQuotes(pattern))?.[1]?.toLowerCase();
  return ext !== undefined && !ext.startsWith("tfstate") && ext !== "backup";
};

const isNameFilter = (name) => ["-name", "-iname", "-include"].includes(name) || psMatches(name, "-filter", 4);
const isPathFlag = (name) => psMatches(name, "-path", 4) || psMatches(name, "-literalpath", 3);
const LIST_VALUE_FLAGS = new Set(["-type", "-maxdepth", "-mindepth", "-depth", "-exclude"]);

/** 一覧を出すコマンドの引数から、一覧にする場所を取り出す。名前を拡張子で選んでいれば null */
const listedPaths = (args, isFind) => {
  const paths = [];
  let findPaths = isFind;
  for (let j = 0; j < args.length; j++) {
    const t = args[j];
    const name = t.toLowerCase().split(/[=:]/)[0];
    if (isFind && (t === "-exec" || t === "-execdir")) break;
    if (t.startsWith("-")) findPaths = false;
    if (isNameFilter(name)) {
      if (selectsByExt(args[++j] ?? "")) return null;
    } else if (isPathFlag(name)) paths.push(args[++j] ?? "");
    else if (LIST_VALUE_FLAGS.has(name)) j++;
    // find の探す場所は、コマンド名のすぐ後に並ぶ
    else if (!t.startsWith("-") && (!isFind || findPaths)) paths.push(t);
  }
  return paths.length === 0 ? ["."] : paths;
};

// 一覧を出すコマンドで、infra のフォルダをまとめて選んでいれば、その元を返す
const listedRiskySource = (tokens, cwd, root) => {
  const i = verbIndex(tokens);
  const verb = baseName(tokens[i]);
  if (!LIST_VERBS.has(verb)) return null;
  const paths = listedPaths(tokens.slice(i + 1), verb === "find") ?? [];
  return paths.find((p) => p !== "" && riskySource(p, cwd, root)) ?? null;
};

// find … -exec cp {} … ;：-exec のあとのコマンドが写すコマンドか
const execCopies = (tokens) => {
  const at = tokens.findIndex((t) => t === "-exec" || t === "-execdir");
  return at !== -1 && ALL_COPY_VERBS.has(baseName(tokens[at + 1]));
};

/** 引数を、名前と、くっついた値（-Path:infra・--target-directory=x）に分ける */
const splitFlag = (token, isPs) => {
  const at = token.search(isPs ? /[=:]/ : /=/);
  return {
    name: (at === -1 ? token : token.slice(0, at)).toLowerCase(),
    inline: at === -1 ? undefined : token.slice(at + 1),
  };
};

// 引数の役割：写す先（dest）・写す元（source）・そのほかの値（value）・値を取らない（なし）
const flagRole = (token, name, verb) => {
  if (PS_VERBS.has(verb)) {
    if (isPsDest(name)) return "dest";
    if (isPsSource(name)) return "source";
    return isPsValue(name) || VALUE_FLAGS.has(name) ? "value" : null;
  }
  // cp -rt 先 元：t を含む短い引数のまとまりも、次の引数が写す先
  if (DEST_FLAGS.has(name) || (verb === "cp" && /^-[a-z]*t[a-z]*$/.test(token))) return "dest";
  // tar -C 元のフォルダ：固めるときは、そのフォルダの中を写す元とみなす
  if (verb === "tar" && token === "-C") return "source";
  // tar -czf の f は、次の引数が固めたファイルの名前
  return VALUE_FLAGS.has(name) || (verb === "tar" && /^-[a-z]*f$/.test(name)) ? "value" : null;
};

/** 写すコマンドの引数を、名前で指した写す元（sources）と、名前のない引数（positional）に分ける */
const readCopyArgs = (tokens, verb) => {
  const isPs = PS_VERBS.has(verb);
  const found = { sources: [], positional: [], destByFlag: false };
  let robocopyList = false;
  for (let j = 0; j < tokens.length; j++) {
    const token = tokens[j];
    if (!isFlag(token, verb)) {
      // robocopy /XF a b /XD c：除く名前は、写す元の選び方ではない
      if (!robocopyList) found.positional.push(token);
      continue;
    }
    robocopyList = verb === "robocopy" && ROBOCOPY_LIST_FLAGS.has(token.toLowerCase());
    const { name, inline } = splitFlag(token, isPs);
    const role = flagRole(token, name, verb);
    if (role === null) continue;
    const value = inline !== undefined ? inline : tokens[++j];
    if (role === "dest") found.destByFlag = true;
    if (role === "source" && value !== undefined) found.sources.push(value);
  }
  return found;
};

// 1つのコマンド（; や && で区切った1つ）から、写す元の引数を取り出す
const copySources = (tokens) => {
  const i = verbIndex(tokens);
  const verb = baseName(tokens[i]);
  if (!ALL_COPY_VERBS.has(verb)) return [];
  const args = tokens.slice(i + 1);
  const { sources, positional, destByFlag } = readCopyArgs(args, verb);
  // tar の展開（-x・--extract）では、-C は戻す先になる
  const tarExtract = verb === "tar" && args.some((t) => /^-[a-zA-Z]*x/.test(t) || t === "--extract");
  if (tarExtract) return positional;
  if (verb === "robocopy") {
    // robocopy 元 先 [ファイルの名前…]：名前で選んでいれば、その名前を調べる
    const [source, , ...patterns] = positional;
    if (source === undefined) return sources;
    return [...sources, ...(patterns.length === 0 ? [source] : patterns.map((p) => `${source}/${p}`))];
  }
  if (verb === "zip") return [...sources, ...positional.slice(1)];
  if (COPY_VERBS.has(verb) && !destByFlag) return [...sources, ...positional.slice(0, -1)];
  return [...sources, ...positional];
};

const copyMessage = (source) =>
  `秘密情報を含みうるフォルダをまとめて写す・固める（鍵のフォルダ keys/ や、infra の terraform.tfstate が一緒に写る。対象：${source}）。写すなら、ファイルを名前か拡張子で選んでください`;

// 2>/dev/null・2>&1・> log.txt（行き先の指定）は引数ではない。2>&1 の & で区切らないよう、先に除く
const REDIRECT = /(^|\s)\d*(?:>>?|<)(?:&\d+|\s*[^\s|;&]+)/g;
const toTokens = (segment) => segment.trim().split(/\s+/).filter(Boolean).map(stripQuotes);

export const findCopyReason = (command, cwd, root = cwd) => {
  const text = String(command).replace(REDIRECT, " ");
  for (const part of text.split(/&&|\|\||[;&\n]/)) {
    const pipeline = part.split("|").map(toTokens);
    for (const [k, tokens] of pipeline.entries()) {
      // PowerShell の「a,b」は2つの元
      for (const source of copySources(tokens).flatMap((s) => s.split(","))) {
        if (toSlash(path.relative(root, path.resolve(cwd, toSlash(source)))).toLowerCase() === "keys")
          return `鍵のフォルダ（keys/）をまとめて写す・固める操作は、しない決まりです（対象：${source}）`;
        if (source !== "" && riskySource(source, cwd, root)) return copyMessage(source);
      }
      // ls・find・Get-ChildItem で infra をまとめて選び、find -exec やパイプの後ろで写す
      const listed = listedRiskySource(tokens, cwd, root);
      const copiesLater = pipeline.slice(k + 1).some((later) => later.some((t) => ALL_COPY_VERBS.has(baseName(t))));
      if (listed !== null && (execCopies(tokens) || copiesLater)) return copyMessage(listed);
    }
  }
  return null;
};

// 書き込む内容に含まれる、秘密情報らしい文字列のパターン
const SECRET_PATTERNS = [
  [/AKIA[0-9A-Z]{16}/, "AWS のアクセスキー"],
  [/\bgh[pousr]_[A-Za-z0-9]{36,}\b/, "GitHub のトークン"],
  [/\bgithub_pat_[A-Za-z0-9_]{40,}\b/, "GitHub のトークン"],
  [/\bsk-ant-[A-Za-z0-9_-]{20,}/, "Anthropic の APIキー"],
  [/\bsk-[A-Za-z0-9]{32,}\b/, "APIキー"],
  [/\bAIza[0-9A-Za-z_-]{35}\b/, "Google の APIキー"],
  [/\bxox[baprs]-[A-Za-z0-9-]{10,}/, "Slack のトークン"],
  [/\bATATT[A-Za-z0-9_=-]{20,}/, "Atlassian の APIトークン"],
  [/-----BEGIN [A-Z ]*PRIVATE KEY-----/, "秘密鍵"],
];

export const findSecretInText = (text) => {
  for (const [pattern, label] of SECRET_PATTERNS) {
    if (pattern.test(text)) return label;
  }
  return null;
};

// ツールごとに、パスとして調べる文字列を取り出す
const collectPathCandidates = (toolName, toolInput) => {
  if (toolName === "Bash" || toolName === "PowerShell") {
    // 引用符や区切り記号で分け、1語ずつパスとして調べる
    const command = String(toolInput.command ?? "");
    return (toolName === "Bash" ? withoutInertText(command) : command).split(/[\s"'`;|&()<>=,]+/);
  }
  // Grep の pattern は探す文字列なので調べない（「.env」という語を文書から探すのは問題ない）
  const keys = toolName === "Grep" ? ["path", "glob"] : ["file_path", "path", "pattern"];
  // 道具の引数は必ず場所なので、「keys」だけでもフォルダとみなす
  return keys
    .map((key) => toolInput[key])
    .filter((value) => typeof value === "string")
    .map((value) => (/^keys$/i.test(value) ? `./${value}` : value));
};

const collectWrittenText = (toolName, toolInput) => {
  if (toolName === "Write") return [toolInput.content];
  if (toolName === "Edit") return [toolInput.new_string];
  if (toolName === "MultiEdit") return (toolInput.edits ?? []).map((edit) => edit.new_string);
  if (toolName === "Bash" || toolName === "PowerShell") return [toolInput.command];
  return [];
};

const main = async () => {
  const input = JSON.parse(await readStdin());
  const cwd = input.cwd ?? process.cwd();
  const root = process.env.CLAUDE_PROJECT_DIR ?? cwd;
  const toolName = input.tool_name;
  const toolInput = input.tool_input ?? {};

  // 1. 読む・書く場所 → 2. コマンドでの写し → 3. 書く中身に秘密がないか、の順に見る。どれか1つで止める
  for (const candidate of collectPathCandidates(toolName, toolInput)) {
    if (candidate === "") continue;
    const reason = findPathReason(candidate, cwd, root);
    if (reason !== null) {
      console.error(
        `ブロックしました：${reason}には、Claudeからアクセスしない決まりです（対象：${candidate}）`,
      );
      process.exit(BLOCK);
    }
  }

  if (toolName === "Bash" || toolName === "PowerShell") {
    const reason = findCopyReason(toolInput.command ?? "", cwd, root);
    if (reason !== null) {
      console.error(`ブロックしました：${reason}`);
      process.exit(BLOCK);
    }
  }

  for (const text of collectWrittenText(toolName, toolInput)) {
    if (typeof text !== "string") continue;
    const label = findSecretInText(text);
    if (label !== null) {
      console.error(
        `ブロックしました：${label}らしい文字列が含まれています。秘密情報はファイルやコマンドに書かない決まりです。` +
          "本物なら、すぐに作り直す（ローテーション）ようオーナーに知らせてください。",
      );
      process.exit(BLOCK);
    }
  }
};

// テストから import されたときは実行しない
if (process.argv[1] && toSlash(process.argv[1]).endsWith("protect-secrets.mjs")) {
  main().catch((error) => {
    // 入力を読めないときは、安全側に倒して止める（fail-safe）
    console.error(`protect-secrets の実行に失敗したため、止めました：${error.message}`);
    process.exit(BLOCK);
  });
}
