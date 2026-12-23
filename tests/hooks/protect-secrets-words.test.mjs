// protect-secrets が、鍵のファイル名と、ファイルに触れない文字（Python の変数・検索の文字）を見分けるかを確かめる。
// 見分けられない形は、止める側に倒れることも確かめる。
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

const HOOK = fileURLToPath(new URL("../../.claude/hooks/protect-secrets.mjs", import.meta.url));
const ROOT = fileURLToPath(new URL("../..", import.meta.url));

// 本物と同じ呼び方（標準入力に JSON）で Hook を動かし、止めたかを返す
const blocked = (toolName, toolInput) => {
  const result = spawnSync(process.execPath, [HOOK], {
    input: JSON.stringify({ tool_name: toolName, tool_input: toolInput, cwd: ROOT }),
    env: { ...process.env, CLAUDE_PROJECT_DIR: ROOT },
    encoding: "utf8",
  });
  assert.ok(result.status === 0 || /^ブロックしました/.test(result.stderr), result.stderr);
  return result.status === 2;
};
const lines = (...text) => text.join("\n");

const checkAll = (toolName, expected, commands) => {
  for (const command of commands)
    test(`${expected ? "止める" : "通す"}（${toolName}）：${command.replaceAll("\n", "⏎")}`, () =>
      assert.equal(blocked(toolName, { command }), expected));
};

describe("Python のコードの変数は通す", () => {
  checkAll("Bash", false, [
    "python -c 'print(bench.key)'",
    'python -c "print(self.key)"',
    'uv run python -c "import secrets; print(len(secrets.token_bytes(16)))"',
    lines("python - <<'EOF'", "import secrets", "x = bench.key", "y = self.items[0].key", "EOF"),
    lines("uv run python - a b <<'EOF'", "# don't stop here", "x = self.key", "EOF"),
    lines("docker compose run --rm -T dev python - <<'EOF'", "x = bench.key", "EOF"),
    lines("cat > tmp/a.py <<'EOF'", "x = self.key", "EOF"),
    lines("cat <<'EOF' > tmp/a.py", 's = """it\'s"""', "x = self.key", "EOF"),
    lines("git status", "python - <<'EOF'", "x = self.key", "EOF", "git diff"),
  ]);
  checkAll("PowerShell", false, ["python -c 'print(bench.key)'"]);
});

describe("grep などの、探す文字は通す", () => {
  checkAll("Bash", false, [
    "grep -rn '\\.key' docs",
    'grep -rn "\\.key$" docs',
    "grep -rnE '\\.pem|\\.key' docs",
    "grep -A 3 '\\.key' docs/a.md",
    "grep -rn -e '\\.key' docs",
    "git grep -n '\\.key' -- docs",
    "rg --hidden '\\.key' docs",
    "git ls-files | grep '\\.key$'",
  ]);
  checkAll("PowerShell", false, [
    "Select-String -Path docs/a.md -Pattern '\\.key'",
    "git ls-files | Select-String -Pattern '\\.key$'",
  ]);
});

describe("鍵のファイルに触るコマンドは、今までどおり止める", () => {
  checkAll("Bash", true, [
    "cat server.key",
    "cat server\\.key",
    "cat 'server.key'",
    "cat keys/a.key",
    "cp server.key tmp/x",
    "echo x > tmp/new-file.key",
    "openssl genrsa -out tmp/new-file.key 2048",
    "cat .env",
    "cat secrets/db.txt",
  ]);
  checkAll("PowerShell", true, ["Get-Content server.key", "Set-Content -Path tmp/new-file.key -Value x"]);
});

describe("変数や検索に見せかけても、止める", () => {
  checkAll("Bash", true, [
    // Python の文字列の中は、ファイルの名前になりうる
    "python -c 'print(open(\"server.key\").read())'",
    "python -c \"print(open('server.key').read())\"",
    lines("python - <<'EOF'", "x = self.key", 'open("server.key")', "EOF"),
    lines("python - <<'EOF'", "# don't", "os.system('cat server.key now')", "EOF"),
    lines("python - <<'EOF'", 's = """it\'s"""', "os.system('cat server.key now')", "EOF"),
    lines("python - <<'EOF'", 'os.system(""" " ; cat server.key """)', "EOF"),
    lines("python - <<'EOF'", "x = 'a", "y = 'server.key'", "EOF"),
    lines("python - <<'EOF'", "os.system('echo \\' ; cat server.key ; echo ')", "EOF"),
    lines("python - <<'EOF'", 'f"{open("server.key")}"', "EOF"),
    "python -c 'open('\\''server.key'\\'')'",
    // シェルが先に展開するもの
    lines("python - <<EOF", "x = $(cat server.key)", "EOF"),
    'python -c "x = $(cat server.key)"',
    'python -c "x = `cat server.key`"',
    // 中身がシェルで動く
    lines("bash <<'EOF'", "cat server.key", "EOF"),
    lines("sh -s python - <<'EOF'", "cat server.key", "EOF"),
    lines("python script.py <<'EOF'", "cat server.key", "EOF"),
    lines("cat <<'EOF' | sh", "cat server.key", "EOF"),
    lines("cat > tmp/a.sh <<'EOF'", "cat server.key", "EOF"),
    'bash -c "python -c print; cat server.key"',
    lines("cat > tmp/a.py > /dev/stdout <<'EOF' | sh", "cat server.key", "EOF"),
    lines("python - # <<'EOF'", "cat server.key", "EOF"),
    "echo \\' '; python -c ' ; cat server.key ; echo ' '",
    // ヒアドキュメントの外
    lines("python - <<'EOF'", "x = self.key", "EOF", "cat server.key"),
    lines("python - <<'EOF' < server.key", "x = self.key", "EOF"),
    "python -c 'print(1)' server.key",
    "echo \"python - <<'EOF'\"; cat server.key",
    lines("# python - <<'EOF'", "cat server.key"),
    // 検索の道具でも、探す場所・ファイルの指定は止める
    "grep x server.key",
    "grep '\\.key' server.key",
    "grep -f 'dir\\.key' docs/a.md",
    "grep -rnf 'dir\\.key' docs/a.md",
    "grep --file 'dir\\.key' docs/a.md",
    "grep x 'dir\\.key'",
    "grep -f -e 'dir\\.key' docs/a.md",
    "grep -rn 'server.key' docs",
    'grep "$(cat server.key)\\.key" docs',
    'bash -c "grep x server\\.key"',
    "echo 'cat server\\.key' | sh",
    "grep '\\.key' docs; cat server.key",
  ]);
  checkAll("PowerShell", true, [
    "Select-String -Pattern x -Path 'dir\\.key'",
    "Select-String -Pattern '\\.key' -Path server.key",
    'python -c "print(1)"; Get-Content server.key',
    // PowerShell では \ が文字を逃がさないので、ここで引用符が閉じる
    'echo "a\\"; Get-Content server.key; echo "b"',
    "echo \"\\\" \"; python -c ' \"\\\"\"; Get-Content server.key; echo \" '",
    // PowerShell は、曲がった引用符も引用符として読む
    'Select-String -Pattern "\\.key\u201d server.key "',
  ]);
});

describe("コンテナの中の鍵のフォルダ（/work/keys）は、名前を問わず止める", () => {
  const targets = [
    "/work/keys/key*",
    "/work/keys/key*.*",
    "/work/keys/k*.bin",
    "/work/keys/key_{ecu_a,ecu_b}_1.bin",
    "/work/keys/*",
    "/work/keys",
    "/work/keys/",
    "//work/keys/a",
    "/work/./keys/a",
    "/WORK/KEYS/a",
  ];
  checkAll("Bash", true, targets.map((t) => `docker compose exec dev cat ${t}`));
  checkAll("Bash", true, ["docker compose exec dev sh -c 'cd /work/keys && cat k*'"]);
  checkAll("Bash", true, ["docker cp dev:/work/keys/a tmp/x"]);
  checkAll("Bash", false, ["ls /work/keysets", "ls /work/docs", "ls docs/work/keys.md"]);
  test("道具の引数でも止める", () => assert.equal(blocked("Read", { file_path: "/work/keys/a" }), true));
});
