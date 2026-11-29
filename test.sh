#!/bin/bash
# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
# test.sh — configure, build with nice -n 19 (a build on a rig is load), run ctest; prints when the
# runner was built, so a green claim can be checked (ctest runs, it does not build).
#   ./test.sh [ctest args]
# JUCE is found via CMAKE_PREFIX_PATH (default ~/local/juce); JOBS sets build parallelism (default 2);
# A3_ANALYSIS_BUILD moves the build directory (default build/). The GUI runner needs an X display:
# DISPLAY defaults to :2, the Xvfb of the build host.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD="${A3_ANALYSIS_BUILD:-$HERE/build}"
RUNNER="$BUILD/tests/a3-analysis-tests"
UI_RUNNER="$BUILD/tests/a3-analysis-ui-tests"

cmake -S "$HERE" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH:-$HOME/local/juce}" >/dev/null
nice -n 19 cmake --build "$BUILD" -j"${JOBS:-2}"
echo "=== a3-analysis-tests built $(date -r "$RUNNER" '+%F %T') ==="
# The editor's widgets (A3_ANALYSIS_GUI, on by default) need an X display: the build host's Xvfb.
[ -x "$UI_RUNNER" ] && echo "=== a3-analysis-ui-tests built $(date -r "$UI_RUNNER" '+%F %T') ==="
export DISPLAY="${DISPLAY:-:2}"
ctest --test-dir "$BUILD" --output-on-failure "$@"
