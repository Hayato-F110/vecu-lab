// Hook が共通で使う読み取り：標準入力と、会話の記録（JSON を1行に1つ並べたファイル）。
// 会話の記録の1行の読み方と、返答の文の読み方も、ここにそろえる。
// 失敗したときに止めるか通すかは Hook ごとに違うので、ここでは決めず、例外のまま返す

/** Claude Code が渡す入力（JSON の文字）。日本語の途中で分かれて届いても壊れないよう、全部つないでから文字に直す */
export const readStdin = async () => {
  const chunks = [];
  for await (const chunk of process.stdin) chunks.push(chunk);
  return Buffer.concat(chunks).toString("utf8");
};

/** 会話の記録を、新しい順に1つずつ出す。壊れた行（書きかけの記録など）は飛ばす */
export function* newestFirst(jsonl) {
  for (const line of jsonl.split("\n").reverse()) {
    let entry;
    try {
      entry = JSON.parse(line);
    } catch {
      continue; // 書きかけの行
    }
    yield entry;
  }
}

/** 会話の記録の全部を、古い順に */
export const entriesOf = (jsonl) => [...newestFirst(jsonl)].reverse();

/** 会話の記録の1行の中身（文章・道具の呼び出し・道具の結果）の並び。並びでなければ空 */
export const contentOf = (entry) => (Array.isArray(entry?.message?.content) ? entry.message.content : []);

/** 会話の記録の1行が返答なら、その文章の並び。同じ文章は記録用の写し（api-request-blob）にも入るので、返答の本体だけを見る */
export const textsOf = (entry) => {
  if (entry?.type !== "assistant") return [];
  if (typeof entry.message?.content === "string") return [entry.message.content];
  return contentOf(entry).flatMap((c) => (c?.type === "text" && typeof c.text === "string" ? [c.text] : []));
};

/** 結果がエラーだった道具の呼び出しの id */
export const failedCalls = (entries) =>
  new Set(entries.flatMap(contentOf).flatMap((c) => (c?.type === "tool_result" && c.is_error === true ? [c.tool_use_id] : [])));

/** 文から、コードブロックと、行の中のコード（`…`）を除く。link-paths.mjs は、引用や ~~~ の中も見分けるので、自分の読み方を使う */
export const withoutCode = (text) => text.replace(/```[\s\S]*?```/g, "").replace(/`[^`\n]*`/g, "");

/**
 * 返答を止める Hook の文に入れる、直し方。直したあとに作業を再開させない（再開すると、止められた返答が
 * 合間の文になり、answer-in-final が同じ答えの書き直しを求めるため）
 */
export const END_AFTER_FIX = "書いたら、作業を再開せずに返答を終えます。";
const FIX = "直す行だけを書いてください（返答の全文を出し直さない）。";
/** 作業の再開も求める文（no-idle-stop・wait-needs-next）に、「書くときは、」と場合を分けて入れる */
export const FIX_AND_END = `${FIX}${END_AFTER_FIX}`;
/**
 * no-idle-stop・wait-needs-next と同時に止めることがある Hook の文に入れる。逆のことを言ったままにせず、どちらに従うかを書く。
 * 道具を使うと、止められた返答は合間の文になって数えられないので、直した行だけでなく、全部を書き直させる
 */
export const FIX_ONLY =
  `${FIX_AND_END}ただし、ほかの Hook に「すぐ進めてください」とも止められたときは、作業項目を進めてから、` +
  "この返答に書いた答えとリンクを全部、最後の返答に書き直します。";
