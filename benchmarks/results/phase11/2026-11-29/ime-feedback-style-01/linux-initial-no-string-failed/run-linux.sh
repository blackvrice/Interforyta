set -eu
cmake -S /ui -B /out/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_TEST_X11_EXTERNAL_XIM=ON -DGUI_BUILD_SDK_ADAPTER=OFF > /out/configure.log 2>&1 || { cat /out/configure.log; exit 1; }
cmake --build /out/build --parallel 4 --target gui_x11_host_tests gui_x11_xim_tests gui_core_application_host_tests gui_core_text_tests > /out/build.log 2>&1 || { tail -80 /out/build.log; exit 1; }
ctest --test-dir /out/build -V -R '^(x11_host_contracts|x11_external_xim_contracts|core_application_host_contracts|core_text_contracts)$' --no-tests=error --output-log /out/tests.log
