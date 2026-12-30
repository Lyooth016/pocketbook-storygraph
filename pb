#!/usr/bin/env sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SDK_REPO="$ROOT/sdk/SDK_6.3.0"
SDK_ROOT=${PB_SDK_ROOT:-"$SDK_REPO/SDK-B288"}
INKVIEW_INCLUDE_DIR=${PB_INKVIEW_INCLUDE_DIR:-"$SDK_ROOT/usr/arm-obreey-linux-gnueabi/sysroot/usr/local/include"}
APP="$ROOT/build-arm-sdk/pocketbook-storygraph.app"

usage() {
    printf 'Usage:\n'
    printf '  ./pb setup              Fetch the public PocketBook ARM SDK\n'
    printf '  ./pb test               Build and run host tests\n'
    printf '  ./pb syntax             Check the UI against InkView headers\n'
    printf '  ./pb build              Build the ARM InkView app\n'
    printf '  ./pb package            Build and checksum the installable dist binary\n'
    printf '  ./pb install DIR        Install into a USB-mounted device\n'
    printf '  ./pb clean              Remove generated build directories\n'
}

setup() {
    if [ ! -d "$SDK_REPO/.git" ]; then
        if [ -e "$SDK_REPO" ]; then
            printf '%s exists but is not an SDK checkout\n' "$SDK_REPO" >&2
            exit 1
        fi
        mkdir -p "$ROOT/sdk"
        git clone --depth 1 --branch 6.5 https://github.com/pocketbook/SDK_6.3.0 "$SDK_REPO"
    fi
    printf 'PocketBook SDK ready at %s\n' "$SDK_ROOT"
}

test_host() {
    cmake -S "$ROOT" -B "$ROOT/build-host" -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
    cmake --build "$ROOT/build-host" --parallel
    ctest --test-dir "$ROOT/build-host" --output-on-failure
}

syntax() {
    if [ ! -f "$INKVIEW_INCLUDE_DIR/inkview.h" ]; then
        printf 'InkView headers not found under %s\n' "$INKVIEW_INCLUDE_DIR" >&2
        exit 1
    fi
    ${HOST_CC:-cc} -std=c11 -Wall -Wextra -Werror -fsyntax-only \
        -isystem "$INKVIEW_INCLUDE_DIR" \
        -I"$ROOT/src" "$ROOT/src/ui.c" "$ROOT/src/app_main.c"
}

package_app() {
    "$ROOT/tools/build-arm-sdk.sh"
    mkdir -p "$ROOT/dist"
    cp "$APP" "$ROOT/dist/pocketbook-storygraph.app"
    chmod 755 "$ROOT/dist/pocketbook-storygraph.app"
    (cd "$ROOT" && sha256sum dist/pocketbook-storygraph.app > dist/SHA256SUMS)
    if [ -d "$ROOT/dist/icons" ]; then
        (cd "$ROOT" && sha256sum dist/icons/* >> dist/SHA256SUMS)
    fi
    printf 'Packaged %s\n' "$ROOT/dist/pocketbook-storygraph.app"
}

install_app() {
    destination=${1:-}
    if [ -z "$destination" ] || [ ! -d "$destination" ]; then
        printf 'Usage: ./pb install /path/to/mounted/PocketBook\n' >&2
        exit 1
    fi
    if [ ! -f "$APP" ]; then
        printf 'App not found; run ./pb build first\n' >&2
        exit 1
    fi
    mkdir -p "$destination/applications"
    cp "$APP" "$destination/applications/pocketbook-storygraph.app"
    chmod 755 "$destination/applications/pocketbook-storygraph.app"
    sync
    printf 'Installed %s\nEject the device before opening Applications.\n' "$destination/applications/pocketbook-storygraph.app"
}

case ${1:-} in
    setup)
        setup
        ;;
    test)
        test_host
        ;;
    syntax)
        syntax
        ;;
    build)
        "$ROOT/tools/build-arm-sdk.sh"
        ;;
    package)
        package_app
        ;;
    install)
        shift
        install_app "${1:-}"
        ;;
    clean)
        rm -rf "$ROOT/build-host" "$ROOT/build-asan" "$ROOT/build-arm-sdk"
        ;;
    *)
        usage
        exit 2
        ;;
esac
