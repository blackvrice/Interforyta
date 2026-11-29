set -eu
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export VK_ICD_FILENAMES=$VK_DRIVER_FILES
export VK_LAYER_PATH=/validation
export XDG_RUNTIME_DIR=/tmp/graphicsui-runtime
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
export DISPLAY=:95
Xvfb "$DISPLAY" -screen 0 640x480x24 -nolisten tcp > /out/xvfb.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$server"
cmake -S /ui -B /tmp/graphicsui -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-fsanitize=address -fno-omit-frame-pointer" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address" -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON -DGFX_ENABLE_VULKAN=ON -DGFX_VULKAN_XCB=ON -DGFX_VULKAN_HEADERS=/sdk/.deps/Vulkan-Headers -DGUI_TEST_VULKAN_SOFTWARE=ON -DGUI_ENABLE_LINUX_GLYPHS=ON > /out/configure.log 2>&1 || { tail -60 /out/configure.log; exit 1; }
cmake --build /tmp/graphicsui --target gui_sdk_linux_glyph_tests gui_sdk_external_image_tests gui_sdk_external_surface_tests --parallel 3 > /out/build.log 2>&1 || { tail -70 /out/build.log; exit 1; }
c++ -shared -fPIC -g -O1 -fsanitize=address /out/shutdown.cpp $(pkg-config --cflags --libs fontconfig) -o /tmp/fontconfig-shutdown.so
preload="$(c++ -print-file-name=libasan.so):/tmp/fontconfig-shutdown.so"
for name in gui_sdk_linux_glyph_tests gui_sdk_external_image_tests gui_sdk_external_surface_tests; do
    mv "/tmp/graphicsui/$name" "/tmp/graphicsui/$name.asan"
    printf '#!/bin/sh\nLD_PRELOAD="%s" exec "%s.asan" "$@"\n' "$preload" "/tmp/graphicsui/$name" > "/tmp/graphicsui/$name"
    chmod +x "/tmp/graphicsui/$name"
done
set +e
ctest --test-dir /tmp/graphicsui -R '^sdk_adapter_vulkan_software_(linux_glyphs|external_images|external_surface)$' -V --no-tests=error --output-log /out/glyph-tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/glyph-detail.log
exit "$status"
