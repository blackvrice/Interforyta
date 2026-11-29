set -eu
if pkg-config --exists xcb-imdkit; then echo "unexpected fixture package"; exit 1; fi
if cmake -S /ui -B /tmp/negative-host -G Ninja -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=OFF -DGUI_TEST_X11_EXTERNAL_XIM=ON >/out/negative-host.log 2>&1; then exit 1; fi
grep 'requires GUI_BUILD_X11_HOST and BUILD_TESTING' /out/negative-host.log
if cmake -S /ui -B /tmp/negative-package -G Ninja -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_TEST_X11_EXTERNAL_XIM=ON >/out/negative-package.log 2>&1; then exit 1; fi
grep "Package 'xcb-imdkit'" /out/negative-package.log
cmake -S /ui -B /tmp/default-host -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_BUILD_SDK_ADAPTER=OFF >/out/configure.log 2>&1
cmake --build /tmp/default-host --parallel 3 --target gui_x11_host_tests >/out/build.log 2>&1
ctest --test-dir /tmp/default-host -V -R '^x11_host_contracts$' --no-tests=error --output-log /out/tests.log
ldd /tmp/default-host/gui_x11_host_tests >/out/host-ldd.log
if grep -i imdkit /out/host-ldd.log; then exit 1; fi
