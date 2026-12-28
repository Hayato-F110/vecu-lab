// 設定を退避する git stash を止める Hook（.claude/hooks/guard-settings-stash.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { findStash, stashDecision } from "../../.claude/hooks/guard-settings-stash.mjs";

const isStashAway = (command) => findStash(command) !== null;

describe("guard-settings-stash", () => {
  const changed = [" M .claude/settings.json"];
  test("退避する git stash を見分ける", () => {
    for (const c of ["git stash", "git stash push -u", "git stash save x", "git stash -u", "git stash -p",
      "git -C ../x stash push", "git status && git stash"]) {
      assert.equal(isStashAway(c), true, c);
    }
  });
  test("退避しない操作は stash と見なさない", () => {
    for (const c of ["git stash list", "git stash show -p", "git stash apply abc", "git stash pop",
      "git status", 'git commit -m "git stash を使わない"']) {
      assert.equal(isStashAway(c), false, c);
    }
  });
  test(".claude/ に未コミットの変更があれば止める", () => {
    assert.notEqual(stashDecision("git stash push -u", changed), null);
  });
  test(".claude/ に変更がなければ通す", () => {
    assert.equal(stashDecision("git stash push -u", []), null);
  });
  test("退避しない操作は、変更があっても通す", () => {
    assert.equal(stashDecision("git stash list", changed), null);
  });
  test("場所つきの git・かっこ・git の前の値つきの指定でも、退避の stash を見分ける", () => {
    for (const c of ["/usr/bin/git stash", '"C:\\Program Files\\Git\\bin\\git.exe" stash', "(git stash -u)",
      "echo $(git stash)", "{ git stash; }", "git --git-dir x stash", "git --work-tree x stash push"]) {
      assert.equal(isStashAway(c), true, c);
    }
    assert.equal(isStashAway("git --git-dir stash list"), false);
  });
  test("stash が働く場所（-C の値・直前の cd）を取り出す", () => {
    assert.equal(findStash("git -C ../x stash push").dirs[0], "../x");
    assert.equal(findStash("cd ../y && git stash").dirs[0], "../y");
    assert.equal(findStash("git stash").dirs[0], null);
    assert.equal(findStash("git stash list"), null);
  });
  test("-a・--all は、変更が見えなくても止める（Git の対象外の設定も退避するため）", () => {
    for (const c of ["git stash -a", "git stash --all", "git stash push --all -m x"]) {
      assert.notEqual(stashDecision(c, []), null, c);
    }
  });
  test("1つのコマンドに stash が2つあれば、あとの -a も見る", () => {
    assert.notEqual(stashDecision("git stash; git stash -a", []), null);
  });
  test("-C は直前の cd の先から読み、いくつあればつなぐ", () => {
    assert.equal(findStash("cd a && git -C b stash").dirs[0], "a/b");
    assert.equal(findStash("git -C a -C b stash").dirs[0], "a/b");
    assert.equal(findStash("cd a && git -C C:/x stash").dirs[0], "C:/x");
  });
  test("--git-dir・--work-tree は場所を決められないので、いつも止める", () => {
    for (const c of ["git --git-dir=../x/.git --work-tree=../x stash", "git --work-tree ../x stash", "git --git-dir x stash"]) {
      assert.notEqual(stashDecision(c, []), null, c);
    }
  });
  test("& で裏に回した次の git stash も見る", () => {
    assert.equal(isStashAway("git status & git stash"), true);
    assert.equal(isStashAway("echo x &git stash"), true);
    assert.equal(isStashAway("git status 2>&1 && git log"), false);
  });
  test("--all の省略形（--al・--a）も -a とみなす", () => {
    for (const c of ["git stash push --al", "git stash --a"]) {
      assert.notEqual(stashDecision(c, []), null, c);
    }
    assert.equal(stashDecision("git stash push --keep-index", []), null);
  });
  describe("実際に動かす", () => {
    const hook = fileURLToPath(new URL("../../.claude/hooks/guard-settings-stash.mjs", import.meta.url));
    const work = mkdtempSync(path.join(os.tmpdir(), "hook-stash-"));
    after(() => rmSync(work, { recursive: true, force: true }));
    const git = (dir, ...args) =>
      spawnSync("git", ["-C", dir, "-c", "user.name=t", "-c", "user.email=t@example.com", ...args], {
        encoding: "utf8",
      });
    const dirty = path.join(work, "dirty");
    const clean = path.join(work, "clean");
    for (const dir of [dirty, clean]) {
      mkdirSync(path.join(dir, ".claude"), { recursive: true });
      mkdirSync(path.join(dir, "backend"), { recursive: true });
      writeFileSync(path.join(dir, ".claude", "settings.json"), "{}\n");
      writeFileSync(path.join(dir, "backend", "a.txt"), "a\n");
      git(dir, "init", "-q");
      git(dir, "add", ".");
      git(dir, "commit", "-q", "-m", "init");
    }
    writeFileSync(path.join(dirty, ".claude", "settings.json"), '{"changed":true}\n');
    const run = (cwd, command, raw) =>
      spawnSync(process.execPath, [hook], {
        input: raw ?? JSON.stringify({ tool_name: "Bash", tool_input: { command }, cwd }),
        encoding: "utf8",
      }).status;
    test("作業の場所がサブフォルダでも、.claude/ の変更を見つけて止める", () => {
      assert.equal(run(path.join(dirty, "backend"), "git stash"), 2);
    });
    test("-C・cd で別の場所の stash を呼ぶと、その場所の変更で止める", () => {
      assert.equal(run(clean, `git -C ${dirty.replace(/\\/g, "/")} stash`), 2);
      assert.equal(run(clean, `cd ${dirty.replace(/\\/g, "/")} && git stash`), 2);
    });
    test("変更のない場所では通す", () => {
      assert.equal(run(clean, "git stash"), 0);
      assert.equal(run(path.join(clean, "backend"), "git stash"), 0);
    });
    test("入力が読めないなど Hook が失敗したら、止める側に倒す", () => {
      assert.equal(run(clean, "", "{not json"), 2);
    });
  });
});
