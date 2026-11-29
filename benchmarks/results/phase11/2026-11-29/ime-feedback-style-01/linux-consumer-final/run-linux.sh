set -eu
cmake -S /ui -B /tmp/core -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE='-O2 -DNDEBUG' -DBUILD_TESTING=OFF -DGUI_BUILD_SDK_ADAPTER=OFF -DGUI_BUILD_X11_HOST=OFF >/out/configure.log 2>&1
cmake --build /tmp/core --parallel 3 --target GraphicsUICore >/out/build.log 2>&1
cmake --install /tmp/core --component Core --prefix /tmp/stage >/out/core-install.log
cmake -S /ui/tests/core-consumer -B /tmp/consumer -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/tmp/stage >/out/core-consumer-configure.log 2>&1
cmake --build /tmp/consumer --parallel 2 >/out/core-consumer-build.log 2>&1
ctest --test-dir /tmp/consumer -V --no-tests=error --output-log /out/tests.log
ldd /tmp/consumer/core_consumer >/out/core-ldd.log
if grep -Ei 'GraphicsSDK|pango|harfbuzz|fontconfig|freetype|vulkan|X11|xcb|gtk|Xtst|imdkit' /out/core-ldd.log; then exit 1; fi
