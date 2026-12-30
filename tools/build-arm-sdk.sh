#!/usr/bin/env sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SDK_ROOT=${PB_SDK_ROOT:-"$ROOT/sdk/SDK_6.3.0/SDK-B288"}
CC=${PB_CC:-"$SDK_ROOT/usr/bin/arm-obreey-linux-gnueabi-gcc.br_real"}
SYSROOT="$SDK_ROOT/usr/arm-obreey-linux-gnueabi/sysroot"
INKVIEW_DIR=${PB_INKVIEW_DIR:-"$SYSROOT/usr/local/lib"}
INKVIEW_INCLUDE_DIR=${PB_INKVIEW_INCLUDE_DIR:-"$SYSROOT/usr/local/include"}
OUTPUT_DIR=${PB_BUILD_DIR:-"$ROOT/build-arm-sdk"}
OUTPUT="$OUTPUT_DIR/pocketbook-storygraph.app"
SQLITE_OBJECT="$OUTPUT_DIR/sqlite3.o"

if [ ! -x "$CC" ]; then
    printf 'ARM compiler not found: %s\nRun ./pb setup or set PB_SDK_ROOT.\n' "$CC" >&2
    exit 1
fi
if [ ! -f "$INKVIEW_DIR/libinkview.so" ]; then
    printf 'libinkview.so not found under %s\n' "$INKVIEW_DIR" >&2
    exit 1
fi
if [ ! -f "$INKVIEW_INCLUDE_DIR/inkview.h" ]; then
    printf 'inkview.h not found under %s\n' "$INKVIEW_INCLUDE_DIR" >&2
    exit 1
fi

LD_LIBRARY_PATH="$SDK_ROOT/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LD_LIBRARY_PATH
mkdir -p "$OUTPUT_DIR"

"$CC" -std=c11 -O2 -w -march=armv7-a -mfpu=neon -mfloat-abi=softfp -fsigned-char \
    --sysroot="$SYSROOT" \
    -I"$ROOT/vendor/sqlite" \
    -DSQLITE_THREADSAFE=0 -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DQS=0 \
    -DSQLITE_OMIT_DEPRECATED -DSQLITE_OMIT_LOAD_EXTENSION \
    -DSQLITE_OMIT_SHARED_CACHE -DSQLITE_OMIT_PROGRESS_CALLBACK \
    -c "$ROOT/vendor/sqlite/sqlite3.c" -o "$SQLITE_OBJECT"

"$CC" -std=c11 -O2 -Wall -Wextra -march=armv7-a -mfpu=neon -mfloat-abi=softfp -fsigned-char \
    --sysroot="$SYSROOT" \
    -isystem "$INKVIEW_INCLUDE_DIR" -I"$ROOT/src" -I"$ROOT/vendor/sqlite" \
    "$ROOT/src/app_main.c" \
    "$ROOT/src/ui.c" \
    "$ROOT/src/csv.c" \
    "$ROOT/src/model.c" \
    "$ROOT/src/pocketbook.c" \
    "$ROOT/src/storage.c" \
    "$ROOT/src/storygraph.c" \
    "$ROOT/src/view.c" \
    "$SQLITE_OBJECT" \
    -L"$INKVIEW_DIR" -L"$SYSROOT/usr/local/lib" \
    -Wl,--sysroot="$SYSROOT" \
    -Wl,-rpath-link,"$INKVIEW_DIR" \
    -Wl,-rpath-link,"$SYSROOT/usr/local/lib" \
    -Wl,-rpath-link,"$SYSROOT/lib" \
    -Wl,-rpath-link,"$SYSROOT/usr/lib" \
    -Wl,--allow-shlib-undefined -linkview -s \
    -o "$OUTPUT"

printf 'Built %s\n' "$OUTPUT"
if command -v file >/dev/null 2>&1; then
    file "$OUTPUT"
fi
if command -v readelf >/dev/null 2>&1; then
    readelf -h "$OUTPUT" | grep -E 'Class|Machine|Flags'
    readelf -d "$OUTPUT" | grep -E 'NEEDED|RPATH|RUNPATH'
fi
