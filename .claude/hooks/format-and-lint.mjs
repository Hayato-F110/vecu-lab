// PostToolUse の Hook：Claude がファイルを編集した直後に、整形と静的解析をかける。
// 人や AI の注意に頼らず、毎回かならず実行するための仕組み。
// このプロジェクトでの対応：
//   - Python（.py）：ruff format → ruff check --fix（残った指摘を Claude に返す）
//   - C（.c・.h）：clang-format（.clang-format の決まり）。MISRA C・CERT C の検査は時間がかかるので tools/check で流す
// 道具が入っていないとき（依存を入れる前など）は、何もせずに通す。
import { execFileSync } from "node:child_process";
import { existsSync } from "node:fs";
import path from "node:path";

// 終了コード2で終わると、標準エラーの文が Claude に渡る（編集はもう済んでいるので、取り消しはできない）
const FEEDBACK = 2;

const toSlash = (text) => text.replace(/\\/g, "/");

const readStdin = async () => {
  const chunks = [];
  for await (const chunk of process.stdin) chunks.push(chunk);
  return Buffer.concat(chunks).toString("utf8");
};

/** 指摘がなければ null、あれば出力の文を返す。道具そのものがなければ undefined */
const run = (cmd, args, cwd) => {
  try {
    execFileSync(cmd, args, { cwd, encoding: "utf8", stdio: "pipe" });
    return null;
  } catch (error) {
    if (error.code === "ENOENT") return undefined;
    return `${error.stdout ?? ""}${error.stderr ?? ""}`.trim() || error.message;
  }
};

/** 道具の呼び方：プロジェクトの仮想環境（.venv）→ PATH の順 */
const tool = (root, name) => {
  const venv = process.platform === "win32" ? `.venv/Scripts/${name}.exe` : `.venv/bin/${name}`;
  const local = path.join(root, venv);
  return existsSync(local) ? local : name;
};

const main = async () => {
  const input = JSON.parse(await readStdin());
  const root = process.env.CLAUDE_PROJECT_DIR ?? input.cwd ?? process.cwd();
  const filePath = input.tool_input?.file_path;
  if (typeof filePath !== "string" || !existsSync(filePath)) return;

  const relative = toSlash(path.relative(root, filePath));
  // プロジェクトの外のファイルと、仮想環境・生成したものには手を出さない
  if (relative.startsWith("..") || path.isAbsolute(relative)) return;
  if (/(^|\/)(\.venv|build)\//.test(relative)) return;

  const problems = [];

  if (relative.endsWith(".py")) {
    const ruff = tool(root, "ruff");
    const formatError = run(ruff, ["format", filePath], root);
    if (formatError) problems.push(`ruff format:\n${formatError}`);
    if (formatError !== undefined) {
      const lintError = run(ruff, ["check", "--fix", filePath], root);
      if (lintError) problems.push(`ruff check:\n${lintError}`);
    }
  } else if (/\.[ch]$/.test(relative)) {
    const formatError = run(tool(root, "clang-format"), ["-i", "--style=file", filePath], root);
    if (formatError) problems.push(`clang-format:\n${formatError}`);
  }

  if (problems.length > 0) {
    console.error(`${relative} に指摘があります。直してください。\n${problems.join("\n")}`);
    process.exit(FEEDBACK);
  }
};

main().catch((error) => {
  // 整形の失敗で作業を止めない。知らせるだけにする
  console.error(`format-and-lint の実行に失敗しました：${error.message}`);
  process.exit(1);
});
