#!/usr/bin/env bash
# P11-06 / P33-03 / P35-07: macOS 실기 원스톱 빌드·검증·클린 SDK 설치 스크립트.
# 사용법: macOS 머신(Xcode Command Line Tools + CMake + Ninja)의 GraphicsUI 루트에서 실행:
#   bash tools/verify_macos_full.sh

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/out/macos-full-verify"
INSTALL_DIR="${ROOT_DIR}/out/macos-sdk-install"
C11_BUILD_DIR="${ROOT_DIR}/out/macos-c11-consumer-verify"
INTERACTIVE_BUILD_DIR="${ROOT_DIR}/out/macos-interactive-verify"

echo "=== [1/6] Configure GraphicsUI (Core + MacOsServices + MetalRenderer + CAbiShared) ==="
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON \
  -DGUI_BUILD_MACOS_SERVICES=ON \
  -DGUI_BUILD_MACOS_METAL_RENDERER=ON \
  -DGUI_BUILD_C_API_SHARED=ON

echo "=== [2/6] Build targets ==="
cmake --build "${BUILD_DIR}"

echo "=== [3/6] Run CTest (Core + MacOsServices + MetalRenderer + C ABI) ==="
ctest --test-dir "${BUILD_DIR}" --output-on-failure \
  -R "macos_native_services_contracts|sdk_macos_metal_renderer_contracts|core_c_abi_|core_theme_state_matrix_contracts|core_p35_large_ui_benchmark_contracts"

echo "=== [4/6] Selective SDK Clean Install (Core + CAbiShared + PlatformMacOS + MetalRenderer + Themes) ==="
rm -rf "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Core --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component CAbiShared --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component PlatformMacOS --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component MetalRenderer --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Themes --prefix "${INSTALL_DIR}"

echo "=== [5/6] Verify Installed Shared C ABI (.dylib) via Python ctypes ==="
DYLIB_PATH="$(find "${INSTALL_DIR}" -name 'libGraphicsUICApiShared.dylib' | head -n 1)"
python3 -c "import ctypes, sys; d = ctypes.CDLL(sys.argv[1]); d.gui_c_abi_version.restype = ctypes.c_uint32; v = d.gui_c_abi_version(); assert v >= 1; print('macOS C ABI .dylib PASS version=' + str(v))" "${DYLIB_PATH}"

echo "=== [6/6] Clean External Consumers (Pure C11 + Interactive Suite 20 apps) ==="
rm -rf "${C11_BUILD_DIR}" "${INTERACTIVE_BUILD_DIR}"
cmake -S "${ROOT_DIR}/examples/c11-consumer" -B "${C11_BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="${INSTALL_DIR}"
cmake --build "${C11_BUILD_DIR}"
ctest --test-dir "${C11_BUILD_DIR}" --output-on-failure -V

cmake -S "${ROOT_DIR}/examples/interactive-suite" -B "${INTERACTIVE_BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="${INSTALL_DIR}"
cmake --build "${INTERACTIVE_BUILD_DIR}"
ctest --test-dir "${INTERACTIVE_BUILD_DIR}" --output-on-failure

echo "=== MACOS FULL VERIFICATION PASS ==="
