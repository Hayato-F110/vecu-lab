// このプロジェクトの鍵の置き場所・検査の呼び方に、Hook が合っているかを確かめる。
import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { findCommitRisk } from "../../.claude/hooks/guard-commit.mjs";
import { findDestructive } from "../../.claude/hooks/guard-delete.mjs";
import { findCheckPipe, findLongForeground } from "../../.claude/hooks/guard-long-foreground.mjs";
import { mergeDecision } from "../../.claude/hooks/guard-merge-head.mjs";
import { findCopyReason, findPathReason } from "../../.claude/hooks/protect-secrets.mjs";

const CHECK = "docker compose run --rm dev sh tools/check.sh";

describe("protect-secrets：鍵の置き場所 keys/", () => {
  const reason = (p) => findPathReason(p, "/repo", "/repo");
  for (const p of ["keys/key_1.bin", "./keys", "keys/", "keys/*", "KEYS/key_1.bin", "/work/keys/key_1.bin", "key_12.bin",
    "key_ecu_a_1.bin", "tests/x/key_ecu_b_12.bin", "key_ecu_a_1.new", "KEY_ECU_A_1.BIN",
    "/work/keys/key_*.bin", "key_ecu_a_*.bin", "key_ecu_?_1.new",
    "/work/keys/key_*", "/work/keys/key_ecu_a_1.*", "/work/keys/key_*.b*", "/work/keys/key*.bin"])
    test(`止める：${p}`, () => assert.notEqual(reason(p), null));
  // keys だけの語は、YAML の項目の名前などと区別できないので通す（写すコマンドのときだけ止める）
  for (const p of ["keys", "docs/keys.md", "tests/keys/a.md", "monkeys/a", "tests/gen/key_test.py",
    "tests/integration/key_tool.py", "tests/unit/test_keym.c", "tests/integration/key_*.py", "key_tool"])
    test(`通す：${p}`, () => assert.equal(reason(p), null));
  for (const c of ["cp -r keys tmp/x", "tar -czf tmp/x.tgz keys", "Copy-Item -Recurse keys tmp/x"])
    test(`写すのを止める：${c}`, () => assert.match(String(findCopyReason(c, "/repo", "/repo")), /鍵/));
  test("ほかのフォルダを写すのは通す", () => assert.equal(findCopyReason("cp docs/a.md tmp/a.md", "/repo", "/repo"), null));
});

describe("guard-delete：くり返し・条件の中と、git の指定つき", () => {
  const cases = [
    ["Bash", 'for f in a b; do rm "$f"; done', "rm"],
    ["Bash", "if [ -f x ]; then rm x; fi", "rm"],
    ["Bash", "if true; then :; else rm x; fi", "rm"],
    ["Bash", "clean() { rm x; }", "rm"],
    ["Bash", "/bin/rm x", "rm"],
    ["Bash", "git -C . reset --hard", "git reset --hard"],
    ["Bash", 'git -C "a b" push --force', "git push --force"],
    ["Bash", "git -c a.b=c clean -fd", "git clean"],
    ["Bash", "git --no-pager branch -D x", "git branch -D"],
    ["PowerShell", "Get-ChildItem tmp | ForEach-Object { Remove-Item $_ }", "Remove-Item"],
    ["PowerShell", "foreach ($f in $x) { Remove-Item $f }", "Remove-Item"],
  ];
  for (const [tool, command, label] of cases)
    test(`確認を出す：${command}`, () => assert.equal(findDestructive(command, tool), label));
  for (const command of [
    "for f in a b; do echo $f; done",
    "git -C . status",
    "git -C . branch -d x",
    "git -C . rm --cached x",
    'git commit -m "do rm later"',
    "docker compose run --rm dev true",
  ])
    test(`通す：${command}`, () => assert.equal(findDestructive(command, "Bash"), null));
});

describe("guard-commit：このプロジェクトの検査", () => {
  const checks = [
    CHECK,
    "sh tools/check.sh",
    "bash ./tools/check.sh",
    "docker compose run --rm -e A=1 dev python tests/mutation/mutate.py",
    'docker compose run --rm dev sh -c "sh tools/check.sh"',
    "uv run python tools/quick.py",
    'bash -c "uv run python tools/quick.py"',
    "uv run mypy",
    "uv run vecugen check",
    "ctest --test-dir build",
    "cmake --build build",
    "uv run clang-format --dry-run --Werror a.c",
  ];
  for (const c of checks) {
    test(`「;」でつないだら止める：${c}`, () => assert.notEqual(findCommitRisk(`${c}; git commit -m "DTE-6 x"`, "Bash"), null));
    test(`「&&」なら通す：${c}`, () => assert.equal(findCommitRisk(`${c} && git commit -m "DTE-6 x"`, "Bash"), null));
  }
  for (const c of ["docker compose build dev", "docker compose run --rm dev ls", "uv run vecugen generate", "sh other.sh"])
    test(`検査でないものは「;」でも通す：${c}`, () => assert.equal(findCommitRisk(`${c}; git commit -m "DTE-6 x"`, "Bash"), null));
});

describe("guard-long-foreground：検査をパイプにつながない", () => {
  for (const c of [
    CHECK,
    "sh tools/check.sh",
    "docker compose run --rm dev python tests/mutation/mutate.py",
    "ctest --test-dir build",
    "uv run python tools/quick.py",
    "docker compose run --rm dev python -m pytest tests/integration",
  ])
    test(`止める：${c}`, () => {
      assert.notEqual(findCheckPipe(`${c} | tail -5`), null);
      assert.notEqual(findCheckPipe(`${c} 2>&1 | tail -5`), null);
      assert.equal(findCheckPipe(`${c} > tmp/x.txt 2>&1; echo $?`), null);
    });
  test("検査でないコンテナの命令は、パイプにつないでよい", () =>
    assert.equal(findCheckPipe("docker compose run --rm dev ls build | head"), null));
  test("コミットの前の速い検査も、表では流さない。選ぶだけなら流してよい", () => {
    assert.equal(findLongForeground("uv run python tools/quick.py > tmp/q.txt 2>&1", false), "tools/quick.py");
    assert.equal(findLongForeground("uv run python tools/quick.py --list", false), null);
  });
  test("sh で流す全体の検査も、表では流さない", () => assert.notEqual(findLongForeground("sh tools/check.sh", false), null));
});

describe("guard-merge-head：箇条書きの「実施したテスト」", () => {
  const head = "aaaaaaa1111111111111111111111111111111aa";
  const table = (commit) => `\n\n| コミット | 結果 |\n| --- | --- |\n| ${commit} | OK |\n`;
  test("表がなければ止める", () =>
    assert.equal(mergeDecision({ head, body: "- **実施したテスト**：コミット bbbbbbb、件数 10" }).block, true));
  test("太字でない箇条書きでも止める", () =>
    assert.equal(mergeDecision({ head, body: "- 実施したテスト：コミット bbbbbbb" }).block, true));
  test("表のコミットが違えば止める", () =>
    assert.equal(mergeDecision({ head, body: `- **実施したテスト**：${table("bbbbbbb")}` }).block, true));
  test("表のコミットが同じなら通す", () =>
    assert.equal(mergeDecision({ head, body: `- **実施したテスト**：${table("aaaaaaa")}` }).block, false));
  test("次の箇条書き（NG から OK まで）の表は、実施したテストに数えない", () =>
    assert.equal(
      mergeDecision({ head, body: `- **実施したテスト**：${table("bbbbbbb")}- **NG から OK まで**：${table("aaaaaaa")}` }).block,
      true,
    ));
  test("文書だけの PR は通す", () => assert.equal(mergeDecision({ head, body: "文書だけ。実施したテストはない" }).block, false));
});
