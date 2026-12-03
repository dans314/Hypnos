#!/usr/bin/env bash
# Run pluginval on the built VST3: loading, threading, state, automation, bus layouts, editor.
#
#   ./scripts/validate.sh                 strictness 5 (everyday)
#   STRICTNESS=10 ./scripts/validate.sh   the full set, before you share the plugin
#   ./scripts/validate.sh --no-gui        skip the tests that open the plugin window
set -eu
. "$(dirname "$0")/lib.sh"
for arg in ${1+"$@"}; do
    if [ "$arg" = "--no-gui" ]; then NO_GUI=1; fi
done

pv="$(find_pluginval)"
if [ -z "$pv" ]; then bad "pluginval not found: run ./scripts/setup-mac.sh"; exit 2; fi
vst3="$(find_vst3)"
if [ -z "$vst3" ]; then bad "no built VST3: run ./scripts/build.sh"; exit 2; fi

log="$BUILD_DIR/pluginval.log"
step "pluginval, strictness ${STRICTNESS:-5}: $(basename "$vst3")"
set +e
if [ "${NO_GUI:-0}" = "1" ]; then
    "$pv" --strictness-level "${STRICTNESS:-5}" --skip-gui-tests --validate "$vst3" > "$log" 2>&1
else
    "$pv" --strictness-level "${STRICTNESS:-5}" --validate "$vst3" > "$log" 2>&1
fi
status=$?
set -e

grep -E '!!!|FAILED' "$log" | head -n 40 || true
tail -n 3 "$log"
if [ "$status" -eq 0 ]; then ok "pluginval passed (log: $log)"
else bad "pluginval FAILED with code $status (full log: $log)"; fi
exit "$status"
