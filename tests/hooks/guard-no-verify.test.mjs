// 検査を飛ばすコミットを止める Hook（.claude/hooks/guard-no-verify.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { findSkippedCheck } from "../../.claude/hooks/guard-no-verify.mjs";

describe("guard-no-verify", () => {
  test("確認を飛ばす指定を止める", () => {
    assert.notEqual(findSkippedCheck('git commit --no-verify -m "x"'), null);
    assert.notEqual(findSkippedCheck("git commit -nm x"), null);
  });
  test("コミットの文の中の言葉では止めない", () => {
    assert.equal(findSkippedCheck('git commit -m "--no-verify を使わない"'), null);
  });
});
