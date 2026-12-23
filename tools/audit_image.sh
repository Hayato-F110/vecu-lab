#!/bin/sh
# イメージの中の部品（apt で入れた道具など）に、公開された脆弱性がないかを Trivy で調べる。
# 流し方：sh tools/audit_image.sh vecu-lab-dev（trivy と python3 が要る）
# 赤にするのは、直した版がある HIGH 以上だけ。直した版がまだないものは、こちらでは直せないので赤にしない。
# 直すべきか待ってよいかが結果だけで分かるように、判定と、CRITICAL か直した版があるものの番号・部品の名前も出す。
# 除外の一覧は持たない。
set -eu
image=$1
folder=$(mktemp -d)

# 1回目：全部を調べて、部品の数・件数・判定を出す。部品が0個なら「調べられていない」とみなして止める
trivy image --scanners vuln --format json --list-all-pkgs --output "$folder/report.json" "$image"
python3 - "$folder/report.json" <<'PY'
import collections
import json
import os
import sys

with open(sys.argv[1], encoding="utf-8") as file:
    results = json.load(file)["Results"]
packages = sum(len(r.get("Packages") or []) for r in results if r.get("Class") == "os-pkgs")
if packages == 0:
    sys.exit("NG 調べられない：イメージの中に、OS の部品が1つも見つからない")
found = [v for r in results for v in r.get("Vulnerabilities") or [] if v["Severity"] in ("CRITICAL", "HIGH")]
count = collections.Counter(v["Severity"] for v in found)
# 下の2回目の --ignore-unfixed も、Status が fixed かどうかで決める（Trivy の公式のソースで確かめた）
fixable = [v for v in found if v["Status"] == "fixed"]
if fixable:
    verdict = f"直す（直した版があるもの {len(fixable)} 件）"
elif found:
    verdict = "直した版待ち（今できることはない。直した版が出たら、この検査が赤になる）"
else:
    verdict = "重大なものはない"
lines = [
    f"判定：{verdict}",
    f"イメージ：OS の部品 {packages} 個。直した版がないものも含めて、"
    f"CRITICAL {count['CRITICAL']} 件・HIGH {count['HIGH']} 件",
]
for v in found:
    if v["Severity"] == "CRITICAL" or v in fixable:
        state = f"直した版 {v.get('FixedVersion', '不明')}" if v in fixable else "直した版待ち"
        lines.append(f"{v['Severity']} {v['VulnerabilityID']}：{v['PkgName']} {v['InstalledVersion']}（{state}）")
# 同じものが2か所で見つかっても1回だけ出す。Markdown の箇条書きにする（まとめのページで行がつながらないように）
text = "\n".join(f"- {line}" for line in dict.fromkeys(lines))
sys.stdout.reconfigure(encoding="utf-8")
print(text, flush=True)
if summary := os.environ.get("GITHUB_STEP_SUMMARY"):
    with open(summary, "a", encoding="utf-8") as file:
        file.write(text + "\n")
PY

# 2回目：直した版がある HIGH 以上があれば赤
trivy image --scanners vuln --severity HIGH,CRITICAL --ignore-unfixed --exit-code 1 "$image"
