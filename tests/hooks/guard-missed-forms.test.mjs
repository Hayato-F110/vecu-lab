// 書き方を変えても、守りの Hook が見逃さないことのテスト（docs/test-plans/DTE-53.md の B〜E・G）
// 実行：node --test tests/hooks/
// 1つの表に並べるのは、同じ書き方（かっこ・場所つきの git など）を、どの Hook でも同じように試すため。
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { after, describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { findDestructive } from "../../.claude/hooks/guard-delete.mjs";
import { findDrivePathRisk } from "../../.claude/hooks/guard-inline-backslash.mjs";
import { findCommitRisk } from "../../.claude/hooks/guard-commit.mjs";
import * as mergeHead from "../../.claude/hooks/guard-merge-head.mjs";
import { findSkippedCheck } from "../../.claude/hooks/guard-no-verify.mjs";
import { findStash } from "../../.claude/hooks/guard-settings-stash.mjs";
import { commitPlace } from "../../.claude/hooks/pr-command.mjs";

const { findMerges, run, testedCommits } = mergeHead;
const BASH = "Bash";
const PS = "PowerShell";
const hook = (name) => fileURLToPath(new URL(`../../.claude/hooks/${name}.mjs`, import.meta.url));
/** Hook を実際に動かす */
const start = (name, input) =>
  spawnSync(process.execPath, [hook(name)], {
    input: typeof input === "string" ? input : JSON.stringify(input),
    encoding: "utf8",
  });

/** 表の1行（コマンド、道具）ごとに、1つのテストを作る */
const each = (title, rows, check) => {
  describe(title, () => {
    for (const [command, tool = BASH] of rows) {
      test(`${tool}：${command.replace(/\n/g, "⏎")}`, () => check(command, tool));
    }
  });
};

describe("B guard-no-verify", () => {
  each(
    "B-1 検査を飛ばす指定を、書き方を変えても止める",
    [
      ["(git commit --no-verify -m x)"],
      ["git status & git commit -n -m x"],
      ["/usr/bin/git commit --no-verify"],
      ['"C:/Program Files/Git/bin/git.exe" commit --no-verify'],
      ['"C:\\Program Files\\Git\\bin\\git.exe" commit --no-verify'],
      ["git --git-dir .git commit -n"],
      ["git --work-tree . commit -n -m x"],
      ["git --namespace x commit -n"],
      ["cat <<< x\ngit commit --no-verify"],
      ['bash -c "git commit --no-verify"'],
      ["bash <<'EOF'\ngit commit -n\nEOF"],
      ["$(git commit -n)"],
      ["echo `git commit -n`"],
      ['git commit "--no-verify"'],
      ["git commit --no-verif"],
      ["git commit --no-veri"],
      ["git commit -m x \\\n  --no-verify"],
      ["git commit -m x `\n  --no-verify", PS],
      ["if ($true) { git commit --no-verify }", PS],
      ["& git commit --no-verify", PS],
      ['& "C:\\Program Files\\Git\\bin\\git.exe" commit --no-verify', PS],
      ["git push --no-verify"],
      ["(git push --no-verify)"],
      ["git merge --no-verify x"],
      ["git pull --no-verify"],
      ["git merge --squash --no-verify x"],
      ["git pull -t --no-verify"],
      ["git commit -an"],
      ["git commit -vn"],
      ["git commit -anm x"],
      ["git commit --no-gpg-sign"],
      ["git commit --no-gpg"],
      ["timeout 60 git commit --no-verify"],
      ["git commit -m $(date) --no-verify"],
    ],
    (command, tool) => assert.notEqual(findSkippedCheck(command, tool), null),
  );
  each(
    "B-2 設定で飛ばす形も止める",
    [
      ["git -c commit.gpgsign=false commit -m x"],
      ["git -c commit.gpgSign=false commit -m x"],
      ['git -c "commit.gpgsign=false" commit -m x'],
      ["git -c core.hooksPath=/dev/null commit -m x"],
      ["git -c core.hookspath= push"],
    ],
    (command, tool) => assert.notEqual(findSkippedCheck(command, tool), null),
  );
  each(
    "B-3 飛ばさないものは通す",
    [
      ['git commit -m "--no-verify"'],
      ['git commit -m "-n"'],
      ['git commit --message "--no-verify"'],
      ['git commit -am "-n"'],
      ["git commit -mn"],
      ["git commit -uno -m x"],
      ['git commit -m "説明 --no-verify"'],
      ['git log --grep "--no-verify"'],
      ['git grep -e "--no-verify"'],
      ["git log -n 3"],
      ["git push -n"],
      ["git commit -m x -- -n"],
      ["git -c user.name=t commit -m x"],
      ["git -c core.hooksPath=/dev/null log"],
      ["cat > tmp/a.md <<'EOF'\ngit commit --no-verify は使わない\nEOF"],
      ["git commit -m @'\n--no-verify は使わない\n'@", PS],
    ],
    (command, tool) => assert.equal(findSkippedCheck(command, tool), null),
  );
});

describe("C guard-settings-stash（リポジトリを2つ作って、実際に動かす）", () => {
  const work = mkdtempSync(path.join(os.tmpdir(), "hook-missed-"));
  after(() => rmSync(work, { recursive: true, force: true }));
  const place = (name) => path.join(work, name).replace(/\\/g, "/");
  for (const name of ["dirty", "clean", "dirty two", "clean two"]) {
    mkdirSync(path.join(work, name, ".claude"), { recursive: true });
    writeFileSync(path.join(work, name, ".claude", "settings.json"), "{}\n");
    for (const args of [["init", "-q"], ["add", "."], ["commit", "-q", "-m", "init"]]) {
      spawnSync("git", ["-c", "user.name=t", "-c", "user.email=t@example.com", ...args], { cwd: place(name) });
    }
    if (name.startsWith("dirty")) {
      writeFileSync(path.join(work, name, ".claude", "settings.json"), '{"changed":true}\n');
    }
  }
  const status = (cwd, command, tool) =>
    start("guard-settings-stash", { tool_name: tool, tool_input: { command }, cwd: place(cwd) }).status;
  const moves = [
    ["cd DIR; git stash"],
    ["chdir DIR; git stash", PS],
    ["sl DIR; git stash", PS],
    ["pushd DIR; git stash"],
    ["Set-Location DIR; git stash", PS],
    ["Push-Location DIR; git stash", PS],
    ["Set-Location -Path DIR; git stash", PS],
    ["Set-Location -LiteralPath DIR; git stash", PS],
    ["cd -- DIR; git stash"],
    ['cd "DIR two"; git stash'],
    ['git -C "DIR two" stash'],
    ['bash -c "cd DIR && git stash"'],
    ['sh -ec "cd DIR; git stash"'],
    ["bash <<'EOF'\ncd DIR\ngit stash\nEOF"],
  ];
  each("C-1 移った先の変更で止める", moves, (command, tool) =>
    assert.equal(status("clean", command.replaceAll("DIR", place("dirty")), tool), 2),
  );
  each("C-1 移った先に変更がなければ通す", moves, (command, tool) =>
    assert.equal(status("dirty", command.replaceAll("DIR", place("clean")), tool), 0),
  );
  each(
    "C-2 戻る命令・外に残らない移動のあとは、今いる場所の変更で止める",
    [
      ["(cd DIR); git stash"],
      ['bash -c "cd DIR"; git stash'],
      ["pushd DIR; popd; git stash"],
      ["Push-Location DIR; Pop-Location; git stash", PS],
      ["cd DIR; cd -; git stash"],
      ["cd DIR | cat; git stash"],
      ["popd; git stash"],
    ],
    (command, tool) => assert.equal(status("dirty", command.replaceAll("DIR", place("clean")), tool), 2),
  );
  test("E-4 正規の操作は通す", () => {
    assert.equal(status("dirty", "git stash list", BASH), 0);
    assert.equal(status("dirty", "git status", BASH), 0);
  });
});

describe("D guard-delete", () => {
  each(
    "D-1 消す操作・履歴の書き換えを、書き方を変えても見つける",
    [
      ["git --namespace x push --force"],
      ["git --exec-path=/x reset --hard"],
      ["git --config-env a.b=HOME reset --hard"],
      ['"git" reset --hard'],
      ['"C:/Program Files/Git/bin/git.exe" reset --hard'],
      ['& "C:\\Program Files\\Git\\bin\\git.exe" reset --hard', PS],
      ['eval "git reset --hard"'],
      ['iex "git reset --hard"', PS],
      ['git push origin "+main"'],
      ["git push origin x \\\n  --force"],
      ["git push origin x `\n  --force", PS],
      ["git reset --har"],
      ['git push "--force"'],
      ["git push --force-w"],
      ['git reset "--hard"'],
      ["cat <<< x\ngit reset --hard"],
      ["timeout 60 rm x"],
      ['pwsh -NoProfile -Command "Remove-Item x"'],
      ["cat <<EOF | bash\nrm x\nEOF"],
      ["bash <<< 'rm x'"],
    ],
    (command, tool) => assert.notEqual(findDestructive(command, tool), null),
  );
  each(
    "D-2 文の中の言葉と、承認の要らない操作は通す",
    [
      ['git commit -m "a; rm x"'],
      ['git commit -m "git reset --hard は使わない"'],
      ["git branch -d x"],
      ["git push origin --delete x"],
      ["git worktree remove ../x"],
      ["git commit -F - <<'EOF'\nrm x\nEOF"],
      ["grep -rn 'x' . | grep rm"],
      ["git push -u origin feature/x"],
    ],
    (command, tool) => assert.equal(findDestructive(command, tool), null),
  );
});

describe("D guard-merge-head・pr-command", () => {
  each(
    "D-3 push のあとのマージを、書き方を変えても見つける",
    [
      ["git --git-dir x push && gh pr merge 1"],
      ["git --work-tree x push; gh pr merge 1"],
      ["/usr/bin/git push && gh pr merge 1"],
      ['"git" push && gh pr merge 1'],
      ["timeout 60 git push; gh pr merge 1"],
      ['bash -c "git push"; gh pr merge 1'],
    ],
    (command, tool) => assert.deepEqual(findMerges(command, tool).map((m) => m.pushBefore), [true]),
  );
  test("D-3 $( ) の中のマージも見つける", () => {
    assert.equal(findMerges("x=$(gh pr merge 5)").length, 1);
  });
  test("D-4 表のセルに \\| があっても、コミットを読む", () => {
    const table = (commit) =>
      `### 実施したテスト\n\n| コマンド | コミット |\n| --- | --- |\n| \`a \\| b\` | ${commit} |\n`;
    assert.deepEqual(testedCommits(table("abcdef1")), ["abcdef1"]);
    const decide = (head) =>
      run({ tool_input: { command: "gh pr merge 1" } }, () => ({ headRefOid: head, body: table("abcdef1") })).block;
    assert.equal(decide("abcdef1234"), false); // E-4 正規のマージは通る
    assert.equal(decide("1234567890"), true);
  });
  test("D-5 git の前の指定・場所の移動があっても、コミットの場所を読む", () => {
    assert.equal(commitPlace("git --git-dir x commit", "C:/r"), "c:/r");
    assert.equal(commitPlace("git --work-tree x commit", "C:/r"), "c:/r");
    assert.equal(commitPlace("chdir x; git commit", "C:/r", PS), "c:/r/x");
    assert.equal(commitPlace('bash -c "git commit -m x"', "C:/r"), "c:/r");
    assert.equal(commitPlace("git log", "C:/r"), null);
  });
  test("E-3 残り時間がなければ、PR を読まずに止める", () => {
    let now = 0;
    let calls = 0;
    const slow = () => {
      calls += 1;
      now += 7_000;
      return { headRefOid: "abcdef1234", body: "" };
    };
    const view = mergeHead.withinLimit(slow, 12_000, () => now);
    const input = { tool_input: { command: "gh pr merge 1; gh pr merge 2; gh pr merge 3" } };
    assert.equal(run(input, view).block, true);
    assert.equal(calls, 2);
    now = 0;
    assert.equal(run({ tool_input: { command: "gh pr merge 1" } }, mergeHead.withinLimit(slow, 12_000, () => now)).block, false);
  });
});

describe("E-2 壊れた入力では、守る側に倒す", () => {
  const broken = "{not json";
  test("guard-no-verify・guard-settings-stash は止める", () => {
    assert.equal(start("guard-no-verify", broken).status, 2);
    assert.equal(start("guard-settings-stash", broken).status, 2);
  });
  test("guard-delete は確認を出す", () => {
    const { status, stdout } = start("guard-delete", broken);
    assert.equal(status, 0);
    assert.equal(JSON.parse(stdout).hookSpecificOutput.permissionDecision, "ask");
  });
  test("guard-merge-head は、merge の文字があれば止め、なければ通す", () => {
    assert.equal(start("guard-merge-head", "{gh pr merge").status, 2);
    assert.equal(start("guard-merge-head", broken).status, 0);
  });
  test("E-4 正規の操作は、どの Hook も通す", () => {
    for (const command of ["git commit -m x", "git push -u origin feature/x", "git status && git diff"]) {
      for (const name of ["guard-no-verify", "guard-settings-stash", "guard-delete", "guard-merge-head"]) {
        const { status, stdout } = start(name, { tool_name: BASH, tool_input: { command }, cwd: process.cwd() });
        assert.deepEqual([status, stdout], [0, ""], `${name}：${command}`);
      }
    }
  });
});

describe("G 前から止めていた形を、これからも止める", () => {
  each(
    "G-1 stash",
    [
      ["timeout 60 git stash"],
      ["nice git stash"],
      ["echo x | xargs git stash"],
      ["find . -exec git stash \\;"],
      ["function f { git stash; }"],
      ["f() { git stash; }"],
      ["x=`git stash`"],
      ["cat <<EOF | bash\ngit stash\nEOF"],
      ["docker compose exec -T dev bash <<EOF\ngit stash\nEOF"],
      ["ssh h <<EOF\ngit stash\nEOF"],
      ["let x=1<<2\ngit stash"],
      ["(( x = 1 << 2 ))\ngit stash"],
      ["cat <<EOF\ngit stash"],
      ["git stash save $(date) -a"],
      ["if ($true) { git stash }", PS],
      ["case x in a) git stash;; esac"],
    ],
    (command, tool) => assert.notEqual(findStash(command, tool), null),
  );
  each(
    "G-1 マージ",
    [["timeout 60 gh pr merge 5"], ["if ($true) { gh pr merge 5 }", PS]],
    (command, tool) => assert.equal(findMerges(command, tool).length, 1),
  );
  each(
    "G-2 消す操作",
    [
      ["x=`git reset --hard`"],
      ['echo "$(rm x)"'],
      ['docker compose run --rm dev sh -c "rm -rf build"'],
      ["find . -exec rm {} \\;"],
      ["find . -name x -print0 | xargs -0 rm"],
      ["cmd /c del x"],
      ["cmd /c rmdir /s x"],
      ["cmd /c rmdir /s x", PS],
      ["rm x", PS],
      ["{ rm x; }"],
      ["for f in a b; do rm $f; done"],
      ["X=1 sudo rm x"],
      ["/bin/rm x"],
      ["git push x@{u} --force", PS],
      ["git push $(x) --force"],
      ["bash <<EOF\nrm x\nEOF"],
    ],
    (command, tool) => assert.notEqual(findDestructive(command, tool), null),
  );
  test("G-3 前から通していた形を、これからも通す", () => {
    assert.equal(findDrivePathRisk("python x.py < /c/a.txt"), null);
    assert.equal(findCommitRisk('docker compose run dev sh -c "cd /work && git status"', BASH), null);
    assert.equal(findMerges("cd C:\\repo; gh pr merge 5", PS)[0].dir, "C:\\repo");
  });
});
