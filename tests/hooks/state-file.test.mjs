// 前に見たことの記録（state-file.mjs）のテスト
// 実行：node --test tests/hooks/state-file.test.mjs
import assert from "node:assert/strict";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { after, describe, test } from "node:test";

import { recall, remember, stateFile } from "../../.claude/hooks/state-file.mjs";

const FOLDER = mkdtempSync(path.join(os.tmpdir(), "state-file-"));
after(() => rmSync(FOLDER, { recursive: true }));

describe("state-file", () => {
  test("Hook と場所ごとに、別のファイルになる", () => {
    const names = [
      stateFile("a", "/x", FOLDER),
      stateFile("b", "/x", FOLDER),
      stateFile("a", "/y", FOLDER),
    ];
    assert.equal(new Set(names).size, names.length);
    assert.equal(stateFile("a", "/x", FOLDER), names[0]);
  });
  test("置き場を渡さなければ、一時フォルダに置く", () => {
    assert.equal(path.dirname(stateFile("a", "/x", undefined)), os.tmpdir());
  });
  test("なければ空、覚えたら同じ文字を返す（置き場がなければ作る）", () => {
    const file = stateFile("a", "/x", path.join(FOLDER, "new"));
    assert.equal(recall(file), "");
    remember(file, "鍵 1");
    assert.equal(recall(file), "鍵 1");
  });
  test("書けなくても、例外にしない", () => {
    const blocker = path.join(FOLDER, "blocker");
    writeFileSync(blocker, "");
    assert.doesNotThrow(() => remember(path.join(blocker, "sub", "a.txt"), "x"));
  });
});
