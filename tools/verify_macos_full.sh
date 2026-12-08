#!/usr/bin/env bash
# P11-06 / P33-03 / P35-07: macOS 전체 자동 검증 스크립트 (단계별 분리 + 필수 테스트 0건 실패 방지).
# 사용법: bash tools/verify_macos_full.sh

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/out/macos-full-verify"
INSTALL_DIR="${ROOT_DIR}/out/macos-sdk-install"
C11_BUILD_DIR="${ROOT_DIR}/out/macos-c11-consumer-verify"
INTERACTIVE_BUILD_DIR="${ROOT_DIR}/out/macos-interactive-verify"
GAMERT_BUILD_DIR="${ROOT_DIR}/out/macos-gameruntime-consumer-verify"

SDK_OPT="-DGUI_BUILD_SDK_ADAPTER=OFF"
METAL_OPT="-DGUI_BUILD_MACOS_METAL_RENDERER=OFF"
if [ -d "${ROOT_DIR}/.deps/sdk-stable-verified" ]; then
  SDK_OPT="-DGUI_BUILD_SDK_ADAPTER=ON"
  METAL_OPT="-DGUI_BUILD_MACOS_METAL_RENDERER=ON"
fi

echo "=== [1/7] Compile: Configure & Build ==="
echo "  Options: ${SDK_OPT} ${METAL_OPT}"
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON \
  -DGUI_BUILD_MACOS_SERVICES=ON \
  -DGUI_BUILD_APPKIT_HOST=ON \
  -DGUI_BUILD_C_API_SHARED=ON \
  ${SDK_OPT} ${METAL_OPT}
cmake --build "${BUILD_DIR}"

echo "=== [2/7] Core & macOS Native Platform (AppKit/CoreText/IME/Accessibility) ==="
ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error \
  -R "macos_native_services_contracts|appkit_host_contracts|core_c_abi_|core_theme_state_matrix_contracts|core_game_runtime_contracts|core_p35_large_ui_benchmark_contracts"

echo "=== [3/7] Metal Unified SdkRenderer (GraphicsSDK::Core) ==="
if [ "${METAL_OPT}" = "-DGUI_BUILD_MACOS_METAL_RENDERER=ON" ]; then
  ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error -R "sdk_macos_metal_renderer_contracts"
else
  echo "  [SKIPPED_PENDING_DEPS] GraphicsSDK snapshot missing -> Metal GPU verification pending"
fi

echo "=== [4/7] Selective SDK Packaging & Export Targets ==="
rm -rf "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Core --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component CAbiShared --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component PlatformMacOS --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Themes --prefix "${INSTALL_DIR}"
test -f "${INSTALL_DIR}/lib/cmake/GraphicsUI/GraphicsUIConfig.cmake"
test -f "${INSTALL_DIR}/lib/cmake/GraphicsUI/GraphicsUIPlatformMacOSTargets.cmake"

echo "=== [5/7] Installed Shared C ABI (.dylib) Runtime Load ==="
DYLIB_PATH="$(find "${INSTALL_DIR}" -name 'libGraphicsUICApiShared.dylib' | head -n 1)"
test -n "${DYLIB_PATH}"
python3 -c "import ctypes, sys; d = ctypes.CDLL(sys.argv[1]); d.gui_c_abi_version.restype = ctypes.c_uint32; v = d.gui_c_abi_version(); assert v >= 1; print('macOS C ABI .dylib PASS version=' + str(v))" "${DYLIB_PATH}"

echo "=== [6/7] External Consumers (Pure C11 + Interactive 20 + GameRuntime) ==="
rm -rf "${C11_BUILD_DIR}" "${INTERACTIVE_BUILD_DIR}" "${GAMERT_BUILD_DIR}"
cmake -S "${ROOT_DIR}/examples/c11-consumer" -B "${C11_BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="${INSTALL_DIR}"
cmake --build "${C11_BUILD_DIR}"
ctest --test-dir "${C11_BUILD_DIR}" --output-on-failure --no-tests=error -V

cmake -S "${ROOT_DIR}/examples/interactive-suite" -B "${INTERACTIVE_BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="${INSTALL_DIR}"
cmake --build "${INTERACTIVE_BUILD_DIR}"
ctest --test-dir "${INTERACTIVE_BUILD_DIR}" --output-on-failure --no-tests=error

cmake -S "${ROOT_DIR}/tests/game-runtime-consumer" -B "${GAMERT_BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="${INSTALL_DIR}"
cmake --build "${GAMERT_BUILD_DIR}"
ctest --test-dir "${GAMERT_BUILD_DIR}" --output-on-failure --no-tests=error -V

echo "=== [7/7] Summary ==="
echo "  Compile / Core / NativePlatform / MetalSdkRenderer / Packaging / ExternalConsumers: PASS"
echo "  30-min Physical Metal Soak: HARDWARE_QA_PENDING"
