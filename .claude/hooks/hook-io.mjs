// Hook が共通で使う読み取り：標準入力と、会話の記録（JSON を1行に1つ並べたファイル）。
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
