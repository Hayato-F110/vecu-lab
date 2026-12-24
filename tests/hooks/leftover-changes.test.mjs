// マージのあとに、ほかの作業場所に残った「main と同じ中身の、未コミットの変更」を知らせる。
// 本物の Git の一時フォルダを作り、Hook を実際に動かして確かめる。
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

const HOOK = fileURLToPath(new URL("../../.claude/hooks/leftover-changes.mjs", import.meta.url));
const ROOT = fileURLToPath(new URL(`../../tmp/hook-tests-leftover-${process.pid}/`, import.meta.url));

const git = (cwd, ...args) => {
  const r = spawnSync("git", ["-C", cwd, "-c", "user.name=t", "-c", "user.email=t@example.com", ...args], { encoding: "utf8" });
  assert.equal(r.status, 0, r.stderr);
  return r.stdout.trim();
};

/** 元の場所（home）と、別の作業場所（other）。other のコミットを、マージ済み（origin/main）にする */
const setup = (name, merged) => {
  const home = `${ROOT}${name}/home`;
  const other = `${ROOT}${name}/other`;
  mkdirSync(home, { recursive: true });
  git(home, "init", "-q");
  writeFileSync(`${home}/.gitattributes`, "* text=auto eol=lf\n");
  writeFileSync(`${home}/a.md`, "old\n");
  writeFileSync(`${home}/b.md`, "old\n");
  writeFileSync(`${home}/gone.md`, "old\n");
  git(home, "add", ".");
  git(home, "commit", "-q", "-m", "old");
  git(home, "update-ref", "refs/remotes/origin/main", "HEAD");
  git(home, "worktree", "add", "-q", "-b", "work", other);
  const merge = (edit) => {
    edit(other);
    git(other, "add", "-A");
    git(other, "commit", "-q", "-m", "new");
    git(home, "update-ref", "refs/remotes/origin/main", "work");
  };
  const state = `${ROOT}${name}/state`;
  const run = (event = "PostToolUse", cwd = home, env = {}) => {
    const r = spawnSync(process.execPath, [HOOK], {
      input: JSON.stringify({ hook_event_name: event, cwd }),
      encoding: "utf8",
      env: { ...process.env, CLAUDE_PROJECT_DIR: cwd, LEFTOVER_CHANGES_STATE_DIR: state, ...env },
    });
    assert.equal(r.status, 0, r.stderr);
    if (r.stdout === "") return "";
    const out = JSON.parse(r.stdout).hookSpecificOutput;
    assert.equal(out.hookEventName, event);
    return out.additionalContext;
  };
  if (merged) merge(merged);
  return { home, other, merge, run };
};

const change = (place) => {
  writeFileSync(`${place}/a.md`, "new\n");
  writeFileSync(`${place}/日本語 の名前.md`, "added\n");
};

describe("leftover-changes：マージのあとに残った、main と同じ変更を知らせる", () => {
  after(() => rmSync(ROOT, { recursive: true, force: true }));

  test("1・7：別の作業場所からマージし、元の場所に変更と新規（日本語と空白の名前）が残っていれば、場所と名前を知らせる", () => {
    const { home, other, run } = setup("same", change);
    change(home);
    // 作業場所を固定した会話でも、ほかの場所の分が分かる
    for (const [event, cwd] of [
      ["PostToolUse", home],
      ["SessionStart", other],
    ]) {
      const text = run(event, cwd);
      assert.match(text, /same\/home/);
      assert.match(text, /main と同じ中身：a\.md、日本語 の名前\.md（新規）/);
      assert.doesNotMatch(text, /まだ main にない変更/);
      assert.doesNotMatch(text, /same\/other/);
    }
  });
  test("2：残っていなければ、何も出さない", () => {
    assert.equal(setup("clean", change).run(), "");
  });
  test("3：中身が違うファイルは「まだ main にない変更」に分け、消さないと書く", () => {
    const { home, run } = setup("mixed", change);
    change(home);
    writeFileSync(`${home}/b.md`, "working\n");
    writeFileSync(`${home}/draft.md`, "working\n");
    const text = run();
    assert.match(text, /main と同じ中身：a\.md、日本語 の名前\.md（新規）/);
    assert.match(text, /まだ main にない変更（消さない）：b\.md、draft\.md（新規）/);
  });
  test("4：中身が違うファイルだけ（作業中）なら、何も出さない", () => {
    const { home, run } = setup("working", change);
    writeFileSync(`${home}/a.md`, "working\n");
    assert.equal(run(), "");
  });
  test("5：main で消えたファイルが、元の場所でも消えていれば、同じ変更とみなす。main に残るファイルの削除は、違う変更", () => {
    const { home, run } = setup("deleted", (place) => rmSync(`${place}/gone.md`));
    rmSync(`${home}/gone.md`);
    rmSync(`${home}/b.md`);
    const text = run();
    assert.match(text, /main と同じ中身：gone\.md/);
    assert.match(text, /まだ main にない変更（消さない）：b\.md/);
  });
  test("5：コミットの準備をした削除（git rm）も、main で消えていれば同じ変更とみなす", () => {
    const { home, run } = setup("deleted-staged", (place) => rmSync(`${place}/gone.md`));
    git(home, "rm", "-q", "gone.md", "b.md");
    const text = run();
    assert.match(text, /main と同じ中身：gone\.md。/);
    assert.match(text, /まだ main にない変更（消さない）：b\.md。/);
  });
  test("6：改行だけが違う（CRLF）なら、同じ中身とみなす", () => {
    const { home, run } = setup("crlf", change);
    writeFileSync(`${home}/a.md`, "new\r\n");
    assert.match(run(), /main と同じ中身：a\.md/);
  });
  test("コミットの準備をした中身（index）が別にあるファイルは、同じとみなさない", () => {
    const { home, run } = setup("staged", change);
    change(home);
    writeFileSync(`${home}/a.md`, "staged\n");
    git(home, "add", "a.md");
    writeFileSync(`${home}/a.md`, "new\n");
    assert.match(run(), /まだ main にない変更（消さない）：a\.md/);
  });
  test("新しいフォルダの中のファイルも、1つずつ比べる", () => {
    const add = (place) => {
      mkdirSync(`${place}/sub`);
      writeFileSync(`${place}/sub/c.md`, "c\n");
    };
    const { home, run } = setup("folder", add);
    add(home);
    writeFileSync(`${home}/sub/d.md`, "d\n");
    const text = run();
    assert.match(text, /main と同じ中身：sub\/c\.md（新規）/);
    assert.match(text, /まだ main にない変更（消さない）：sub\/d\.md（新規）/);
  });
  test("8：コマンドのあとは、main が変わったときに1回だけ。会話の始めは毎回", () => {
    const { home, merge, run } = setup("once");
    assert.equal(run(), "");
    merge(change);
    change(home);
    assert.notEqual(run(), "");
    assert.equal(run(), "");
    assert.notEqual(run("SessionStart"), "");
    merge((place) => writeFileSync(`${place}/b.md`, "next\n"));
    assert.notEqual(run(), "");
  });
  test("9：Git でない場所・origin/main がない・作業場所のフォルダが消えていても、正常に終わる", () => {
    const { home, other, run } = setup("missing", change);
    assert.equal(run("SessionStart", `${ROOT}nai`), "");
    rmSync(other, { recursive: true, force: true });
    change(home);
    assert.match(run(), /main と同じ中身/);
    // 消えた場所は「調べられなかった」に数えない。数えると、2回目も知らせてしまう
    assert.equal(run(), "");
    git(home, "update-ref", "-d", "refs/remotes/origin/main");
    assert.equal(run("SessionStart"), "");
  });
  test("レビュー1回目の指摘1：その場所のブランチが触ったファイルは、中身が main と同じでも、取り消しの途中なので分ける", () => {
    const { home, run } = setup("revert");
    git(home, "switch", "-q", "-c", "feature");
    writeFileSync(`${home}/a.md`, "feat\n");
    writeFileSync(`${home}/added.md`, "feat\n");
    git(home, "add", "-A");
    git(home, "commit", "-q", "-m", "feat");
    writeFileSync(`${home}/a.md`, "old\n");
    rmSync(`${home}/added.md`);
    assert.equal(run(), "");
  });
  test("レビュー1回目の指摘2：Git が失敗したら、見たことにしない（次のコマンドのあとに、もう一度見る）", () => {
    const { home, run } = setup("fail", change);
    change(home);
    const index = readFileSync(`${home}/.git/index`);
    writeFileSync(`${home}/.git/index`, "broken");
    assert.equal(run(), "");
    writeFileSync(`${home}/.git/index`, index);
    assert.match(run(), /main と同じ中身/);
  });
  test("レビュー1回目の指摘3：コミットの準備をした変更も、案内した方法で元に戻る", () => {
    const { home, run } = setup("staged-same", change);
    writeFileSync(`${home}/a.md`, "new\n");
    git(home, "add", "a.md");
    const text = run();
    assert.match(text, /main と同じ中身：a\.md。/);
    const command = text.match(/git (restore(?: --[a-z]+)*)/)[1].split(" ");
    git(home, ...command, "a.md");
    assert.equal(git(home, "status", "--porcelain"), "");
  });
  test("レビュー1回目の指摘4：Git の管理から外しただけ（git rm --cached）のファイルは、違う変更。名前は1回だけ出す", () => {
    const { home, run } = setup("untrack", change);
    change(home);
    git(home, "rm", "-q", "--cached", "b.md");
    const text = run();
    assert.match(text, /main と同じ中身：a\.md、日本語 の名前\.md（新規）。/);
    assert.match(text, /まだ main にない変更（消さない）：b\.md。/);
  });
  test("レビュー2回目の指摘1：実行の権限だけの変更は、中身が main と同じでも、違う変更", () => {
    const { home, run } = setup("mode", change);
    change(home);
    git(home, "update-index", "--chmod=+x", "b.md");
    assert.match(run(), /まだ main にない変更（消さない）：b\.md。/);
  });
  test("レビュー2回目の指摘2：main の取り込み（マージ）の途中の場所は、見ない", () => {
    const { home, run } = setup("merging", change);
    git(home, "commit", "-q", "--allow-empty", "-m", "own");
    git(home, "merge", "-q", "--no-commit", "--no-ff", "refs/remotes/origin/main");
    assert.notEqual(git(home, "status", "--porcelain"), "");
    assert.equal(run("SessionStart"), "");
  });
  test("レビュー2回目の指摘3：調べられない場所があり続けても、コマンドのあとの知らせは3回まで", () => {
    const { home, other, run } = setup("lasting", change);
    change(home);
    git(other, "switch", "-q", "--orphan", "alone");
    writeFileSync(`${other}/x.md`, "x\n");
    assert.deepEqual([1, 2, 3, 4].map(() => run() !== ""), [true, true, true, false]);
    assert.notEqual(run("SessionStart"), "");
  });
  test("レビュー2回目の指摘3：全体の時間の上限を過ぎたら、知らせずに正常に終わる", () => {
    const { home, run } = setup("limit", change);
    change(home);
    assert.equal(run("SessionStart", home, { LEFTOVER_CHANGES_LIMIT_MS: "1" }), "");
    assert.notEqual(run("SessionStart"), "");
  });
  test("数が多いときは、10件までの名前と、残りの数を出す", () => {
    const many = (place) => {
      for (let i = 10; i < 22; i++) writeFileSync(`${place}/f${i}.md`, "x\n");
    };
    const { home, run } = setup("many", many);
    many(home);
    const text = run();
    assert.match(text, /f19\.md（新規） ほか2件/);
    assert.doesNotMatch(text, /f20\.md/);
  });
});
