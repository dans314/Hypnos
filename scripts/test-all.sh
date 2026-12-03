#!/usr/bin/env bash
# The full loop: build, null test, pluginval, plugincheck. This is the "definition of done" in CLAUDE.md.
#
#   ./scripts/test-all.sh            everything
#   ./scripts/test-all.sh --quick    shorter plugincheck renders
#   ./scripts/test-all.sh --no-gui   skip pluginval's window tests
set -u
here="$(dirname "$0")"
gui=""
check_args=""
for arg in ${1+"$@"}; do
    if [ "$arg" = "--no-gui" ]; then gui="--no-gui"; else check_args="$check_args $arg"; fi
done

"$here/build.sh"; b=$?
if [ "$b" -ne 0 ]; then printf '\nRESULT: build failed\n'; exit 1; fi

"$here/null-test.sh"; n=$?
"$here/validate.sh" $gui; v=$?
# shellcheck disable=SC2086
"$here/check.sh" $check_args; c=$?

printf '\n== RESULT\n'
[ "$n" -eq 0 ] && echo "  null test:   every case matches VCV Rack" || echo "  null test:   MISMATCH (code $n)"
[ "$v" -eq 0 ] && echo "  pluginval:   passed" || echo "  pluginval:   FAILED (code $v)"
case "$c" in
    0) echo "  plugincheck: no FAIL (read any WARN lines)" ;;
    1) echo "  plugincheck: FAIL" ;;
    *) echo "  plugincheck: could not run or the plugin crashed" ;;
esac
[ "$n" -eq 0 ] && [ "$v" -eq 0 ] && [ "$c" -eq 0 ] && exit 0
exit 1
