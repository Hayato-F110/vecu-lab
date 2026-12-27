// Hook が、前に見たことを覚えておくファイル。一時フォルダに、場所（root）ごとに1つ置く
import { createHash } from "node:crypto";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";

// ファイルの名前に使う、場所の要約の文字の数。ほかの場所と重ならなければよい
const HASH_CHARS = 16;

/** 記録のファイルの場所。folder は、テストで置き場を変えるときの値（なければ一時フォルダ） */
export const stateFile = (hook, root, folder) =>
  path.join(folder || os.tmpdir(), `${hook}-${createHash("sha256").update(root).digest("hex").slice(0, HASH_CHARS)}.txt`);

/** 覚えた文字。記録がなければ空（初めてとして見る） */
export const recall = (file) => {
  try {
    return readFileSync(file, "utf8");
  } catch {
    return "";
  }
};

export const remember = (file, text) => {
  try {
    mkdirSync(path.dirname(file), { recursive: true });
    writeFileSync(file, text);
  } catch {
    // 覚えられなくても、知らせは出す
  }
};
