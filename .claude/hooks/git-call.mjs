// 命令の中の git を読む部品。守りの Hook が共通で使う（shell-commands.mjs が分けた語を受け取る）。
// -C・--git-dir などの前の指定を飛ばし、サブコマンド・その後ろの語・働く場所を返す（gitCall）。
import { joinPlace, nameOf } from "./shell-commands.mjs";

/**
 * 命令の中の、名前が name のプログラムの位置。なければ -1。前に置いた指定（GH_REPO=cli/gh）は、名前でない。
 * 同じ名前が続くとき（sudo -u git git …）は、後ろを選ぶ
 */
export const commandAt = (words, name) =>
  words.findIndex((w, i) => nameOf(w) === name && !/^\w+=/.test(w) && nameOf(words[i + 1]) !== name);

/** git の、サブコマンドの前に置く、次の語を値に取る指定（--exec-path は = の形だけが値を取る） */
export const GIT_VALUES = ["-C", "-c", "--git-dir", "--work-tree", "--namespace", "--config-env", "--attr-source"];

/**
 * 命令の中の git の呼び出し。なければ null。先頭でなくても見る（timeout 60 git …・xargs git … を見逃さないため）。
 * sub：サブコマンド、args：その後ろの語、configs：-c の値、dir：働く場所、
 * unknown：--git-dir・--work-tree があるか、移動を追えず、どこの設定で動くかを決められない
 */
export const gitCall = ({ words, dir = null, lost = false }) => {
  const at = commandAt(words, "git");
  if (at < 0) return null;
  const call = { sub: undefined, args: [], configs: [], dir, unknown: lost };
  let i = at + 1;
  while ((words[i] ?? "").startsWith("-")) {
    const option = words[i];
    const value = words[i + 1] ?? "";
    if (option === "-C" && value !== "") call.dir = joinPlace(call.dir, value);
    if (option === "-c") call.configs.push(value);
    if (/^--(git-dir|work-tree)(=|$)/.test(option)) call.unknown = true;
    i += GIT_VALUES.includes(option) ? 2 : 1;
  }
  call.sub = words[i];
  call.args = words.slice(i + 1);
  return call;
};
