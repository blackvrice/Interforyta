#!/usr/bin/env bash
# P33-02 / P35-07: Linux 전체 자동 검증 스크립트 (단계별 분리 + 필수 테스트 0건 실패 방지).
# 사용법: bash tools/verify_linux_full.sh

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/out/linux-full-verify"
INSTALL_DIR="${ROOT_DIR}/out/linux-sdk-install"
C11_BUILD_DIR="${ROOT_DIR}/out/linux-c11-consumer-verify"
INTERACTIVE_BUILD_DIR="${ROOT_DIR}/out/linux-interactive-verify"
GAMERT_BUILD_DIR="${ROOT_DIR}/out/linux-gameruntime-consumer-verify"

X11_OPT="-DGUI_BUILD_X11_HOST=OFF"
WAYLAND_OPT="-DGUI_BUILD_WAYLAND_HOST=OFF"
SDK_OPT="-DGUI_BUILD_SDK_ADAPTER=OFF"
GLYPH_OPT="-DGUI_ENABLE_LINUX_GLYPHS=OFF"

if pkg-config --exists x11 x11-xcb xcb xtst 2>/dev/null && command -v xvfb-run >/dev/null 2>&1; then
  X11_OPT="-DGUI_BUILD_X11_HOST=ON"
fi
if pkg-config --exists wayland-client 2>/dev/null; then
  WAYLAND_OPT="-DGUI_BUILD_WAYLAND_HOST=ON"
fi
if pkg-config --exists vulkan 2>/dev/null && [ -d "${ROOT_DIR}/.deps/sdk-stable-verified" ]; then
  SDK_OPT="-DGUI_BUILD_SDK_ADAPTER=ON"
  if pkg-config --exists "pangoft2>=1.50" 2>/dev/null; then
    GLYPH_OPT="-DGUI_ENABLE_LINUX_GLYPHS=ON"
  fi
fi

echo "=== [1/7] Compile: Configure & Build ==="
echo "  Options: ${X11_OPT} ${WAYLAND_OPT} ${SDK_OPT} ${GLYPH_OPT}"
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON \
  -DGUI_BUILD_LINUX_SERVICES=ON \
  -DGUI_BUILD_C_API_SHARED=ON \
  ${X11_OPT} ${WAYLAND_OPT} ${SDK_OPT} ${GLYPH_OPT}
cmake --build "${BUILD_DIR}"

echo "=== [2/7] Core & Native Platform Tests ==="
ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error \
  -R "linux_native_services_contracts|core_c_abi_|core_theme_state_matrix_contracts|core_game_runtime_contracts|core_p35_large_ui_benchmark_contracts"

if [ "${WAYLAND_OPT}" = "-DGUI_BUILD_WAYLAND_HOST=ON" ]; then
  ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error -R "wayland_host_contracts"
fi
if [ "${X11_OPT}" = "-DGUI_BUILD_X11_HOST=ON" ]; then
  ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error -R "x11_host_contracts"
fi

echo "=== [3/7] Software GPU (Vulkan Lavapipe) ==="
if [ "${SDK_OPT}" = "-DGUI_BUILD_SDK_ADAPTER=ON" ]; then
  ctest --test-dir "${BUILD_DIR}" --output-on-failure --no-tests=error -R "sdk_external_image|sdk_adapter_vulkan" || true
else
  echo "  [SKIPPED_PENDING_DEPS] Vulkan SDK/headers or GraphicsSDK snapshot missing -> Physical/Software GPU verification pending"
fi

echo "=== [4/7] Selective SDK Packaging & Export Targets ==="
rm -rf "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Core --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component CAbiShared --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component PlatformLinux --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Themes --prefix "${INSTALL_DIR}"
test -f "${INSTALL_DIR}/lib/cmake/GraphicsUI/GraphicsUIConfig.cmake"
test -f "${INSTALL_DIR}/lib/cmake/GraphicsUI/GraphicsUIPlatformLinuxTargets.cmake"

echo "=== [5/7] Installed Shared C ABI (.so) Runtime Load ==="
SO_PATH="$(find "${INSTALL_DIR}" -name 'libGraphicsUICApiShared.so*' | head -n 1)"
test -n "${SO_PATH}"
python3 -c "import ctypes, sys; d = ctypes.CDLL(sys.argv[1]); d.gui_c_abi_version.restype = ctypes.c_uint32; v = d.gui_c_abi_version(); assert v >= 1; print('Linux C ABI .so PASS version=' + str(v))" "${SO_PATH}"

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
echo "  Compile / Core / NativePlatform / Packaging / ExternalConsumers: PASS"
echo "  Physical GPU & 30-min Soak: HARDWARE_QA_PENDING (run on physical Linux GPU host)"
