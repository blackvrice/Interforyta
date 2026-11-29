set -eu
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export VK_ICD_FILENAMES=$VK_DRIVER_FILES
export VK_LAYER_PATH=/validation
export XDG_RUNTIME_DIR=/tmp/graphicsui-runtime
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
export DISPLAY=:96
Xvfb "$DISPLAY" -screen 0 640x480x24 -nolisten tcp > /out/xvfb.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$server"
python3 /ui/tests/test_external_sdk_target.py --source /ui --sdk-source /sdk --scratch /ui/out/p11-05-linux-glyph-current-sdk-01 --cmake /usr/bin/cmake --generator Ninja --configuration Release --parallel 4 --images --surface --vulkan-software --vulkan-headers /sdk/.deps/Vulkan-Headers --linux-glyphs
run=$(find /out -mindepth 1 -maxdepth 1 -type d -name 'external-*' | head -1)
test -f "$run/summary.json"
ldd "$run/source/external_sdk_linux_glyph_consumer" > /out/source-glyph-ldd.log
ldd "$run/package/external_sdk_linux_glyph_consumer" > /out/package-glyph-ldd.log
grep 'libpangoft2-1.0.so' /out/source-glyph-ldd.log
grep 'libpangoft2-1.0.so' /out/package-glyph-ldd.log
cmake --install "$run/source/graphicsui" --component Core --prefix /tmp/core-install > /out/core-install.log 2>&1
cmake -S /ui/tests/core-consumer -B /tmp/core-consumer -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/tmp/core-install > /out/core-configure.log 2>&1
cmake --build /tmp/core-consumer --parallel 4 > /out/core-build.log 2>&1
ctest --test-dir /tmp/core-consumer -V --no-tests=error --output-log /out/core-test.log
ldd /tmp/core-consumer/core_consumer > /out/core-ldd.log
if grep -E 'pango|harfbuzz|freetype|fontconfig|GraphicsSDK' /out/core-ldd.log; then echo 'Core leaked native renderer dependencies'; exit 1; fi
echo 'PASS installed Core without native renderer dependencies'
