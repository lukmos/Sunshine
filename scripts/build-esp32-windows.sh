#!/usr/bin/env bash
# Run in the MSYS2 UCRT64 shell from a Sunshine checkout with the ESP32 patch.
set -euo pipefail

if [[ ${MSYSTEM:-} != UCRT64 ]]; then
    printf '%s\n' 'Open the MSYS2 UCRT64 shell to build Windows x64.' >&2
    exit 2
fi

source_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd -- "$source_dir"
if [[ ! -f src/platform/windows/esp32_mouse.cpp ]] ||
   ! grep -q 'esp32_mouse_port' src/config.cpp; then
    printf '%s\n' 'Apply the ESP32 mouse patch before building.' >&2
    exit 2
fi

for tool in cmake cpack ninja gcc g++ node npm; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Missing build tool: %s\n' "$tool" >&2
        exit 2
    fi
done
if ! node -p "process.platform === 'win32' && process.arch === 'x64' && process.config.variables.node_target_type !== 'shared_library'" | grep -qx true; then
    printf '%s\n' 'Put native Windows x64 Node.js on PATH before the MSYS2 toolchain.' >&2
    exit 2
fi

build_dir=cmake-build-esp32-windows
artifact=Sunshine-ESP32-Windows-x64
cmake -S . -B "$build_dir" -G Ninja \
    -DBUILD_DOCS=OFF \
    -DBUILD_TESTS=ON \
    -DBUILD_WERROR=ON \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DSUNSHINE_ASSETS_DIR=assets \
    -DSUNSHINE_PUBLISHER_NAME="Sunshine ESP32 build" \
    -DSUNSHINE_PUBLISHER_WEBSITE="https://github.com/lukmos/Sunshine" \
    -DSUNSHINE_PUBLISHER_ISSUE_URL="https://github.com/lukmos/Sunshine/issues"

# Building all targets also builds the web UI and Windows runtime tools used by CPack.
cmake --build "$build_dir" --parallel "${BUILD_JOBS:-2}"
(
    cd -- "$build_dir/tests"
    ./test_sunshine.exe --gtest_filter='Esp32MouseProtocol.*:ConfigPersistenceTest.ParsesKeepDisplayConfigurationAfterSessionEnd:DisplayDeviceLayout.*' --gtest_output=xml:esp32-test-results.xml
    grep -Eq '<testsuites .*tests="[1-9][0-9]*"' esp32-test-results.xml
)

cpack -G ZIP --config "$build_dir/CPackConfig.cmake" \
    -B "$build_dir/cpack_artifacts" -D "CPACK_PACKAGE_FILE_NAME=$artifact"

archive="$build_dir/cpack_artifacts/$artifact.zip"
test -s "$archive"
contents="$(cmake -E tar tf "$archive")"
grep -Eq '(^|/)sunshine\.exe$' <<< "$contents"
grep -Eq '(^|/)assets/web/index\.html$' <<< "$contents"
printf 'Windows portable ZIP: %s\n' "$archive"
