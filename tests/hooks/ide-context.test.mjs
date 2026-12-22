// VS Code が、オーナーのメッセージの前に付ける文（開いているファイル・選んだ行）を、オーナーの言葉と
// 取り違えないことのテスト（DTE-27）。
// 記録の形は、実際の会話の記録（2026-12-23）で確かめた：prompt の配列に、VS Code の文が別の要素として先に入る
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { findAnswerRequests } from "../../.claude/hooks/answer-first.mjs";
import { HEADING, queuedMessagesOfThisTurn } from "../../.claude/hooks/answer-in-final.mjs";

const OPENED =
  "<ide_opened_file>The user opened the file c:\\work\\repo\\docs\\diagrams\\lock-states.mmd in the IDE. This may or may not be related to the current task.</ide_opened_file>";
const selection = (code) =>
  `<ide_selection>The user selected the lines 1 to 3 from c:\\work\\repo\\bsw\\a.c:\n${code}\n\nThis may or may not be related to the current task.</ide_selection>`;
const QUESTION = "自己遷移として示されている?";
const ORDER = "開始日と期限を更新して。";

const record = (prompt) =>
  JSON.stringify({ type: "attachment", attachment: { type: "queued_command", origin: { kind: "human" }, prompt } });
const texts = (...parts) => record(parts.map((text) => ({ type: "text", text })));
const stopSummary = JSON.stringify({ type: "system", subtype: "stop_hook_summary" });

const dir = mkdtempSync(path.join(os.tmpdir(), "ide-context-"));
after(() => rmSync(dir, { recursive: true, force: true })); // 一時の記録を残さない
let count = 0;
const runHook = (name, line, input) => {
  count += 1;
  const file = path.join(dir, `t-${count}.jsonl`);
  writeFileSync(file, [stopSummary, line].join("\n"));
  const hook = fileURLToPath(new URL(`../../.claude/hooks/${name}.mjs`, import.meta.url));
  return spawnSync(process.execPath, [hook], {
    input: JSON.stringify({ transcript_path: file, ...input }),
    encoding: "utf8",
  });
};
const finalReply = (line, reply) => runHook("answer-in-final", line, { last_assistant_message: reply });

describe("VS Code の付けた文：answer-in-final", () => {
  for (const [name, line] of [
    ["開いているファイル", texts(OPENED, QUESTION)],
    ["選んだ行", texts(selection("int a;"), QUESTION)],
    ["両方", texts(OPENED, selection("int a;"), QUESTION)],
    ["1つの文につながった形", record(`${OPENED}\n${QUESTION}`)],
    ["選んだ行の中に、閉じる印と同じ文字がある", texts(selection("// </ide_selection> の説明"), QUESTION)],
    ["閉じる印と同じ文字があり、つながった形", record(`${selection("// </ide_selection> の説明\n// 状況は?")}\n${QUESTION}`)],
    ["末尾の決まった文がない形", texts("<ide_selection>int a;</ide_selection>", QUESTION)],
  ]) {
    test(`${name}：オーナーの言葉を引いた答えは通す`, () => {
      const r = finalReply(line, `${HEADING}\n- 「自己遷移として示されている?」→ はい`);
      assert.equal(r.status, 0, r.stderr);
    });
    test(`${name}：答えていなければ止め、知らせにはオーナーの言葉だけを出す`, () => {
      for (const reply of ["作業の状況です。", `${HEADING}\n- 「別の話」→ はい`]) {
        const r = finalReply(line, reply);
        assert.equal(r.status, 2);
        assert.match(r.stderr, /自己遷移として示されている/);
        assert.doesNotMatch(r.stderr, /ide_|The user/);
      }
    });
  }
  test("画像だけのメッセージに付いたときも、1件と数える", () => {
    const line = record([{ type: "text", text: OPENED }, { type: "image" }]);
    assert.deepEqual(queuedMessagesOfThisTurn(line), ["（文字なし。画像など）"]);
  });
  test("つながったオーナーの文が閉じる印で終わっても、質問を消さない", () => {
    const own = "状況は? 印は </ide_opened_file>";
    assert.deepEqual(queuedMessagesOfThisTurn(record(`${OPENED}\n${own}`)), [own]);
  });
  test("オーナーが文の途中に書いた同じ名前の印は、消さない", () => {
    const own = "<ide_selection>x</ide_selection> の印は何?";
    assert.deepEqual(queuedMessagesOfThisTurn(texts(`この ${own}`)), [`この ${own}`]);
  });
});

describe("VS Code の付けた文：answer-first・no-idle-stop", () => {
  // 選んだ行の中の「?」や「見せて」は、オーナーの質問ではない
  const line = texts(selection("// 状況は?\n// 一覧で見せて"), ORDER);
  test("選んだ行の中の言葉では、道具を止めない", () => {
    assert.deepEqual(findAnswerRequests(line), []);
    assert.equal(runHook("answer-first", line, { tool_name: "Bash", tool_input: {} }).status, 0);
  });
  test("オーナーの質問があれば、今までどおり道具を止める", () => {
    const r = runHook("answer-first", texts(OPENED, QUESTION), { tool_name: "Bash", tool_input: {} });
    assert.equal(r.status, 2);
    assert.doesNotMatch(r.stderr, /ide_/);
  });
  test("選んだ行の中の言葉だけでは、作業を残して返答を終えさせない", () => {
    const input = { background_tasks: [], session_crons: [], last_assistant_message: `${HEADING}\n- 「開始日と期限を更新して」→ しました` };
    assert.equal(runHook("no-idle-stop", line, input).status, 2);
  });
});
