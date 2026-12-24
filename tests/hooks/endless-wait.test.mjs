// Hook guard-long-foreground のテスト：上限のない待ちは、裏で流すときも止める（DTE-44）
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

const HOOK = fileURLToPath(new URL("../../.claude/hooks/guard-long-foreground.mjs", import.meta.url));
const run = (tool_name, command, run_in_background = true) => {
  const tool_input = { command, run_in_background, timeout: 600000 };
  const r = spawnSync(process.execPath, [HOOK], { input: JSON.stringify({ tool_name, tool_input }), encoding: "utf8" });
  return { status: r.status, stdout: r.stdout, stderr: r.stderr };
};
const stops = (tool, command) => assert.equal(run(tool, command).status, 2, `${tool}：${command}`);
const passes = (tool, command) =>
  assert.deepEqual(run(tool, command), { status: 0, stdout: "", stderr: "" }, `${tool}：${command}`);

describe("guard-long-foreground：裏で流す、上限のない待ちを止める", () => {
  test("2026-12-24 に約17分止まった、実際の形", () => {
    stops(
      "Bash",
      "D='C:/work/model'\ncd \"$D\"; until grep -qE '^壊し方|ERROR' log_run4.txt; do sleep 5; done; grep -vE '^OK' log_run4.txt\n" +
        "sleep 8\npython - <<'E'\np='a.m'\nE\n\"/c/MATLAB/bin/matlab.exe\" -batch \"build\" > \"$D/log_run5.txt\" 2>&1",
    );
  });

  test("Bash：終わりが決まっていないくり返し", () => {
    for (const command of [
      "until docker info; do sleep 3; done",
      "while true; do date; sleep 60; done",
      "while ! test -f a; do sleep 1; done; uv run pytest",
      "for ((;;)); do sleep 5; done",
      "for (( i = 0; ; i++ )); do sleep 5; done",
      // 数えていても、while・until は見分けない（for に書き直せる）
      'n=0; while [ $n -lt 9 ]; do n=$((n+1)); sleep 5; done',
      // 外側に終わりがなければ、内側の回数が決まっていても終わらない
      "while true; do for i in 1 2 3; do sleep 1; done; done",
      "for i in 1 2 3; do until test -f a; do sleep 1; done; done",
    ])
      stops("Bash", command);
  });

  test("引用の中で別のシェルに渡すくり返し", () => {
    for (const command of [
      "sh -c 'until test -f a; do sleep 2; done'",
      'bash -lc "while true; do sleep 2; done"',
      "docker compose run --rm dev sh -c 'until test -f a; do sleep 2; done'",
      "timeout 0 sh -c 'until test -f a; do sleep 2; done'", // 0 は、上限なしの意味
      "timeout 60 true; sh -c 'until test -f a; do sleep 2; done'", // 別の命令の上限
      "pwsh -Command 'while ($true) { Start-Sleep 5 }'",
    ])
      stops("Bash", command);
  });

  test("PowerShell：終わりが決まっていないくり返し", () => {
    for (const command of [
      "while (-not (Test-Path a)) { Start-Sleep 5 }",
      "do { Start-Sleep -Seconds 5 } until (Test-Path a)",
      "for (;;) { sleep 5 }",
      "for ($i = 0; ; $i++) { sleep 5 }",
      "while ($true) { foreach ($i in 1..3) { sleep 1 } }",
    ])
      stops("PowerShell", command);
  });

  test("上限のある待ちは通す", () => {
    for (const command of [
      "timeout 600 sh -c 'until test -f a; do sleep 5; done'; cat a",
      "timeout -k 5 10m bash -c 'while true; do sleep 5; done'",
      "timeout --signal=KILL 1.5h bash -c 'while true; do sleep 5; done'",
      "for i in $(seq 60); do test -f a && break; sleep 5; done",
      "for i in 1 2 3; do sleep 5; done",
      "for ((i = 0; i < 60; i++)); do test -f a && break; sleep 5; done",
    ])
      passes("Bash", command);
    for (const command of [
      "for ($i = 0; $i -lt 60; $i++) { if (Test-Path a) { break }; Start-Sleep 5 }",
      "foreach ($i in 1..60) { Start-Sleep 5 }",
      "1..60 | ForEach-Object { Start-Sleep 5 }",
    ])
      passes("PowerShell", command);
  });

  test("表の長い命令でも、裏へ回す前に、上限のない待ちを止める", () => {
    const wait = "sh -c 'until test -f a; do sleep 2; done'";
    const r = run("Bash", `docker compose run --rm dev ${wait}`, false);
    assert.equal(r.status, 2, r.stdout);
    assert.match(r.stderr, /終わりが決まっていない待ち/);
    // 上限があれば、今までどおり裏へ回す
    const limited = run("Bash", `docker compose run --rm dev timeout 600 ${wait}`, false);
    assert.equal(limited.status, 0, limited.stderr);
    assert.equal(JSON.parse(limited.stdout).hookSpecificOutput.updatedInput.run_in_background, true);
  });

  test("heredoc でシェルに渡す待ちは、そのシェルに timeout があるときだけ通す", () => {
    const body = "<<'EOF'\nuntil test -f a; do sleep 5; done\nEOF";
    passes("Bash", `timeout 600 bash ${body}`);
    passes("Bash", `cd b && timeout -k 5 10m bash -s ${body}\ncat a`);
    stops("Bash", `bash ${body}`);
    stops("Bash", `timeout 0 bash ${body}`);
    stops("Bash", `timeout 60 true; bash ${body}`);
    // 上限は、heredoc の外の待ちには効かない
    stops("Bash", `timeout 600 bash ${body}\nuntil test -f b; do sleep 5; done`);
    stops("Bash", "timeout 600 bash <<'EOF'; until test -f b; do sleep 5; done\ntrue\nEOF");
  });

  test("heredoc を受け取る命令を、出力先の指定・行の続き・終わりの語の書き方によらずに読む", () => {
    const wait = "until test -f a; do sleep 5; done";
    passes("Bash", `timeout 600 bash > l 2>&1 <<'EOF'\n${wait}\nEOF`);
    passes("Bash", `timeout 600 \\\n bash <<'EOF'\n${wait}\nEOF`);
    passes("Bash", `timeout 600 bash <<\\EOF\n${wait}\nEOF`);
    passes("Bash", `timeout 600 bash <<'END-X'\n${wait}\nEND-X`);
    stops("Bash", `bash > l 2>&1 <<'EOF'\n${wait}\nEOF`);
    stops("Bash", `bash <<'END-X'\n${wait}\nEND-X`);
  });

  test("シェルでない命令に渡す heredoc は、文章として通す", () => {
    const wait = "until test -f a; do sleep 5; done";
    passes("Bash", `cat > tmp/w.sh <<'EOF'\n${wait}\nEOF\ntimeout 600 bash tmp/w.sh`);
    passes("Bash", `bash x.sh && git commit -F - <<'EOF'\n${wait}\nEOF`);
    stops("Bash", `cat <<'EOF' | bash\n${wait}\nEOF`);
    passes("Bash", `cat <<'EOF' | timeout 600 bash\n${wait}\nEOF`);
  });

  test("前に置いた環境変数の値を、シェルと読み違えない", () => {
    passes("Bash", "SHELL=/bin/bash timeout 600 sh -c 'until test -f a; do sleep 5; done'");
    stops("Bash", "SHELL=/bin/bash sh -c 'until test -f a; do sleep 5; done'");
    stops("Bash", "dash -c 'until test -f a; do sleep 5; done'");
  });

  test("条件がいつも真の for と、条件を省いた for を止める", () => {
    for (const command of [
      "for ((;1;)); do sleep 5; done",
      "for ((;true;)); do sleep 5; done",
      "for (( i=$(date +%s); ; )); do sleep 5; done",
    ])
      stops("Bash", command);
    for (const command of ["for (;$true;) { sleep 5 }", "for (;) { sleep 5 }", "for ($i = 0) { sleep 5 }"])
      stops("PowerShell", command);
    passes("Bash", "for ((i = $((1 + 1)); i < 9; i++)); do sleep 5; done");
    passes("Bash", "for ((i = $(cat n); i < 9; i++)); do sleep 5; done");
    passes("PowerShell", "for ($i = (1 + 1); $i -lt 9; $i++) { sleep 5 }");
    passes("PowerShell", "for ($i = 0\n$i -lt 9\n$i++) { sleep 5 }");
  });

  test("待ちのくり返しでないものは、今までどおり通す", () => {
    for (const command of [
      "docker compose run --rm dev sh tools/check.sh > tmp/a.txt 2>&1",
      "gh pr checks 3 --watch",
      "sleep 30; cat a",
      "while read -r l; do echo \"$l\"; done < a; sleep 1",
      "echo 'until test -f a; do sleep 5; done'",
      "git log --grep 'while true; do sleep 1; done'",
      "cat > a.md <<'EOF'\nuntil test -f a; do sleep 5; done\nEOF",
    ])
      passes("Bash", command);
  });

  test("止めるときは、上限の付け方と、文字コードに頼らない見方を伝える", () => {
    const { stderr } = run("Bash", "until test -f a; do sleep 5; done");
    assert.match(stderr, /timeout 600 sh -c/);
    assert.match(stderr, /run_in_background: true/);
    assert.match(stderr, /for i in \$\(seq 60\)/);
    assert.match(stderr, /終了コード/);
    assert.match(run("PowerShell", "while ($true) { sleep 5 }").stderr, /for \(\$i = 0; \$i -lt 60; \$i\+\+\)/);
  });

  test("表で止めたときに、上限のないまま裏で流すよう案内しない", () => {
    const r = run("Bash", "until test -f a; do sleep 5; done", false);
    assert.equal(r.status, 2);
    assert.match(r.stderr, /timeout 600 sh -c/);
    // 上限があっても、表のくり返しは今までどおり止める
    assert.equal(run("Bash", "for i in 1 2 3; do sleep 5; done", false).status, 2);
  });
});
