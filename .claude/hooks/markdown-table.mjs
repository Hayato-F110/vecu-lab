// Markdown の表を読む部品（PR の説明を読む guard-merge-head.mjs と、Jira のコメントを読む guard-done-evidence.mjs が使う）

/** 表の1行を、セルの文の並びにする */
export const cellsOf = (line) =>
  line
    .trim()
    .replace(/^\|/, "")
    .replace(/(?<!\\)\|$/, "")
    // セルの中の「\|」（文字としての縦線）では分けない
    .split(/(?<!\\)\|/)
    .map((c) => c.trim());
