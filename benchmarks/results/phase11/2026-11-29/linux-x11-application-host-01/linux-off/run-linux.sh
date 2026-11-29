set -eu
cmake -S /ui -B /tmp/core-off -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_SDK_ADAPTER=OFF > /out/configure.log 2>&1
cmake --build /tmp/core-off --parallel 3 --target gui_core_application_host_tests > /out/build.log 2>&1
ctest --test-dir /tmp/core-off -V -R '^core_application_host_contracts$' --no-tests=error --output-log /out/tests.log
ldd /tmp/core-off/gui_core_application_host_tests > /out/core-ldd.log
if grep -Ei 'libX11|libxcb|libXtst|libpango|vulkan|GraphicsSDK' /out/core-ldd.log; then exit 1; fi
set +e
cmake -S /ui -B /tmp/host-missing -G Ninja -DBUILD_TESTING=OFF -DGUI_BUILD_X11_HOST=ON > /out/negative-configure.log 2>&1
status=$?
set -e
if [ "$status" -eq 0 ] || ! grep -qi 'x11-xcb' /out/negative-configure.log; then cat /out/negative-configure.log; exit 1; fi
printf 'PASS default OFF without X11-XCB development package and explicit ON rejection (%s)\n' "$status" > /out/negative-summary.log
cat /out/negative-summary.log
