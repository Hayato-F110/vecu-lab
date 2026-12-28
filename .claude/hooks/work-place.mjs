// 命令の名前と、働く場所を読む部品（shell-commands.mjs が分けた語を受け取る）。
// cd・Push-Location・popd などの移動と、export で決めた設定を追う。シェルが分かれると、Place を写して渡す。
import os from "node:os";

/** 場所や .exe・.cmd を外した、命令の名前（小文字） */
export const nameOf = (word) =>
  String(word ?? "")
    .replace(/\\/g, "/")
    .split("/")
    .pop()
    .toLowerCase()
    .replace(/\.(exe|cmd)$/, "");

const MOVES = new Set(["cd", "chdir", "sl", "set-location", "pushd", "push-location"]);
const PUSHES = new Set(["pushd", "push-location"]);
const POPS = new Set(["popd", "pop-location"]);
export const isMove = (word) => MOVES.has(nameOf(word)) || POPS.has(nameOf(word));

const isAbsolute = (place) => /^(?:[A-Za-z]:)?[\\/]/.test(place);
/** Git Bash の /c/… は c:/…、~ は自分のフォルダにする（そのまま渡すと、場所が見つからないため） */
const plainPlace = (place) => {
  const drive = place.match(/^\/([a-zA-Z])(\/.*)?$/);
  if (drive) return `${drive[1]}:${drive[2] ?? "/"}`;
  return /^~(?=[\\/]|$)/.test(place) ? os.homedir() + place.slice(1) : place;
};
/** 場所をつなぐ（あとが絶対の場所なら、あとだけ） */
export const joinPlace = (base, next) => {
  const place = plainPlace(next);
  return base === null || isAbsolute(place) ? place : `${base}/${place}`;
};

const LOST = { dir: null, lost: true };
/**
 * 今いる場所。here.dir が null なら、コマンドを始めた場所。here.lost は、戻った先が分からない。
 * env は、export・$env: で決めた設定（名前 → 値）。書き換えずに作り直すので、命令ごとに渡してよい
 */
export class Place {
  constructor({ here, last, pushed, env } = { here: { dir: null, lost: false }, last: LOST, pushed: [], env: {} }) {
    this.here = here;
    this.last = last;
    this.pushed = [...pushed];
    this.env = env;
  }
  copy() {
    return new Place(this);
  }
  go(next) {
    this.last = this.here;
    this.here = next;
  }
  /** target へ移る。分からない場所からの相対の移動は、分からないまま */
  enter(target) {
    this.go({ dir: joinPlace(this.here.dir, target), lost: this.here.lost && !isAbsolute(plainPlace(target)) });
  }
  /** 移動の命令なら、場所を変える */
  follow(words) {
    const name = nameOf(words[0]);
    if (POPS.has(name)) this.go(this.pushed.pop() ?? LOST);
    if (!MOVES.has(name)) return;
    const target = words.slice(1).find((w) => w === "-" || (!w.startsWith("-") && w.toLowerCase() !== "/d"));
    if (PUSHES.has(name)) this.pushed.push(this.here);
    if (target === undefined) this.go(PUSHES.has(name) ? LOST : { dir: os.homedir(), lost: false });
    else if (target === "-") this.go(this.last);
    else this.enter(target);
  }
  /** 設定の命令（export A=1・unset A・$env:A = 1）なら、覚える */
  remember(words) {
    if (words[0] === "export" || words[0] === "unset") {
      for (const word of words.slice(1)) {
        const [, name, value] = word.match(/^(\w+)(?:=(.*))?$/s) ?? [];
        if (name !== undefined && (words[0] === "unset" || value !== undefined)) this.env = { ...this.env, [name]: value };
      }
    }
    const [, name, value] = (words[0] ?? "").match(/^\$env:(\w+)(?:=(.*))?$/is) ?? [];
    if (name === undefined) return;
    if (value) this.env = { ...this.env, [name.toUpperCase()]: value };
    else if (value === "" || words[1] === "=") this.env = { ...this.env, [name.toUpperCase()]: words[value === "" ? 1 : 2] };
  }
}
