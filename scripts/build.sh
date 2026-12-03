#!/usr/bin/env bash
# Configure (first run downloads JUCE, a few minutes) and build the plugin and plugincheck.
# On macOS the VST3 is copied to ~/Library/Audio/Plug-Ins/VST3 after every build.
#
#   ./scripts/build.sh            Release build
#   ./scripts/build.sh --debug    Debug build (JUCE assertions on; slower audio)
#   ./scripts/build.sh --clap     also build a CLAP (remembered until --no-clap)
#   ./scripts/build.sh --clean    delete this build folder first
set -eu
for arg in ${1+"$@"}; do
    if [ "$arg" = "--debug" ]; then export BUILD_TYPE=Debug; fi
done
. "$(dirname "$0")/lib.sh"

EXTRA=""
for arg in ${1+"$@"}; do
    case "$arg" in
        --debug) ;;
        --clap) EXTRA="$EXTRA -DBUILD_CLAP=ON" ;;
        --no-clap) EXTRA="$EXTRA -DBUILD_CLAP=OFF" ;;
        --clean) rm -rf "$BUILD_DIR" ;;
        *) say "unknown option: $arg"; exit 2 ;;
    esac
done

if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
    GEN="Unix Makefiles"
    command -v ninja >/dev/null 2>&1 && GEN="Ninja"
    step "Configuring ($BUILD_TYPE, $GEN). The first run downloads JUCE."
    # shellcheck disable=SC2086
    cmake -S "$ROOT" -B "$BUILD_DIR" -G "$GEN" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" $EXTRA
elif [ -n "$EXTRA" ]; then
    # shellcheck disable=SC2086
    cmake -S "$ROOT" -B "$BUILD_DIR" $EXTRA
fi

step "Building"
cmake --build "$BUILD_DIR" --config "$BUILD_TYPE" --parallel "$(cpu_count)"

vst3="$(find_vst3)"
step "Built"
if [ -n "$vst3" ]; then ok "VST3: $vst3"; else bad "no VST3 found in $BUILD_DIR"; fi
clap="$(find_clap)"
if [ -n "$clap" ]; then ok "CLAP: $clap"; fi
pc="$(find_plugincheck)"
if [ -n "$pc" ]; then ok "plugincheck: $pc"; fi
if [ "$(uname -s)" = "Darwin" ]; then
    ok "copied to ~/Library/Audio/Plug-Ins/VST3 (Bitwig: reload the plugin, see CLAUDE.md)"
fi
