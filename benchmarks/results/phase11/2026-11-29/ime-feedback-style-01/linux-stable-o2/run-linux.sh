set -eu
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export VK_ICD_FILENAMES=$VK_DRIVER_FILES
export VK_LAYER_PATH=/validation
export XDG_RUNTIME_DIR=/tmp/graphicsui-runtime
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
export DISPLAY=:97
Xvfb "$DISPLAY" -screen 0 640x480x24 -nolisten tcp > /out/xvfb.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$server"
sha256sum /validation/* > /out/validation-runtime-sha256.log
cmake -S /ui -B /tmp/graphicsui -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE='-O2 -DNDEBUG' -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON -DGFX_ENABLE_VULKAN=ON -DGFX_VULKAN_XCB=ON -DGFX_VULKAN_HEADERS=/sdk/.deps/Vulkan-Headers -DGUI_TEST_VULKAN_SOFTWARE=ON -DGUI_ENABLE_LINUX_GLYPHS=ON -DGUI_BUILD_X11_HOST=ON -DGUI_TEST_X11_EXTERNAL_XIM=ON > /out/configure.log 2>&1 || { tail -60 /out/configure.log; exit 1; }
cmake --build /tmp/graphicsui --target gui_x11_host_tests gui_x11_xim_tests gui_sdk_linux_glyph_tests gui_sdk_adapter_tests gui_sdk_external_image_tests gui_sdk_external_surface_tests gui_core_application_host_tests gui_core_text_tests gui_core_settings gui_core_screens --parallel 4 > /out/build.log 2>&1 || { tail -80 /out/build.log; exit 1; }
set +e
ctest --test-dir /tmp/graphicsui -R '^(x11_host_contracts|x11_external_xim_contracts|core_application_host_contracts|core_text_contracts|core_settings_.*contracts|core_example_lifetime_contracts|sdk_(vulkan_shader_(identity|profile)|adapter_(mock_contracts|vulkan_software.*)))$' -V --no-tests=error --output-log /out/tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/detail.log
set -e
if [ "$status" -ne 0 ]; then exit "$status"; fi
cmake --install /tmp/graphicsui --component Core --prefix /tmp/core-stage > /out/core-install.log
cmake -S /ui/tests/core-consumer -B /tmp/core-consumer -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE='-O2 -DNDEBUG' -DCMAKE_PREFIX_PATH=/tmp/core-stage > /out/core-consumer-configure.log 2>&1
cmake --build /tmp/core-consumer --parallel 2 > /out/core-consumer-build.log 2>&1
ctest --test-dir /tmp/core-consumer -V --no-tests=error --output-log /out/core-consumer-tests.log
ldd /tmp/core-consumer/core_consumer > /out/core-ldd.log
if grep -Ei 'GraphicsSDK|pango|harfbuzz|fontconfig|freetype|vulkan|X11|xcb|gtk|Xtst|imdkit' /out/core-ldd.log; then
    echo "Unexpected platform or GPU dependency in installed Core"; exit 1
fi
ldd /tmp/graphicsui/gui_x11_host_tests > /out/host-ldd.log
echo "PASS installed Core independent of X11, Pango and SDK"

ldd /tmp/graphicsui/gui_x11_xim_tests > /out/xim-fixture-ldd.log
if grep -i imdkit /out/host-ldd.log; then exit 1; fi
