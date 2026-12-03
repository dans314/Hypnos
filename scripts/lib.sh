# Shared helpers for the scripts in this folder. Sourced, not run.
# Written for the bash 3.2 that ships with macOS: no associative arrays, no mapfile.

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="$ROOT/build/$BUILD_TYPE"

say()  { printf '%s\n' "$*"; }
ok()   { printf '  [ok]   %s\n' "$*"; }
bad()  { printf '  [!!]   %s\n' "$*"; }
step() { printf '\n== %s\n' "$*"; }

cpu_count() { getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4; }

# The built VST3 bundle (a folder ending in .vst3), or nothing.
find_vst3() {
    find "$BUILD_DIR" -maxdepth 5 -type d -name '*.vst3' ! -name '._*' -path '*_artefacts/*/VST3/*' \
        -not -path '*/_deps/*' 2>/dev/null | head -n 1
}

# The built CLAP (only when building with --clap), or nothing.
find_clap() {
    find "$BUILD_DIR" -maxdepth 5 -name '*.clap' ! -name '._*' -path '*_artefacts/*' -not -path '*/_deps/*' 2>/dev/null | head -n 1
}

find_plugincheck() {
    local p="$BUILD_DIR/tools/plugincheck/plugincheck_artefacts/$BUILD_TYPE/plugincheck"
    if [ -x "$p" ]; then echo "$p"; return; fi
    find "$BUILD_DIR/tools/plugincheck" -maxdepth 4 -type f -name plugincheck -perm -u+x 2>/dev/null | head -n 1
}

find_pluginval() {
    if [ -n "${PLUGINVAL:-}" ] && [ -x "$PLUGINVAL" ]; then echo "$PLUGINVAL"; return; fi
    local c
    for c in "/Applications/pluginval.app/Contents/MacOS/pluginval" \
             "$HOME/Applications/pluginval.app/Contents/MacOS/pluginval"; do
        if [ -x "$c" ]; then echo "$c"; return; fi
    done
    command -v pluginval 2>/dev/null || true
}
