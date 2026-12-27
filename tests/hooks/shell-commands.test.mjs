// コマンドの文を読む部品（.claude/hooks/shell-commands.mjs）のテスト（docs/test-plans/DTE-53.md の A・F）
// 実行：node --test tests/hooks/
// 部品の読み方だけを見る。守りの Hook が見逃さないことは、guard-missed-forms.test.mjs で見る。
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import os from "node:os";
import { describe, test } from "node:test";

import { gitCall } from "../../.claude/hooks/git-call.mjs";
import { INNER, OUTER, QUOTED, readCommands } from "../../.claude/hooks/shell-commands.mjs";

const PS = "PowerShell";
const wordsOf = (command, tool) => readCommands(command, tool).map((c) => c.words.join(" "));

/** 表の1行（コマンド、読めるはずの命令の並び、道具）を確かめる */
const check = (rows) => {
  for (const [command, expected, tool = "Bash"] of rows) assert.deepEqual(wordsOf(command, tool), expected, command);
};

describe("A-1 区切り", () => {
  test("区切りの記号ごとに分ける", () => {
    check([
      ["a; b && c || d | e & f\ng", ["a", "b", "c", "d", "e", "f", "g"]],
      ["(a; b); c", ["a", "b", "c"]],
      ["{ a; b; }; c", ["a", "b", "c"]],
      ["if ($x) { a } else { b }", ["$x", "if ($x)", "a", "else", "b"], PS],
      ["find . -exec a {} \\;", ["find . -exec a {} ;"]],
    ]);
  });
  test("$( ) とバッククォートの中を、外の命令より先に読む。外の命令は1つのままで、元の書き方を残す", () => {
    check([
      ["a $(b; c) d", ["b", "c", "a $(b; c) d"]],
      ["x=`b c` d", ["b c", "x=`b c` d"]],
      ['a "1 $(b) 2" d', ["b", "a 1 $(b) 2 d"]],
      ['a "`b`"', ["b", "a `b`"]],
      ["a $(b $(c))", ["c", "b $(c)", "a $(b $(c))"]],
      ["a -m (b c) d", ["b c", "a -m (b c) d"], PS],
    ]);
  });
  test("つなぎ先のファイルは、区切りでも引数でもない", () => {
    check([
      ["a 2>&1 b", ["a b"]],
      ["a &> f b", ["a b"]],
      ["a > f < g b", ["a b"]],
      ["a >| f; b", ["a", "b"]],
      ["a *> f; b", ["a", "b"], PS],
    ]);
  });
  test("行の続きは1つの命令。Windows の改行でも同じ", () => {
    check([
      ["a \\\n  b", ["a b"]],
      ["a \\\r\n  b", ["a b"]],
      ["a `\n  b", ["a b"], PS],
      ["a \\\nb", ["a \\", "b"], PS],
    ]);
  });
  test("つなぎと種類を返す", () => {
    const found = readCommands('a && b "$(c)" | sh -c "d; e"');
    assert.deepEqual(
      found.map((c) => [c.words[0], c.kind, c.ops]),
      [
        ["a", OUTER, []],
        ["c", QUOTED, []],
        ["b", OUTER, ["&&"]],
        ["sh", OUTER, ["|"]],
        ["d", INNER, []],
        ["e", INNER, [";"]],
      ],
    );
  });
});

describe("A-2 文の中の言葉を、命令とみなさない", () => {
  test("引用符・注釈・ヒアストリング・シェルに渡さない heredoc", () => {
    check([
      ["a 'b; c' \"d; e\"", ["a b; c d; e"]],
      ["a $'b\\'; c'", ["a b'; c"]],
      ["a # b; c\nd", ["a", "d"]],
      ["cat <<'E'\nb; c\nE\nd", ["cat", "d"]],
      ["cat <<-E && d\n\tb\n\tE", ["cat", "d"]],
      ["a @'\nb; c\n'@; d", ["a ", "d"], PS],
      ["a <# b; c #> d", ["a d"], PS],
    ]);
  });
  test("<<< のあとの行・終わりのない heredoc・算術の << のあとは、命令として読む", () => {
    check([
      ["cat <<< x\nb", ["cat", "b"]],
      ["cat <<E\nb", ["cat", "b"]],
      ["(( x = 1 << 2 ))\nb", ["(( x = 1 << 2 ))", "b"]],
      ["echo $((1 << 2)); b", ["echo $((1 << 2))", "b"]],
      ['a "閉じない\nb', ["a 閉じない\nb"]],
    ]);
  });
  test("引用符の中の \\ は、Bash では決まった文字の前だけで逃がしになる", () => {
    assert.deepEqual(readCommands('"C:\\Program Files\\x.exe" "\\"\\$"')[0].words, ["C:\\Program Files\\x.exe", '"$']);
    assert.deepEqual(readCommands('"C:\\x\\" "`"y"', PS)[0].words, ["C:\\x\\", '"y']);
  });
  test("文字でない入力・空の入力では、何も返さない", () => {
    for (const command of [undefined, null, 1, "", " \n"]) assert.deepEqual(readCommands(command), []);
  });
});

describe("A-3 ほかのシェルに渡す文の中も読む", () => {
  test("渡し方ごとに、中の命令と、動かすシェルを返す", () => {
    for (const [command, language, tool] of [
      ['bash -c "in"', "Bash"],
      ['bash -lc "in"', "Bash"],
      ['sh -o pipefail -ec "in"', "Bash"],
      ['docker compose run dev sh -c "in"', "Bash"],
      ['pwsh -NoProfile -ExecutionPolicy Bypass -Command "in"', PS],
      ["pwsh -c in", PS],
      ["cmd /c in", "cmd"],
      ["cmd //c in", "cmd"],
      ['eval "in"', "Bash"],
      ['iex "in"', PS, PS],
      ['Invoke-Expression -Command "in"', PS, PS],
      ["bash <<E\nin\nE", "Bash"],
      ["cat <<E | bash\nin\nE", "Bash"],
      ["ssh h <<E\nin\nE", "Bash"],
      ['bash <<< "in"', "Bash"],
      [`bash -c "sh -c 'in'"`, "Bash"],
    ]) {
      const found = readCommands(command, tool).filter((c) => c.words[0] === "in");
      assert.deepEqual(found.map((c) => [c.kind, c.tool]), [[INNER, language]], command);
    }
  });
});

describe("A-4 git の前の指定", () => {
  const git = (command, tool) => gitCall(readCommands(command, tool)[0]);
  test("指定を飛ばして、サブコマンドを読む", () => {
    for (const option of ["-C x", "-c a=b", "--git-dir x", "--work-tree x", "--namespace x", "--config-env a=B",
      "--attr-source HEAD", "--git-dir=x", "--exec-path=/x", "--no-pager", "-P", '-C "a b"', "-C a -c b=c"]) {
      const { sub, args } = git(`git ${option} push x`);
      assert.deepEqual([sub, args], ["push", ["x"]], option);
    }
    // 値を次の語に取らないので、/x がサブコマンドの場所に来る（git は場所を表示して終わる）
    assert.equal(git("git --exec-path /x push").sub, "/x");
  });
  test("どの書き方の git も見つける。先頭でなくてもよい", () => {
    for (const name of ["git", "git.exe", "GIT", '"git"', "/usr/bin/git", '"C:/Program Files/Git/bin/git.exe"',
      '"C:\\Program Files\\Git\\bin\\git.exe"', "timeout 60 git", "xargs git"]) {
      assert.equal(git(`${name} push`)?.sub, "push", name);
    }
    assert.equal(git("& 'C:\\Git\\git.exe' push", PS).sub, "push");
    assert.equal(git("gitk push"), null);
  });
  test("場所と設定を返す", () => {
    assert.deepEqual(git('git -C a -C "b c" -c x=y log').dir, "a/b c");
    assert.deepEqual(git("git -c x=y -c z=1 log").configs, ["x=y", "z=1"]);
    assert.equal(git("git log").unknown, false);
    assert.equal(git("git --git-dir=x log").unknown, true);
  });
});

describe("A-5 場所の移動", () => {
  /** 最後の命令が働く場所。追えなければ "?" */
  const dir = (command, tool) => {
    const last = readCommands(`${command}; end`, tool).at(-1);
    return last.lost ? "?" : last.dir;
  };
  test("移動の命令と、その指定を読む", () => {
    for (const move of ["cd x", "chdir x", "sl x", "pushd x", "Set-Location x", "Push-Location x", "Set-Location -Path x",
      "Set-Location -LiteralPath x", "cd -- x", "cd /d x", "cd 'x'"]) {
      assert.equal(dir(move, PS), "x", move);
    }
    assert.equal(dir('cd "a b"'), "a b");
    assert.equal(dir("cd C:\\a\\b", PS), "C:\\a\\b");
  });
  test("Git Bash の /c/…・~・引数のない cd を、Windows の場所にする", () => {
    assert.equal(dir("cd /c/a"), "c:/a");
    assert.equal(dir("cd ~/a"), `${os.homedir()}/a`);
    assert.equal(dir("cd"), os.homedir());
    assert.equal(dir("cd /usr/x"), "/usr/x");
  });
  test("続けた移動はつなぎ、戻る命令で戻る", () => {
    assert.equal(dir("cd a; cd b"), "a/b");
    assert.equal(dir("cd a; cd C:/b"), "C:/b");
    assert.equal(dir("cd a; pushd b; popd"), "a");
    assert.equal(dir("cd a; cd b; cd -"), "a");
    assert.equal(dir("popd"), "?");
    assert.equal(dir("cd -"), "?");
    assert.equal(dir("popd; cd C:/x"), "C:/x");
  });
  test("かっこ・別のシェル・パイプの中の移動は、外に残さない。{ } と eval と PowerShell の ( ) は残る", () => {
    for (const command of ["(cd a)", "x=$(cd a)", 'bash -c "cd a"', "cd a | b", "cd a & b"]) assert.equal(dir(command), null, command);
    assert.equal(dir("{ cd a; }"), "a");
    assert.equal(dir('eval "cd a"'), "a");
    assert.equal(dir("(cd a)", PS), "a");
  });
});

test("長い文でも、Hook の時間の上限（10秒）よりずっと早く読める", () => {
  const long = "a b;".repeat(25_000);
  for (const command of [long, `x "${long}"`, `cat <<E\n${long}\nE`, "(".repeat(2_000), '$("'.repeat(500)]) {
    const start = performance.now();
    readCommands(command);
    assert.ok(performance.now() - start < 2_000, `${command.slice(0, 10)}：${performance.now() - start} ms`);
  }
});

describe("F-1 読み方は部品1つ", () => {
  const source = (name) => readFileSync(new URL(`../../.claude/hooks/${name}.mjs`, import.meta.url), "utf8");
  const users = ["guard-no-verify", "guard-settings-stash", "guard-delete", "guard-merge-head", "guard-commit",
    "guard-long-foreground", "guard-inline-backslash", "pr-command"]; // prettier-ignore
  test("替えた Hook は部品を使い、git の前の指定・移動の命令の一覧を自分で持たない", () => {
    for (const name of users) {
      const code = source(name).replace(/^\s*(?:\/\/|\*|\/\*).*$/gm, "");
      assert.match(code, /from "\.\/shell-commands\.mjs"/, name);
      assert.doesNotMatch(code, /["|(]--(?:git-dir|work-tree|namespace)["|)]/, name);
      assert.doesNotMatch(code, /["'|](?:set-location|push-location|pushd|popd)["'|]/i, name);
    }
  });
  test("命令ごとに見る Hook は、区切りを自分で読まない", () => {
    for (const name of ["guard-no-verify", "guard-settings-stash", "guard-delete", "guard-merge-head", "guard-commit"]) {
      assert.doesNotMatch(source(name), /AT_COMMAND|HEREDOC|SEPARATORS|const splitCommands/, name);
    }
  });
});
