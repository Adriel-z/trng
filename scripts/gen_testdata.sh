#!/usr/bin/env bash
# ============================================================================
# gen_testdata.sh - generate the sample test data shipped in data/.
#
# trng - True Random Number Generator library
# SPDX-License-Identifier: MIT
#
# Usage: scripts/gen_testdata.sh [build_dir]   (default: build)
# Requires the trng-gen tool (built by default with TRNG_BUILD_TOOLS=ON).
# ============================================================================
set -euo pipefail

BUILD_DIR="${1:-build}"
if [[ -x "$BUILD_DIR/tools/trng-gen" ]]; then
  GEN="$BUILD_DIR/tools/trng-gen"
elif [[ -x "$BUILD_DIR/trng-gen" ]]; then
  GEN="$BUILD_DIR/trng-gen"
else
  echo "error: trng-gen not found; build the project first:" >&2
  echo "  cmake -B $BUILD_DIR -DCMAKE_BUILD_TYPE=Release && cmake --build $BUILD_DIR -j" >&2
  exit 1
fi
OUT_DIR="$(cd "$(dirname "$0")/.." && pwd)/data"

if [[ ! -x "$GEN" ]]; then
  echo "error: $GEN not found; build the project first:" >&2
  echo "  cmake -B $BUILD_DIR -DCMAKE_BUILD_TYPE=Release && cmake --build $BUILD_DIR -j" >&2
  exit 1
fi

mkdir -p "$OUT_DIR"

echo "==> generating test data into $OUT_DIR"
"$GEN" --bytes 1048576 --out "$OUT_DIR/rand_1MiB.bin"      --format raw
"$GEN" --bytes 65536   --out "$OUT_DIR/rand_64KiB.hex"     --format hex
"$GEN" --bytes 100000  --out "$OUT_DIR/rand_100k_u64.csv"  --format csv-u64
"$GEN" --bytes 100000  --out "$OUT_DIR/rand_100k_double.csv" --format csv-double
"$GEN" --bytes 1048576 --out "$OUT_DIR/rand_1M_doubles.bin" --format u64-binary
"$GEN" --bytes 262144  --out "$OUT_DIR/rand_passphrase.txt" --format text

echo "==> writing manifest"
if [[ -x "$(dirname "$GEN")/trng-demo" ]]; then
  DEMO="$(dirname "$GEN")/trng-demo"
else
  DEMO="$(dirname "$GEN")/tools/trng-demo"
fi
VERSION=$("$DEMO" --version 2>/dev/null | awk '{print $2}' || echo "unknown")
MANIFEST="$OUT_DIR/manifest.json"
{
  echo "{"
  echo "  \"generator\": \"trng-gen\","
  echo "  \"trng_version\": \"$VERSION\","
  echo "  \"generated_at\": \"$(date -u +%Y-%m-%dT%H:%M:%SZ)\","
  echo "  \"files\": ["
  first=1
  for f in "$OUT_DIR"/*; do
    name=$(basename "$f")
    [[ "$name" == "manifest.json" || "$name" == ".gitkeep" ]] && continue
    sz=$(stat -c %s "$f")
    sha=$(sha256sum "$f" | awk '{print $1}')
    comma=""
    [[ $first -eq 0 ]] && comma=","
    first=0
    echo "    $comma{\"name\": \"$name\", \"size\": $sz, \"sha256\": \"$sha\"}"
  done
  echo "  ]"
  echo "}"
} > "$MANIFEST"

echo "==> done:"
ls -la "$OUT_DIR"
