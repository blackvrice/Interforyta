set -eu
for tool in cmake ninja make g++ clang++ python3 vulkaninfo Xvfb pkg-config; do
  printf '%s=' "$tool"; command -v "$tool" || true
done
for package in freetype2 harfbuzz fontconfig xcb; do
  pkg-config --modversion "$package" 2>/dev/null || true
done
if command -v ninja >/dev/null; then generator=Ninja; else generator='Unix Makefiles'; fi
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export VK_ICD_FILENAMES=$VK_DRIVER_FILES
export VK_LAYER_PATH=/usr/share/vulkan/explicit_layer.d
export XDG_RUNTIME_DIR=/tmp/graphicsui-runtime
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
cat "$VK_DRIVER_FILES" > /out/lvp-icd.json
if command -v vulkaninfo >/dev/null; then vulkaninfo --summary > /out/vulkaninfo.log 2>&1; fi
cmake -S /ui -B /tmp/graphicsui -G "$generator" -DCMAKE_BUILD_TYPE=Release -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON -DGFX_ENABLE_VULKAN=ON -DGFX_VULKAN_HEADERS=/sdk/.deps/Vulkan-Headers -DGUI_TEST_VULKAN_SOFTWARE=ON > /out/configure.log 2>&1 || { tail -60 /out/configure.log; exit 1; }
cmake --build /tmp/graphicsui --target gui_sdk_adapter_tests gui_sdk_external_image_tests --parallel 6 > /out/build.log 2>&1 || { tail -60 /out/build.log; exit 1; }
set +e
ctest --test-dir /tmp/graphicsui -R '^sdk_(vulkan_shader_(identity|profile)|adapter_(mock_contracts|vulkan_software.*))$' -V --no-tests=error --output-log /out/lvp-tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/lvp-detail.log
exit "$status"
