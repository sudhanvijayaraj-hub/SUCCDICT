#!/usr/bin/env bash
# Configure, build and run the tests. Run inside WSL/Linux:
#   scripts/build.sh                 build dir: ~/build/project2
# Reuses the parent project's sdsl-lite checkout if it is there (no download).
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${P2_BUILD:-$HOME/build/project2}"
EXTRA=()
SDSL="$HOME/build/succinct-ac/_deps/sdsl_lite-src"
[[ -d "$SDSL/include/sdsl" ]] && EXTRA+=("-DFETCHCONTENT_SOURCE_DIR_SDSL_LITE=$SDSL")

cmake -S "$SRC" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release "${EXTRA[@]}"
cmake --build "$BUILD" -j"$(nproc)"
ctest --test-dir "$BUILD" --output-on-failure
"$BUILD/ac_tests"
echo "Build dir: $BUILD"
