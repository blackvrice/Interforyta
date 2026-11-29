set -eu
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export VK_ICD_FILENAMES=$VK_DRIVER_FILES
export VK_LAYER_PATH=/validation
export XDG_RUNTIME_DIR=/tmp/graphicsui-runtime
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
export DISPLAY=:93
Xvfb "$DISPLAY" -screen 0 640x480x24 -nolisten tcp > /out/xvfb.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$server"
cat "$VK_DRIVER_FILES" > /out/lvp-icd.json
sha256sum /validation/* > /out/validation-runtime-sha256.log
cmake -S /ui -B /tmp/graphicsui -G Ninja -DCMAKE_BUILD_TYPE=Release -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON -DGFX_ENABLE_VULKAN=ON -DGFX_VULKAN_XCB=ON -DGFX_VULKAN_HEADERS=/sdk/.deps/Vulkan-Headers -DGUI_TEST_VULKAN_SOFTWARE=ON > /out/configure.log 2>&1 || { tail -60 /out/configure.log; exit 1; }
cmake --build /tmp/graphicsui --target gui_sdk_adapter_tests gui_sdk_external_image_tests gui_sdk_external_surface_tests --parallel 4 > /out/build.log 2>&1 || { tail -60 /out/build.log; exit 1; }
set +e
ctest --test-dir /tmp/graphicsui -R '^sdk_(vulkan_shader_(identity|profile)|adapter_(mock_contracts|vulkan_software.*))$' -V --no-tests=error --output-log /out/lvp-tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/lvp-detail.log
if [ "$status" -ne 0 ]; then exit "$status"; fi
set +e
cmake -S /ui -B /tmp/missing-pango -G Ninja -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=OFF -DGUI_ENABLE_LINUX_GLYPHS=ON -DGFX_ENABLE_VULKAN=ON -DGFX_VULKAN_HEADERS=/sdk/.deps/Vulkan-Headers > /out/missing-pango.log 2>&1
pango_status=$?
cmake -S /ui -B /tmp/no-adapter -G Ninja -DGUI_BUILD_SDK_ADAPTER=OFF -DGUI_ENABLE_LINUX_GLYPHS=ON > /out/no-adapter.log 2>&1
adapter_status=$?
set -e
if [ "$pango_status" -eq 0 ] || ! grep -qi pangoft2 /out/missing-pango.log || [ "$adapter_status" -eq 0 ] || ! grep -q 'requires the Linux SDK renderer' /out/no-adapter.log; then
    echo "Unexpected negative configure results: $pango_status $adapter_status"; exit 1
fi
printf 'PASS missing PangoFT2 (%s); disabled SDK renderer (%s)\n' "$pango_status" "$adapter_status" > /out/negative-summary.log
