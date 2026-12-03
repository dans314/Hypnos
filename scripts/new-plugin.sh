#!/usr/bin/env bash
# Start a new plugin project from this template: copies it (without builds or baselines)
# to a new folder and starts a git history there, so every change Claude makes can be undone.
#
#   ./scripts/new-plugin.sh ~/Music/Plugins/TapeDelay
set -eu
. "$(dirname "$0")/lib.sh"

dest="${1:-}"
if [ -z "$dest" ]; then say "usage: ./scripts/new-plugin.sh <new folder>"; exit 2; fi
if [ -e "$dest" ]; then say "already exists: $dest"; exit 2; fi

mkdir -p "$dest"
# COPYFILE_DISABLE and the '._*' exclude keep macOS metadata twins (exFAT drives) out of the copy.
COPYFILE_DISABLE=1 tar -C "$ROOT" --exclude ./build --exclude ./tests/baseline --exclude ./.git \
    --exclude ./prd.md --exclude ./.claude/settings.local.json --exclude '._*' --exclude .DS_Store \
    -cf - . | tar -C "$dest" -xf -
dest="$(cd "$dest" && pwd)"

if command -v git >/dev/null 2>&1; then
    git -C "$dest" init -q
    git -C "$dest" add -A
    if git -C "$dest" commit -q -m "Start from vst-starter-kit" 2>/dev/null; then
        ok "git history started"
    else
        say "  [--]   git could not commit (set git config --global user.name / user.email); files are staged"
    fi
fi

ok "new project: $dest"
say ""
say "Next:"
say "  cd \"$dest\""
say "  claude"
say "  then describe the plugin, e.g. \"Let's make a new plugin: a tape delay with wow and flutter\""
