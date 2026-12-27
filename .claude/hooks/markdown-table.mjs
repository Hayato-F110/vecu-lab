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

/** 続いた | の行を1つの表にする（表ごとに、行のセルの並び）。lines は文の行の並び */
export const tablesOf = (lines) => {
  const tables = [];
  let current = null;
  for (const line of lines) {
    if (!line.trim().startsWith("|")) current = null;
    else {
      if (current === null) tables.push((current = []));
      current.push(cellsOf(line));
    }
  }
  return tables;
};

/** 見出しと中身の間の、区切りの行（|---|）か。空のセルだけの行も、中身がないので同じに扱う */
export const isDivider = (cells) => cells.every((c) => c === "" || /^:?-+:?$/.test(c));
