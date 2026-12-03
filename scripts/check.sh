#!/usr/bin/env bash
# Render test signals through the built VST3 with plugincheck and report problems.
# Results: build/<type>/plugincheck/report.md plus a WAV of every render.
# If tests/baseline holds an accepted run, every WAV is compared with it.
#
#   ./scripts/check.sh                     full check
#   ./scripts/check.sh --quick             shorter renders
#   ./scripts/check.sh --set "Mode=1"      hold a parameter (name or index, value 0..1); repeatable
#
# Exit code: 0 no FAIL, 1 at least one FAIL, 2 could not run.
set -eu
. "$(dirname "$0")/lib.sh"

pc="$(find_plugincheck)"
if [ -z "$pc" ]; then bad "plugincheck not built: run ./scripts/build.sh"; exit 2; fi
vst3="$(find_vst3)"
if [ -z "$vst3" ]; then bad "no built VST3: run ./scripts/build.sh"; exit 2; fi

out="$BUILD_DIR/plugincheck"
baseline="$ROOT/tests/baseline"

quick=0
for arg in ${1+"$@"}; do
    if [ "$arg" = "--quick" ]; then quick=1; fi
done

step "plugincheck: $(basename "$vst3")"
set +e
if [ "$quick" = 1 ] && ls "$baseline"/*.wav >/dev/null 2>&1; then
    say "  (quick run: renders are shorter, so no comparison with the baseline)"
    "$pc" "$vst3" --out "$out" ${1+"$@"}
elif ls "$baseline"/*.wav >/dev/null 2>&1; then
    "$pc" "$vst3" --out "$out" --baseline "$baseline" ${1+"$@"}
else
    "$pc" "$vst3" --out "$out" ${1+"$@"}
fi
status=$?
set -e

case "$status" in
    0) ok "no FAIL. Read WARN lines above; report: $out/report.md" ;;
    1) bad "at least one FAIL; report: $out/report.md" ;;
    *) bad "plugincheck could not run, or the plugin crashed (see the last 'running:' line above)" ;;
esac
exit "$status"
