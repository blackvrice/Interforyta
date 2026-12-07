#!/usr/bin/env bash
# P33-02 / P35-07: Linux 실기 원스톱 빌드·검증·클린 SDK 설치 스크립트.
# 사용법: Linux 머신(또는 Docker Linux 컨테이너)의 GraphicsUI 루트에서 실행:
#   bash tools/verify_linux_full.sh

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/out/linux-full-verify"
INSTALL_DIR="${ROOT_DIR}/out/linux-sdk-install"
C11_BUILD_DIR="${ROOT_DIR}/out/linux-c11-consumer-verify"
INTERACTIVE_BUILD_DIR="${ROOT_DIR}/out/linux-interactive-verify"

echo "=== [1/6] Configure GraphicsUI (Core + LinuxServices + CAbiShared) ==="
X11_OPT="-DGUI_BUILD_X11_HOST=OFF"
if pkg-config --exists x11 x11-xcb xcb xtst 2>/dev/null && command -v xvfb-run >/dev/null 2>&1; then
  X11_OPT="-DGUI_BUILD_X11_HOST=ON"
  echo "  -> X11/Xvfb detected: enabling GUI_BUILD_X11_HOST=ON"
fi

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON \
  -DGUI_BUILD_LINUX_SERVICES=ON \
  -DGUI_BUILD_C_API_SHARED=ON \
  ${X11_OPT}

echo "=== [2/6] Build targets ==="
cmake --build "${BUILD_DIR}"

echo "=== [3/6] Run CTest (Core + LinuxServices + C ABI + X11 if enabled) ==="
ctest --test-dir "${BUILD_DIR}" --output-on-failure \
  -R "linux_native_services_contracts|core_c_abi_|core_theme_state_matrix_contracts|core_p35_large_ui_benchmark_contracts|x11_host_contracts"

echo "=== [4/6] Selective SDK Clean Install (Core + CAbiShared + PlatformLinux + Themes) ==="
rm -rf "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Core --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component CAbiShared --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component PlatformLinux --prefix "${INSTALL_DIR}"
cmake --install "${BUILD_DIR}" --component Themes --prefix "${INSTALL_DIR}"

echo "=== [5/6] Verify Installed Shared C ABI (.so) via Python ctypes ==="
SO_PATH="$(find "${INSTALL_DIR}" -name 'libGraphicsUICApiShared.so*' | head -n 1)"
python3 -c "import ctypes, sys; d = ctypes.CDLL(sys.argv[1]); d.gui_c_abi_version.restype = ctypes.c_uint32; v = d.gui_c_abi_version(); assert v >= 1; print('Linux C ABI .so PASS version=' + str(v))" "${SO_PATH}"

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

echo "=== LINUX FULL VERIFICATION PASS ==="
