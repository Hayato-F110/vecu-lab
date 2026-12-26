// 削除と履歴の書き換えの前に、確認を出す Hook（.claude/hooks/guard-delete.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { findDestructive } from "../../.claude/hooks/guard-delete.mjs";

describe("guard-delete", () => {
  test("消す操作・履歴の書き換えを見つける", () => {
    assert.equal(findDestructive("rm -f a.txt", "Bash"), "rm");
    assert.equal(findDestructive("git reset --hard HEAD~1", "Bash"), "git reset --hard");
    assert.equal(findDestructive("git push --force origin x", "Bash"), "git push --force");
    assert.equal(findDestructive("Remove-Item tmp -Recurse", "PowerShell"), "Remove-Item");
  });
  test("例外（マージ済みのブランチの -d）とふつうの操作は通す", () => {
    assert.equal(findDestructive("git branch -d feature/DTE-1-x", "Bash"), null);
    assert.equal(findDestructive("git status && git diff", "Bash"), null);
  });
});
