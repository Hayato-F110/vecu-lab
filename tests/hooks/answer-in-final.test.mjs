// 途中のメッセージへの答えの抜けを止める Hook（.claude/hooks/answer-in-final.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import {
  findMissingAnswerSection,
  findMissingInterimLinks,
  findUnansweredMessages,
  HEADING,
  visibleReplies,
  queuedMessagesOfThisTurn,
} from "../../.claude/hooks/answer-in-final.mjs";

describe("answer-in-final", () => {
  // 記録（jsonl）の形は、実際の会話の記録で確かめた：
  // 作業中に届いたメッセージは attachment.type = queued_command、前回の返答の終わりは system の stop_hook_summary
  const queued = (text, kind = "human") =>
    JSON.stringify({
      type: "attachment",
      attachment: { type: "queued_command", origin: { kind }, prompt: [{ type: "text", text }] },
    });
  const stopSummary = JSON.stringify({ type: "system", subtype: "stop_hook_summary" });
  const assistant = JSON.stringify({ type: "assistant", message: { content: [{ type: "text", text: "作業中" }] } });

  test("この回に届いたメッセージだけを集める（前回の返答より前は数えない）", () => {
    const jsonl = [queued("前の回の質問"), stopSummary, assistant, queued("React って何?"), assistant, queued("表示されている?")].join("\n");
    assert.deepEqual(queuedMessagesOfThisTurn(jsonl), ["React って何?", "表示されている?"]);
  });
  test("裏の作業の終わりの知らせ（task-notification）は数えない", () => {
    const jsonl = [stopSummary, queued("<task-notification>…</task-notification>", "task-notification")].join("\n");
    assert.deepEqual(queuedMessagesOfThisTurn(jsonl), []);
  });
  test("prompt が文字列でも読める。壊れた行は飛ばす", () => {
    const line = JSON.stringify({
      type: "attachment",
      attachment: { type: "queued_command", origin: { kind: "human" }, prompt: "文字列の質問" },
    });
    assert.deepEqual(queuedMessagesOfThisTurn(["{壊れた", line].join("\n")), ["文字列の質問"]);
  });
  test("届いたメッセージがあり、最後の返答に見出しがなければ止める", () => {
    assert.notEqual(findMissingAnswerSection(["React って何?"], "作業の状況です。"), null);
    assert.notEqual(findMissingAnswerSection(["React って何?"], undefined), null);
  });
  test("見出しがあれば通す。届いたメッセージがなければ通す", () => {
    assert.equal(findMissingAnswerSection(["React って何?"], `${HEADING}\n\n| 用語 | 役割 |`), null);
    assert.equal(findMissingAnswerSection([], "作業の状況です。"), null);
  });
  test("Esc で止めた回（区切りの記録なし）のメッセージは、オーナーが新しく送ったメッセージで区切る", () => {
    const ownerPrompt = JSON.stringify({ type: "user", message: { content: [{ type: "text", text: "次の質問" }] } });
    const toolResult = JSON.stringify({ type: "user", message: { content: [{ type: "tool_result", content: "結果" }] } });
    const jsonl = [queued("止めた回の質問"), ownerPrompt, assistant, toolResult, assistant].join("\n");
    assert.deepEqual(queuedMessagesOfThisTurn(jsonl), []);
    // 道具の結果・Claude Code が足す文（isMeta）では区切らない
    const meta = JSON.stringify({ type: "user", isMeta: true, message: { content: [{ type: "text", text: "x" }] } });
    assert.deepEqual(queuedMessagesOfThisTurn([ownerPrompt, queued("Q"), toolResult, meta].join("\n")), ["Q"]);
  });
  test("止めたあとの書き直しの回は、止めたあとに届いたメッセージだけを数える", () => {
    const jsonl = [queued("止めた理由の質問"), stopSummary, assistant, queued("書き直しの間の質問")].join("\n");
    assert.deepEqual(queuedMessagesOfThisTurn(jsonl), ["書き直しの間の質問"]);
  });
  test("見出しは行の始めで、下に中身が要る（引用・コードブロック・空の見出しは通さない）", () => {
    const q = ["React って何?"];
    assert.notEqual(findMissingAnswerSection(q, `「${HEADING}」は上に書きました。`), null);
    assert.notEqual(findMissingAnswerSection(q, `作業です。\n\n${HEADING}\n`), null);
    assert.notEqual(findMissingAnswerSection(q, `${HEADING}\n\n## 作業の状況\n完了`), null);
    assert.notEqual(findMissingAnswerSection(q, "```\n" + `${HEADING}\n答え\n` + "```"), null);
    assert.notEqual(findMissingAnswerSection(q, `#${HEADING}\n答え`), null);
    assert.equal(findMissingAnswerSection(q, `作業です。\n\n${HEADING}\n\n### React\n部品の仕組み`), null);
  });
  test("書き直しの回（acrossStops）は、Hook が止めた区切りを越えて回の始まりまで数える", () => {
    const ownerPrompt = JSON.stringify({ type: "user", message: { content: "最初の依頼" } });
    const jsonl = [queued("前の回"), ownerPrompt, queued("React って何?"), assistant, stopSummary, assistant].join("\n");
    assert.deepEqual(queuedMessagesOfThisTurn(jsonl), []);
    assert.deepEqual(queuedMessagesOfThisTurn(jsonl, { acrossStops: true }), ["React って何?"]);
  });
  test("命令（commandMode が prompt 以外）は数えない", () => {
    const bash = JSON.stringify({
      type: "attachment",
      attachment: { type: "queued_command", origin: { kind: "human" }, commandMode: "bash", prompt: "git status" },
    });
    const prompt = JSON.stringify({
      type: "attachment",
      attachment: { type: "queued_command", origin: { kind: "human" }, commandMode: "prompt", prompt: "質問" },
    });
    assert.deepEqual(queuedMessagesOfThisTurn([bash, prompt].join("\n")), ["質問"]);
  });
  test("Windows の改行（CRLF）と、見出しの付け足しを通す", () => {
    const q = ["React って何?"];
    assert.equal(findMissingAnswerSection(q, `作業です。\r\n\r\n${HEADING}\r\n\r\n答え\r\n`), null);
    assert.equal(findMissingAnswerSection(q, `${HEADING}（2件）\n\n答え`), null);
  });
  // ---- 一つひとつに答えたか ----
  test("B1：2件届いて、答えが1件分だけなら止める（完了条件）", () => {
    const q = ["React って何?", "表示されている?"];
    const last = `作業です。\n\n${HEADING}\n- 「React って何?」→ 画面の部品の仕組みです。`;
    const result = findUnansweredMessages(q, last);
    assert.deepEqual(result, ["表示されている?"]);
  });
  test("B2：2件とも頭の言葉を引いて答えていれば通す（完了条件）", () => {
    const q = ["React って何?", "表示されている?"];
    const last = `${HEADING}\n- 「React って何?」→ 部品の仕組み\n- 「表示されている?」→ はい`;
    assert.deepEqual(findUnansweredMessages(q, last), []);
    // 空白の有無は区別しない。### の小見出しも1件と数える
    const sub = `${HEADING}\n### Reactって何?\n部品\n### 表示されている?\nはい`;
    assert.deepEqual(findUnansweredMessages(q, sub), []);
  });
  test("B3：2行あっても、同じメッセージの言葉だけなら止める", () => {
    const q = ["React って何?", "表示されている?"];
    const last = `${HEADING}\n- 「React って何?」→ 部品\n- 「React って何?」の続き → 仕組み`;
    assert.deepEqual(findUnansweredMessages(q, last), ["表示されている?"]);
  });
  test("B4：貼り付けだけのメッセージは、貼り付けの中の最初の言葉で見る", () => {
    const q = ['<pasted_content id="0c15">\nコストと使用状況 情報\n\n残りのクレジット\n$157.57\n</pasted_content id="0c15">'];
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n- 「コストと使用状況 情報」→ 受け取りました`), []);
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n- クレジットの値 → 受け取りました`), [q[0]]);
  });
  test("B4：文字のないメッセージ（画像だけ）は、数だけを見る", () => {
    const q = ["（文字なし。画像など）"];
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n- 画像 → 見ました`), []);
    // 2件届いて答えが1行なら、数が足りないので止める（Q1）。足りない1件だけを出す（C7）
    assert.equal(findUnansweredMessages([q[0], q[0]], `${HEADING}\n- 画像 → 見ました`).length, 1);
  });
  // 合間の文のリンク：途中のメッセージが届いたあとに、合間の文（assistant の text）に書いたリンク
  const said = (text) => JSON.stringify({ type: "assistant", message: { content: [{ type: "text", text }] } });
  test("B5：合間に書いたリンクが最後の返答になければ止める", () => {
    const jsonl = [stopSummary, said("作業中"), queued("リンクが開かない"), said("開けるリンク：[a](docs/a.md)")].join("\n");
    assert.deepEqual(findMissingInterimLinks(jsonl, `${HEADING}\n- 「リンクが開かない」→ 上に書きました`), ["docs/a.md"]);
  });
  test("B6：同じリンクが最後の返答にあれば通す。届く前に書いたリンクは見ない", () => {
    const jsonl = [stopSummary, said("前のリンク [b](docs/b.md)"), queued("リンクが開かない"), said("[a](docs/a.md)")].join("\n");
    assert.deepEqual(findMissingInterimLinks(jsonl, `${HEADING}\n- 「リンクが開かない」→ [a](docs/a.md)`), []);
  });
  test("B7：途中のメッセージがなければ何もしない", () => {
    assert.deepEqual(findUnansweredMessages([], "作業です。"), []);
    const jsonl = [stopSummary, said("[a](docs/a.md)")].join("\n");
    assert.deepEqual(findMissingInterimLinks(jsonl, "作業です。"), []);
  });
  // ---- 見落としやすい場合（C1〜C7） ----
  test("C1：書き直しの回は、止められた前の返答と合わせて見る（直す行だけ書けば通る）", () => {
    const owner = JSON.stringify({ type: "user", message: { content: "依頼" } });
    const first = `${HEADING}\n- 「React って何?」→ 部品 [a](docs/a.md)`;
    const jsonl = [owner, queued("React って何?"), queued("表示されている?"), said(first), stopSummary].join("\n");
    const replies = visibleReplies(jsonl, `${HEADING}\n- 「表示されている?」→ はい`, { acrossStops: true });
    const q = queuedMessagesOfThisTurn(jsonl, { acrossStops: true });
    assert.equal(findMissingAnswerSection(q, replies), null);
    assert.deepEqual(findUnansweredMessages(q, replies), []);
    assert.deepEqual(findMissingInterimLinks(jsonl, replies, { acrossStops: true }), []);
  });
  test("C2：全角・半角の違い（？と?、Ｒと R）と、かぎかっこの有無は区別しない", () => {
    const q = ["表示されている?", "React って何?"];
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n- 表示されている？→ はい\n- Ｒｅａｃｔって何？→ 部品`), []);
  });
  test("C3：表の行で答えても数える（区切りの行は数えない）", () => {
    const q = ["React って何?"];
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n| 質問 | 答え |\n| --- | --- |\n| React って何? | 部品 |`), []);
    // 区切りの行だけでは、答えの数に入らない
    const img = ["（文字なし。画像など）"];
    assert.deepEqual(findUnansweredMessages(img, `${HEADING}\n| --- |\n見ました`), img);
  });
  test("C4：リンク先が最後の返答のどこかにあればよい。コードブロックの中は見ない。かっこを含むリンク先も読む", () => {
    const url = "https://github.com/o/r/pull/80";
    const jsonl = [stopSummary, queued("PR は?"), said(`[PR](${url}) と \`\`\`\n[x](docs/x.md)\n\`\`\``)].join("\n");
    assert.deepEqual(findMissingInterimLinks(jsonl, `${HEADING}\n- 「PR は?」→ <${url}>`), []);
    const wiki = "https://ja.wikipedia.org/wiki/X_(Y)";
    const j2 = [stopSummary, queued("意味は?"), said(`[X](${wiki} "題")`)].join("\n");
    assert.deepEqual(findMissingInterimLinks(j2, `${HEADING}\n- 「意味は?」→ 説明だけ`), [wiki]);
  });
  test("C5：URL と画像の札は、頭の言葉にしない", () => {
    const q = ["https://github.com/o/r/pull/80 これ見て", "[Image #1] この画面は?"];
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n- [PR](https://github.com/o/r/pull/80) → 見ました`), q);
    assert.deepEqual(findUnansweredMessages(q, `${HEADING}\n- 「これ見て」→ 見ました\n- 「この画面は?」→ 一覧です`), []);
  });
  test("C6：字下げした箇条書きは、答えの数に入れない", () => {
    const img = ["（文字なし。画像など）", "（文字なし。画像など）"];
    assert.equal(findUnansweredMessages(img, `${HEADING}\n- 画像 → 見ました\n  - 補足1\n  - 補足2`).length, 1);
  });
  test("C7：同じ文のメッセージが重なっても、足りない分だけを出す", () => {
    const img = ["（文字なし。画像など）", "（文字なし。画像など）", "（文字なし。画像など）"];
    assert.equal(findUnansweredMessages(img, `${HEADING}\n- 1枚目\n- 2枚目`).length, 1);
  });
  // ---- 見落としやすい場合の続き（D1〜D5） ----
  const toolUse = JSON.stringify({ type: "assistant", message: { content: [{ type: "tool_use", name: "Bash", input: {} }] } });
  test("D1：止められた前の返答のあとに道具を使ったら、その返答は見えないものとして合わせない", () => {
    const owner = JSON.stringify({ type: "user", message: { content: "依頼" } });
    const first = `${HEADING}\n- 「React って何?」→ 部品`;
    const opts = { acrossStops: true };
    // 止められた → 道具を使った → 見出しのない返答：前の返答は合間の文になったので、見出しがないとして止める
    const j1 = [owner, queued("React って何?"), said(first), stopSummary, toolUse].join("\n");
    assert.notEqual(findMissingAnswerSection(["React って何?"], visibleReplies(j1, "作業です。", opts)), null);
    // 合間の文 → 道具 → 文のない最後の記録で止められた：合間の文を、止められた返答として拾わない
    const j2 = [owner, queued("React って何?"), said(first), toolUse, stopSummary].join("\n");
    assert.equal(visibleReplies(j2, "作業です。", opts), "作業です。");
  });
  test("D2：書き直しで見出しなしの行だけを書いても、答えとして数える（前の返答の答えの節のあとに別の見出しがあっても）", () => {
    const owner = JSON.stringify({ type: "user", message: { content: "依頼" } });
    const first = `${HEADING}\n- 「React って何?」→ 部品\n\n## 次にやること\n- テスト`;
    const opts = { acrossStops: true };
    const jsonl = [owner, queued("React って何?"), queued("表示されている?"), said(first), stopSummary].join("\n");
    const q = queuedMessagesOfThisTurn(jsonl, opts);
    assert.deepEqual(findUnansweredMessages(q, visibleReplies(jsonl, "- 「表示されている?」→ はい", opts)), []);
  });
  test("D3：表の見出しの行と、横線（- - -）は答えの数に入れない", () => {
    const img = ["（文字なし。画像など）", "（文字なし。画像など）"];
    const table = `${HEADING}\n| 画像 | 見たこと |\n| --- | --- |\n| 1枚目 | 一覧画面 |`;
    assert.equal(findUnansweredMessages(img, table).length, 1);
    assert.equal(findUnansweredMessages(img, `${HEADING}\n- 画像 → 見ました\n- - -`).length, 1);
  });
  test("D4：英字の大文字・小文字は区別しない", () => {
    assert.deepEqual(findUnansweredMessages(["react って何?"], `${HEADING}\n- 「Reactって何?」→ 部品`), []);
  });
  test("D5：インラインのコード（`…`）の中のリンクの形は集めない", () => {
    const jsonl = [stopSummary, queued("書き方は?"), said("書き方は `[名前](docs/x.md)` です")].join("\n");
    assert.deepEqual(findMissingInterimLinks(jsonl, `${HEADING}\n- 「書き方は?」→ 上のとおり`), []);
  });
  test("文字のないメッセージ（画像だけ）は「文字なし」と出す", () => {
    const line = JSON.stringify({
      type: "attachment",
      attachment: { type: "queued_command", origin: { kind: "human" }, prompt: [{ type: "image" }] },
    });
    assert.deepEqual(queuedMessagesOfThisTurn(line), ["（文字なし。画像など）"]);
  });
});
