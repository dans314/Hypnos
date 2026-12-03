#!/usr/bin/env bash
# Save the last plugincheck run as the new baseline (tests/baseline).
# Only run this when you have listened in Bitwig and are happy with how the plugin sounds:
# from then on, every check shows whether a change altered the sound.
#
#   ./scripts/accept-baseline.sh
set -eu
. "$(dirname "$0")/lib.sh"

out="$BUILD_DIR/plugincheck"
baseline="$ROOT/tests/baseline"
if ! ls "$out"/*.wav >/dev/null 2>&1; then bad "no plugincheck run to accept: run ./scripts/check.sh first"; exit 2; fi
if grep -q '"quick": true' "$out/report.json" 2>/dev/null; then
    bad "the last run was --quick; run ./scripts/check.sh without --quick, then accept"; exit 1
fi
if grep -q '"fail": true' "$out/report.json" 2>/dev/null; then
    bad "the last run has a FAIL; fix it before accepting it as the baseline"; exit 1
fi

mkdir -p "$baseline"
rm -f "$baseline"/*.wav
n=0
for f in "$out"/*.wav; do
    case "$(basename "$f")" in ._*) continue ;; esac   # macOS metadata twins on exFAT drives
    cp "$f" "$baseline"/
    n=$((n + 1))
done
cp "$out/report.md" "$baseline/accepted-report.md"
ok "baseline saved: $n renders in tests/baseline"
