#!/usr/bin/env bash
# Hypnos: the engine wrapper against a copy of the VCV Rack module's own logic.
# Every case must print "bit-identical"; a mismatch means the port no longer matches VCV Rack.
set -eu
. "$(dirname "$0")/lib.sh"

nt="$BUILD_DIR/nulltest"
if [ ! -x "$nt" ]; then
    nt="$(find "$BUILD_DIR" -maxdepth 3 -type f -name nulltest -perm -u+x 2>/dev/null | head -n 1)"
fi
if [ -z "$nt" ]; then bad "nulltest not built: run ./scripts/build.sh"; exit 2; fi

step "null test: Hypnos engine vs the VCV Rack module"
"$nt"
