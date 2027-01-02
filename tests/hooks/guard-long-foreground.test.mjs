// 長い処理を裏に回す Hook（.claude/hooks/guard-long-foreground.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { findCheckPipe, findLongForeground } from "../../.claude/hooks/guard-long-foreground.mjs";

describe("guard-long-foreground", () => {
  test("表で流した長い処理を見分ける", () => {
    assert.equal(findLongForeground("uv run pytest", false), "pytest");
    assert.equal(findLongForeground("cd backend && pytest -q", false), "pytest");
    assert.equal(findLongForeground("docker compose up", false), "docker compose up（-d なし）");
    assert.equal(findLongForeground("cmake --build build", false), "cmake --build");
    assert.equal(findLongForeground("ctest --test-dir build", false), "make / ninja / ctest");
    assert.equal(findLongForeground("docker compose run --rm dev tools/check.sh", false), "docker compose run");
    assert.equal(findLongForeground("gh pr checks 3 --watch", false), "CI の見張り");
  });
  test("裏で動かす・すぐ終わるものは通す", () => {
    assert.equal(findLongForeground("uv run pytest", true), null);
    assert.equal(findLongForeground("cmake -S . -B build", false), null);
    assert.equal(findLongForeground("git add Makefile tests/ctest.md", false), null);
    assert.equal(findLongForeground("docker compose up -d db", false), null);
    assert.equal(findLongForeground("docker compose ps", false), null);
    assert.equal(findLongForeground('git commit -m "pytest を足す"', false), null);
  });
  test("検査をパイプにつなぐと止める（終了コードが隠れる）", () => {
    assert.notEqual(findCheckPipe("uv run pytest | tail -5"), null);
    assert.equal(findCheckPipe("set -o pipefail; uv run pytest | tail -5"), null);
    assert.equal(findCheckPipe("uv run pytest > tmp/check.txt 2>&1"), null);
  });
  test("grep で探す文字の中の縦棒は、パイプと取り違えない", () => {
    assert.equal(findCheckPipe(String.raw`grep -n "FAIL\|ctest=" tmp/red.txt | cut -c1-170`), null);
    assert.equal(findCheckPipe(String.raw`cat a.txt; grep -n 'cmake\|pytest\|ctest' tools/check.sh | head`), null);
    assert.equal(findCheckPipe('grep -E "passed|pytest" tmp/x.txt | head; rg -n "a|ctest b" tests | head'), null);
  });
  test("grep と一緒でも、本当に検査をつないでいれば止める", () => {
    assert.notEqual(findCheckPipe('uv run pytest | grep "passed|failed"'), null);
    assert.notEqual(findCheckPipe('grep "a|b" x.txt; uv run pytest | tail -5'), null);
    assert.notEqual(findCheckPipe('grep "a" x.txt && uv run pytest -k "b" | tail -5'), null);
    // 二重引用の中の $( ) は動くので、探す文字とみなさない
    assert.notEqual(findCheckPipe('grep "$(uv run pytest | tail -1)" x.txt'), null);
    assert.notEqual(findCheckPipe('grep "`uv run pytest | tail -1`; pytest | tail" x.txt'), null);
  });
  test("grep で探す文字の中の検査の名前は、長い処理とも取り違えない", () => {
    assert.equal(findLongForeground(String.raw`grep -n 'cmake\|pytest\|ctest' tools/check.sh | head`, false), null);
    assert.equal(findLongForeground("git add x; grep -E 'a|pytest' y", false), null);
    assert.equal(findLongForeground("grep -e 'a' -e 'b|pytest' y", false), null);
    assert.equal(findLongForeground('rg "a|pytest$" y; uv run pytest', false), "pytest");
  });
  test("grep の引用でない所の検査は、つないでいれば止める", () => {
    const blocked = [
      "grep -f <(uv run pytest -k 'a' | tail -5) x.txt",
      "grep -c $(uv run pytest -k 'a' | tail -1) x.txt",
      String.raw`grep don\'t x.txt; uv run pytest -k 'a' | tail -5`,
      String.raw`grep $'don\'t' x.txt; uv run pytest -k 'a' | tail -5`,
      'sh -c "cd build; grep -c foo x.txt"; uv run pytest -k "lock" | tail -5',
      'grep "$(echo "a" | wc -l; uv run pytest | tail -1; echo "b")" x.txt',
    ];
    for (const command of blocked) {
      assert.notEqual(findCheckPipe(command), null, command);
      assert.equal(findLongForeground(command, false), "pytest", command);
    }
  });
  test("本文を取り除けなかった heredoc の中の引用符を、引用の始まりと数えない", () => {
    const heredocs = [
      String.raw`cat > tmp/n.txt <<\EOF` + "\ngrep don't\nEOF\n",
      "cat > tmp/n.txt <<'END-1'\ngrep don't\nEND-1\n",
      "cat > tmp/n.sh <<'EOF'\ngrep don't\nEOF\n",
    ];
    for (const heredoc of heredocs) {
      assert.notEqual(findCheckPipe(heredoc + "uv run pytest -k 'b' | tail -5"), null, heredoc);
      assert.equal(findLongForeground(heredoc + "uv run pytest -k 'b'", false), "pytest", heredoc);
    }
    // 取り除けた heredoc と、1行で渡す <<< のあとの探す文字は、今までどおり取り違えない
    assert.equal(findCheckPipe("cat > n.txt <<'EOF'\ndon't\nEOF\ngrep -E 'a|pytest' y | head"), null);
    assert.equal(findCheckPipe("cat <<< x; grep -E 'a|pytest' y | head"), null);
  });
  test("PowerShell の曲がった引用符があれば、後ろは外さない", () => {
    const blocked = 'rg \u2018a"b\u2019 x; uv run pytest -k "c" | Select-Object -Last 3';
    assert.notEqual(findCheckPipe(blocked, "PowerShell"), null);
    assert.equal(findLongForeground(blocked, false, "PowerShell"), "pytest");
  });
  test("PowerShell の引用は、PowerShell の決まりで読む", () => {
    const blocked = String.raw`rg foo "C:\logs\"; uv run pytest | Select-Object -Last 3; echo "x"`;
    assert.notEqual(findCheckPipe(blocked, "PowerShell"), null);
    assert.equal(findLongForeground(blocked, false, "PowerShell"), "pytest");
    assert.notEqual(findCheckPipe('rg a`"b x; uv run pytest -k "c" | Select-Object -Last 3', "PowerShell"), null);
    assert.equal(findCheckPipe('rg "a|pytest" "C:\\logs\\" | Select-Object -Last 3', "PowerShell"), null);
  });
});
