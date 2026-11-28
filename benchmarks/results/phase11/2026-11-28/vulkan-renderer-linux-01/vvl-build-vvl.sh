set -eu
root=/tmp/vvl-build
prefix=$root/prerequisites
mkdir -p "$root"
common_configure() {
  component=$1; source=$2; shift 2
  echo "Configure $component" >&2
  cmake -S "$source" -B "$root/$component" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_POSITION_INDEPENDENT_CODE=ON '-DCMAKE_CXX_FLAGS_RELEASE=-O0 -DNDEBUG' '-DCMAKE_C_FLAGS_RELEASE=-O0 -DNDEBUG' -DPython3_EXECUTABLE=/usr/bin/python3 -DPYTHON_EXECUTABLE=/usr/bin/python3 "$@" > "/out/$component-configure.log" 2>&1 || { tail -50 "/out/$component-configure.log"; exit 1; }
}
build_dependency() {
  component=$1; source=$2; shift 2
  common_configure "$component" "$source" "$@"
  echo "Build $component" >&2
  cmake --build "$root/$component" --target install --parallel 4 > "/out/$component-build.log" 2>&1 || { tail -50 "/out/$component-build.log"; exit 1; }
  echo "PASS $component" >&2
}
base=/sdk/.deps
src=$base/vvl-validation
build_dependency Vulkan-Headers "$base/Vulkan-Headers"
build_dependency Vulkan-Utility-Libraries "$src/Vulkan-Utility-Libraries"
build_dependency SPIRV-Headers "$src/SPIRV-Headers"
build_dependency SPIRV-Tools "$src/SPIRV-Tools" -DSPIRV-Headers_SOURCE_DIR="$src/SPIRV-Headers" -DSPIRV_WERROR=OFF -DSPIRV_SKIP_TESTS=ON -DSPIRV_SKIP_EXECUTABLES=ON
build_dependency robin-hood-hashing "$src/robin-hood-hashing" -DRH_STANDALONE_PROJECT=OFF
common_configure Vulkan-ValidationLayers "$base/Vulkan-ValidationLayers" -DUPDATE_DEPS=OFF -DBUILD_TESTS=OFF -DUSE_MIMALLOC=OFF -DBUILD_WERROR=OFF -DBUILD_WSI_XCB_SUPPORT=ON -DBUILD_WSI_XLIB_SUPPORT=OFF -DBUILD_WSI_WAYLAND_SUPPORT=OFF
echo 'Build Vulkan-ValidationLayers' >&2
cmake --build "$root/Vulkan-ValidationLayers" --parallel 4 > /out/Vulkan-ValidationLayers-build.log 2>&1 || { tail -60 /out/Vulkan-ValidationLayers-build.log; exit 1; }
lib=$(find "$root/Vulkan-ValidationLayers" -name libVkLayer_khronos_validation.so -type f | head -1)
manifest=$(find "$root/Vulkan-ValidationLayers" -name VkLayer_khronos_validation.json -type f | head -1)
test -n "$lib"; test -n "$manifest"
mkdir /out/runtime
cp "$lib" /out/runtime/
cp "$manifest" /out/original-layer-manifest.json
python3 - /out/original-layer-manifest.json /out/runtime/VkLayer_khronos_validation.json <<'PY'
import sys, json
from pathlib import Path
p = json.loads(Path(sys.argv[1]).read_text())
assert p['layer']['api_version'] == '1.3.290'
assert p['layer']['name'] == 'VK_LAYER_KHRONOS_validation'
p['layer']['library_path'] = './libVkLayer_khronos_validation.so'
Path(sys.argv[2]).write_text(json.dumps(p, indent=2)+'\n')
PY
ldd /out/runtime/libVkLayer_khronos_validation.so > /out/ldd.log
if grep -q 'not found' /out/ldd.log; then cat /out/ldd.log; exit 1; fi
sha256sum /out/runtime/* > /out/runtime-sha256.log
g++ --version | head -1
cat /out/runtime-sha256.log
echo 'PASS Vulkan-ValidationLayers 1.3.290 (XCB profile, GCC 13, process-local runtime)'
