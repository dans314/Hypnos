#!/usr/bin/env bash
# One-time setup check for this Mac. Safe to run again at any time.
# It reports what is installed and what is missing. The only thing it installs itself is
# pluginval (into ~/Applications, no admin rights needed), and it asks first unless --yes is given.
#
#   ./scripts/setup-mac.sh          check, and offer to install pluginval
#   ./scripts/setup-mac.sh --yes    check, and install pluginval without asking
set -eu
. "$(dirname "$0")/lib.sh"

PLUGINVAL_VERSION="v1.0.4"
PLUGINVAL_URL="https://github.com/Tracktion/pluginval/releases/download/$PLUGINVAL_VERSION/pluginval_macOS.zip"
ASSUME_YES=0
if [ "${1:-}" = "--yes" ]; then ASSUME_YES=1; fi
problems=0

step "System"
if [ "$(uname -s)" = "Darwin" ]; then
    ok "macOS $(sw_vers -productVersion 2>/dev/null || echo '?') on $(uname -m)"
else
    bad "this script is for macOS (found $(uname -s)); the build works elsewhere but paths differ"
fi

step "Build tools"
if xcode-select -p >/dev/null 2>&1; then
    ok "Xcode command line tools: $(xcode-select -p)"
else
    bad "Xcode command line tools missing. Run:  xcode-select --install"; problems=$((problems + 1))
fi

if command -v git >/dev/null 2>&1; then ok "git $(git --version | awk '{print $3}')"
else bad "git missing (comes with the Xcode command line tools)"; problems=$((problems + 1)); fi

if command -v cmake >/dev/null 2>&1; then
    v="$(cmake --version | head -n 1 | awk '{print $3}')"
    major="${v%%.*}"; rest="${v#*.}"; minor="${rest%%.*}"
    if [ "$major" -gt 3 ] || { [ "$major" -eq 3 ] && [ "$minor" -ge 25 ]; }; then ok "cmake $v"
    else bad "cmake $v is too old (need 3.25+). Run:  brew upgrade cmake"; problems=$((problems + 1)); fi
else
    if command -v brew >/dev/null 2>&1; then bad "cmake missing. Run:  brew install cmake"
    else bad "cmake missing. Install Homebrew (https://brew.sh), then:  brew install cmake"; fi
    problems=$((problems + 1))
fi

if command -v ninja >/dev/null 2>&1; then ok "ninja (faster builds)"
else say "  [--]   ninja not found (optional, faster builds):  brew install ninja"; fi

step "Testing tools"
pv="$(find_pluginval)"
if [ -n "$pv" ]; then
    ok "pluginval: $pv"
else
    say "  [--]   pluginval not found"
    answer="n"
    if [ "$ASSUME_YES" = 1 ]; then answer="y"
    else
        printf '         Download pluginval %s from GitHub into ~/Applications? [y/N] ' "$PLUGINVAL_VERSION"
        read -r answer || answer="n"
    fi
    case "$answer" in
        y|Y|yes)
            tmp="$(mktemp -d)"
            curl -fL --progress-bar -o "$tmp/pluginval.zip" "$PLUGINVAL_URL"
            mkdir -p "$HOME/Applications"
            ditto -x -k "$tmp/pluginval.zip" "$HOME/Applications"
            rm -rf "$tmp"
            pv="$(find_pluginval)"
            if [ -n "$pv" ]; then ok "pluginval installed: $pv"
            else bad "download finished but pluginval.app was not found in ~/Applications"; problems=$((problems + 1)); fi
            ;;
        *) bad "skipped. Get it from https://github.com/Tracktion/pluginval/releases"; problems=$((problems + 1)) ;;
    esac
fi
say "  [ok]   plugincheck is built with the project (scripts/build.sh)"

step "Bitwig Studio and Claude"
if [ -d "/Applications/Bitwig Studio.app" ]; then ok "Bitwig Studio found"
else say "  [--]   Bitwig Studio not in /Applications (fine if it lives elsewhere)"; fi
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3"
ok "plug-in folder: ~/Library/Audio/Plug-Ins/VST3 (builds are copied here)"
if command -v claude >/dev/null 2>&1; then ok "Claude Code: $(command -v claude)"
else say "  [--]   Claude Code not found on PATH (needed for Claude to build and test by itself)"; fi

step "Result"
if [ "$problems" -eq 0 ]; then
    say "  Ready. Next:  ./scripts/build.sh   then   ./scripts/test-all.sh"
else
    say "  $problems thing(s) to fix above, then run this again."
    exit 1
fi
