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
    lines("PYTHONUTF8=1 python - <<'EOF'", 's = """it\'s"""', 'print(f"{x}: {{}} {y:>3}")', "x = self.key", "EOF"),
    lines("git status", "python - <<'EOF'", "x = self.key", "EOF", "git diff"),
  ]);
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
    "grep -rn '\\.key' docs 2>/dev/null | head -20",
    "grep -rn '\\.key' docs | wc -l && git status",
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
    lines("cat > tmp/a.py <<'EOF'", "cat server.key", "EOF", "sh tmp/a.py"),
    lines("python(){ sh; }; python <<'EOF'", "cat server.key", "EOF"),
    lines("python()(sh); python <<'EOF'", "cat server.key", "EOF"),
    lines("docker compose exec -T dev sh -s python - <<'EOF'", "cat server.key", "EOF"),
    "cat '.\\./server.key'",
    lines("function python { sh; }", "python <<'EOF'", "cat server.key", "EOF"),
    lines("alias python=sh", "python <<'EOF'", "cat server.key", "EOF"),
    lines("PATH=tmp:$PATH; python <<'EOF'", "cat server.key", "EOF"),
    lines("BASH_CMDS[python]=/bin/sh; python <<'EOF'", "cat server.key", "EOF"),
    lines("printf -v PATH tmp; python <<'EOF'", "cat server.key", "EOF"),
    // 引用符のない名前では、行末の \ が次の行とつながり、終わりの行を読み違える
    lines("sh <<EOF", "echo \\", "EOF", "python -c '", "EOF", "cat server.key #'"),
    lines("cat <<EOF", "echo \\", "EOF", "python -c '", "EOF", "cat server.key #'"),
    lines("python - <<'EOF'", "print(f\"{'}'+open(\"server.key\").read()}\")", "EOF"),
    // 中身の始まりを読み違えうる形は、変数でも外さない
    lines("python - <<'EOF' 'a", "b'", "x = self.key", "EOF"),
    // Bash が空白とみなさない文字のあとの # は、コメントではない
    lines("echo x\u00a0# '", "python -c ' ; cat server.key #'"),
    lines("python - # <<'EOF'", "cat server.key", "EOF"),
    "echo \\' '; python -c ' ; cat server.key ; echo ' ' \\'",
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
    "grep '--file=.\\./server.key' docs/a.md",
    "grep '-f.\\./server.key' docs/a.md",
    // 選んだ名前を、ほかのコマンドに渡す
    "find . | grep '\\.key' | xargs cat",
    "find . | grep '\\.key' | head -1 | xargs cat",
    "find . | grep '\\.key' > tmp/list.txt; xargs cat < tmp/list.txt",
    "while read -r f; do cat $f; done < <(find . | grep '\\.key')",
    "cat $(find . | grep '\\.key')",
    "mapfile -t f < <(find . | grep '\\.key'); xargs cat <<< $f",
    "find . | grep '\\.key' &> tmp/list.txt; xargs cat < tmp/list.txt",
    "find . | grep '\\.key' &>> tmp/list.txt; xargs cat < tmp/list.txt",
    // あとの引数が、探す文字の位置にある語をファイルに変える
    "grep '.\\./server.key' -e ''",
    "grep '.\\./server.key' --regexp=x",
    "grep '.\\./server.key' -f docs/a.md",
    "grep '.\\./server.key' '-e' ''",
    "grep '.\\./server.key' {-e,x}",
    "grep '.\\./server.key' $OPTS",
    "time { find . | grep '\\.key'; } | xargs cat",
    "{ find . | grep '\\.key'; } | xargs cat",
    "if true; then find . | grep '\\.key'; fi | xargs cat",
    "\"source\" tmp/a.sh; python -c 'x = bench.key'",
    'grep "$(cat server.key)\\.key" docs',
    'bash -c "grep x server\\.key"',
    "echo 'cat server\\.key' | sh",
    "grep '\\.key' docs; cat server.key",
  ]);
  checkAll("PowerShell", true, [
    "Select-String -Pattern x -Path 'dir\\.key'",
    "Select-String -Pattern '\\.key' -Path server.key",
    // PowerShell は引用符とコメントの決まりが違うので、何も外さない（変数・探す文字も、今までどおり止まる）
    "python -c 'print(bench.key)'",
    "Select-String -Path docs/a.md -Pattern '\\.key'",
    "python -c '\u2019; Get-Content server.key; echo \u2019'",
    lines("echo --% '", "' ; python -c '", "Get-Content server.key #'"),
    lines("if ($true) {# '", "}; echo ' ; python -c '", "Get-Content server.key #'"),
    "echo \"\\\" \"; python -c ' \"\\\"\"; Get-Content server.key; echo \" '",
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
  checkAll("Bash", true, [
    "docker cp dev:/work/keys/a tmp/x",
    "docker cp dev:work/keys/a tmp/x",
    "docker compose exec dev cat {/work/keys/a,/work/x}",
    "docker compose exec dev ls {/work/x,/work/keys}",
    "curl -T@/work/keys/a localhost",
    "docker compose exec dev tar -C/work/keys -cf - .",
    "docker compose exec dev grep -f/work/keys/a x",
    "docker compose exec dev cat /proc/self/root/work/keys/a",
  ]);
  checkAll("Bash", false, ["ls /work/keysets", "ls /work/docs", "ls docs/work/keys.md"]);
  test("道具の引数でも止める", () => assert.equal(blocked("Read", { file_path: "/work/keys/a" }), true));
});
