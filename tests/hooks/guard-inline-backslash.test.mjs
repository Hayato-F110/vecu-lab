// インラインのコードのバックスラッシュを止める Hook（.claude/hooks/guard-inline-backslash.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { findInlineBackslashRisk } from "../../.claude/hooks/guard-inline-backslash.mjs";

describe("guard-inline-backslash", () => {
  test("インラインのコードの Windows のパスを止める", () => {
    assert.notEqual(findInlineBackslashRisk(String.raw`python -c "open('C:\data\x.txt')"`), null);
  });
  test("ファイルを実行するのは通す", () => {
    assert.equal(findInlineBackslashRisk(String.raw`python tools\seed.py`), null);
  });
});
