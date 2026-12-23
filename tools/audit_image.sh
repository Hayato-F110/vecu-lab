#!/bin/sh
# イメージの中の部品（apt で入れた道具など）に、公開された脆弱性がないかを Trivy で調べる。
# 流し方：sh tools/audit_image.sh vecu-lab-dev（trivy と python3 が要る）
# 赤にするのは、直した版がある HIGH 以上だけ。直した版がまだないものは、こちらでは直せないので件数だけを出す。
# 除外の一覧は持たない。
set -eu
image=$1
folder=$(mktemp -d)

# 1回目：全部を調べて、部品の数と件数を出す。部品が0個なら「調べられていない」とみなして止める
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
count = collections.Counter(v["Severity"] for r in results for v in r.get("Vulnerabilities") or [])
text = (
    f"イメージ：OS の部品 {packages} 個。直した版がないものも含めて、"
    f"CRITICAL {count['CRITICAL']} 件・HIGH {count['HIGH']} 件"
)
sys.stdout.reconfigure(encoding="utf-8")
print(text, flush=True)
if summary := os.environ.get("GITHUB_STEP_SUMMARY"):
    with open(summary, "a", encoding="utf-8") as file:
        file.write(text + "\n")
PY

# 2回目：直した版がある HIGH 以上があれば赤
trivy image --scanners vuln --severity HIGH,CRITICAL --ignore-unfixed --exit-code 1 "$image"
