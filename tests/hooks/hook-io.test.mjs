// Hook の共通の読み取り（hook-io.mjs）のテスト
// 実行：node --test tests/hooks/hook-io.test.mjs
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { readdirSync, readFileSync } from "node:fs";
import { describe, test } from "node:test";

import { contentOf, entriesOf, failedCalls, newestFirst, textsOf, withoutCode } from "../../.claude/hooks/hook-io.mjs";

const HOOKS = new URL("../../.claude/hooks/", import.meta.url);

/** 標準入力を、分けて渡したときの readStdin の結果 */
const readInParts = (parts) =>
  new Promise((resolve, reject) => {
    const script =
      `import { readStdin } from ${JSON.stringify(new URL("hook-io.mjs", HOOKS).href)};` +
      "process.stdout.write(await readStdin());";
    const child = spawn(process.execPath, ["--input-type=module", "-e", script]);
    const chunks = [];
    child.stdout.on("data", (chunk) => chunks.push(chunk));
    child.on("error", reject);
    child.on("close", () => resolve(Buffer.concat(chunks).toString("utf8")));
    const next = () => {
      const part = parts.shift();
      if (part === undefined) return child.stdin.end();
      return child.stdin.write(part, () => setTimeout(next, 50));
    };
    next();
  });

describe("hook-io", () => {
  test("日本語の1文字の途中で分かれて届いても、壊れない", async () => {
    const bytes = Buffer.from('{"a":"鍵"}');
    assert.equal(await readInParts([bytes.subarray(0, 7), bytes.subarray(7)]), '{"a":"鍵"}');
  });
  test("何も届かなければ空の文字", async () => {
    assert.equal(await readInParts([]), "");
  });
  test("記録を新しい順と古い順に読み、壊れた行と空の行を飛ばす", () => {
    const jsonl = '{"n":1}\n{"n":2\n\n{"n":3}\n';
    assert.deepEqual([...newestFirst(jsonl)], [{ n: 3 }, { n: 1 }]);
    assert.deepEqual(entriesOf(jsonl), [{ n: 1 }, { n: 3 }]);
  });
  test("返答の文章だけを出す。写しの行・道具の呼び出し・文章でないものは出さない", () => {
    const content = [{ type: "text", text: "一" }, { type: "tool_use", id: "a" }, { type: "text", text: "二" }, { type: "text" }, null];
    assert.deepEqual(textsOf({ type: "assistant", message: { content } }), ["一", "二"]);
    assert.deepEqual(textsOf({ type: "assistant", message: { content: "一" } }), ["一"]);
    for (const type of ["api-request-blob", "user"]) assert.deepEqual(textsOf({ type, message: { content } }), []);
    for (const entry of [null, {}, { type: "assistant" }]) assert.deepEqual([textsOf(entry), contentOf(entry)], [[], []]);
  });
  test("エラーになった呼び出しだけを集める", () => {
    const result = (id, error) => ({ message: { content: [{ type: "tool_result", tool_use_id: id, is_error: error }] } });
    assert.deepEqual([...failedCalls([result("a", true), result("b", false), result("c"), {}, result("d", true)])], ["a", "d"]);
  });
  test("コードブロックと、行の中のコードを除く", () => {
    assert.equal(withoutCode("前`x`中\n```sh\ny\n```\n後`z"), "前中\n\n後`z");
  });
  test("ほかの Hook は、読み取りを自分で書かない", () => {
    for (const name of readdirSync(HOOKS).filter((n) => n.endsWith(".mjs") && n !== "hook-io.mjs")) {
      assert.doesNotMatch(readFileSync(new URL(name, HOOKS), "utf8"), /process\.stdin/, name);
    }
  });
});
