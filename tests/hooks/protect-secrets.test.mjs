// 秘密情報に触る操作を止める Hook（.claude/hooks/protect-secrets.mjs）のテスト
// 実行：node --test tests/hooks/
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { describe, test } from "node:test";
import { fileURLToPath } from "node:url";

import { findCopyReason, findPathReason, findSecretInText } from "../../.claude/hooks/protect-secrets.mjs";

const ROOT = "C:/work/repo";

describe("protect-secrets", () => {
  test("秘密のファイルを止める", () => {
    for (const p of [".env", "backend/.env", ".env.local", "id_ed25519", "infra/terraform.tfstate",
      "infra/terraform.tfstate.backup", "infra/prod.tfvars", "~/.aws/credentials", "secrets/db.txt"]) {
      assert.notEqual(findPathReason(p, ROOT, ROOT), null, p);
    }
  });
  test("見本や普通のファイルは通す", () => {
    for (const p of ["env.example", "backend/app/main.py", "infra/main.tf", "infra/variables.tf"]) {
      assert.equal(findPathReason(p, ROOT, ROOT), null, p);
    }
  });
  test("鍵らしい文字列を見つける（テストの中では組み立てて書く）", () => {
    assert.notEqual(findSecretInText(`key = ${"AKIA"}${"A".repeat(16)}`), null);
    assert.notEqual(findSecretInText(`-----BEGIN ${"RSA PRIVATE"} KEY-----`), null);
    assert.equal(findSecretInText("password_hash = bcrypt.hash(pw)"), null);
  });
  // infra を丸ごと写すと、名前を書かなくても tfstate（RDS のパスワードが平文で入る）が写る
  test("infra のフォルダ・.terraform・* を写す・固めるコマンドを止める", () => {
    for (const c of [
      "cp -r infra tmp/x",
      "cp -R infra/classic/ tmp/x/",
      "cp -a ./infra/classic tmp/x",
      "cp -f -r infra tmp/x",
      "cp -fr infra tmp/x",
      "cp infra/classic/* tmp/x/",
      "cp -t tmp/x -r infra/classic",
      "cp -r infra/classic/.terraform tmp/x",
      "cd backend && cp -r ../infra ../tmp/x",
      "rsync -a infra/ tmp/x/",
      "tar -czf tmp/x.tgz infra",
      "zip -r tmp/x.zip infra/classic",
      "Copy-Item -Recurse infra tmp/x",
      "Copy-Item -Path infra\\classic -Destination tmp\\x -Recurse",
      "copy-item infra/classic/*.* tmp/x",
      "cpi -r infra tmp/x",
      "Compress-Archive -Path infra -DestinationPath tmp/x.zip",
      "robocopy infra\\classic tmp\\x /E",
      "xcopy infra\\classic tmp\\x /E /I",
      "git status; cp -r infra tmp/x",
      "cp -r .claude/worktrees/DTE-19/infra tmp/x",
    ]) {
      assert.notEqual(findCopyReason(c, ROOT), null, c);
    }
  });
  // 親のフォルダごと写す、引数の書き方を変える、でのすり抜け
  test("infra を含む親のフォルダや、書き方を変えた写すコマンドも止める", () => {
    for (const c of [
      "tar -czf tmp/repo.tgz .",
      "cp -r . tmp/x",
      "cd backend && cp -r .. ../tmp/x",
      "Compress-Archive -Path * -DestinationPath tmp/x.zip",
      "cp -r .claude/worktrees/DTE-19 tmp/x",
      "cp -r .claude/worktrees/* tmp/x",
      "robocopy infra\\classic tmp\\x /E /XF README.md",
      "robocopy infra\\classic tmp\\x /E /XD .git",
      "cp -rt tmp/x infra",
      "Copy-Item backend,infra tmp/x -Recurse",
      "Copy-Item -Path:infra -Destination:tmp/x -Recurse",
      "Copy-Item -Destin tmp/x infra",
      "Copy-Item -LiteralP infra -Destination tmp/x -Recurse",
      "C:\\Windows\\System32\\robocopy.exe infra tmp\\x /E",
      "tar -czf tmp/x.tgz -C infra .",
    ]) {
      assert.notEqual(findCopyReason(c, ROOT), null, c);
    }
    for (const c of [
      "tar -xzf tmp/backup.tgz -C infra/classic",
      "cp -r tests/infra tmp/x",
      "cp infra/classic/main.tf .",
      "Copy-Item -Path:infra/classic/main.tf -Destination:tmp/x",
      "robocopy infra\\classic tmp\\x *.tf /XF README.md",
      "scp -c aes128-ctr tmp/a.txt host:/tmp/",
    ]) {
      assert.equal(findCopyReason(c, ROOT), null, c);
    }
  });
  // パイプで渡す、前置きのコマンド、find -exec、隣の作業場所
  test("パイプ・前置き・find -exec・infra を含むフォルダで写すコマンドも止める", () => {
    const sibling = mkdtempSync(path.join(os.tmpdir(), "hook-secrets-"));
    mkdirSync(path.join(sibling, "infra", "classic"), { recursive: true });
    try {
      for (const c of [
        "Get-ChildItem infra -Recurse | Copy-Item -Destination tmp/x",
        "Get-ChildItem infra/classic | Compress-Archive -DestinationPath tmp/x.zip",
        "gci -Path infra -Recurse | cpi -Destination tmp/x",
        "ls infra/classic | xargs -I{} cp -r infra/classic/{} tmp/x",
        "find infra -type f -exec cp {} tmp/x \\;",
        "find infra -type f | xargs cp -t tmp/x",
        "env cp -r infra tmp/x",
        "command cp -r infra tmp/x",
        "nohup cp -r infra tmp/x",
        "time cp -r infra tmp/x",
        `cp -r ${sibling} tmp/x`,
        "cp -r infra tmp/x 2>&1",
      ]) {
        assert.notEqual(findCopyReason(c, ROOT), null, c);
      }
    } finally {
      rmSync(sibling, { recursive: true, force: true });
    }
    for (const c of [
      "cp tmp/a.tf infra/classic/ 2>/dev/null",
      "cp tmp/a.tf infra/classic/ > tmp/log.txt",
      "Get-ChildItem infra/classic | Select-Object Name",
      "Get-ChildItem infra/classic/*.tf | Copy-Item -Destination tmp/x",
      "Get-ChildItem infra/classic -Filter *.tf | Copy-Item -Destination tmp/x",
      "find infra -name '*.tf' -exec cp {} tmp/x \\;",
      "find infra -type f | wc -l",
      "env FOO=1 node --test tests/hooks/",
    ]) {
      assert.equal(findCopyReason(c, ROOT), null, c);
    }
  });
  test("Hook を動かすと、infra を丸ごと写すコマンドを止め、.tf を選んで写すコマンドは通す", () => {
    const hook = fileURLToPath(new URL("../../.claude/hooks/protect-secrets.mjs", import.meta.url));
    const run = (tool, command) =>
      spawnSync(process.execPath, [hook], {
        input: JSON.stringify({ tool_name: tool, tool_input: { command }, cwd: ROOT }),
        env: { ...process.env, CLAUDE_PROJECT_DIR: ROOT },
        encoding: "utf8",
      });
    const blocked = run("Bash", "cp -r infra tmp/x");
    assert.equal(blocked.status, 2, blocked.stderr);
    assert.match(blocked.stderr, /terraform\.tfstate が一緒に写る/);
    assert.equal(run("PowerShell", "Copy-Item -Recurse infra tmp/x").status, 2);
    assert.equal(run("Bash", "cp infra/classic/*.tf tmp/x/").status, 0);
  });
  test("名前・拡張子で選んで写すコマンドと、写さないコマンドは通す", () => {
    for (const c of [
      "cp infra/classic/main.tf tmp/x/",
      "cp infra/classic/*.tf tmp/x/",
      "cp infra/classic/.terraform.lock.hcl tmp/x/",
      "cp tmp/x/main.tf infra/classic/",
      "Copy-Item infra/classic/ec2.tf -Destination tmp/x",
      "Copy-Item -Path tmp/a.tf -Destination infra/classic",
      "robocopy infra\\classic tmp\\x *.tf",
      "cp -r backend tmp/x",
      "ls infra/classic",
      "terraform -chdir=infra/classic plan",
      "git diff infra",
    ]) {
      assert.equal(findCopyReason(c, ROOT), null, c);
    }
  });
});
