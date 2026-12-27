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
});
