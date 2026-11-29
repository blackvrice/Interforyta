set -eu
cmake -S /ui -B /tmp/graphicsui -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS='-fsanitize=address -fno-omit-frame-pointer' -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address -DBUILD_TESTING=ON -DGUI_BUILD_X11_HOST=ON -DGUI_BUILD_SDK_ADAPTER=OFF > /out/configure.log 2>&1
cmake --build /tmp/graphicsui --parallel 3 --target gui_x11_host_tests gui_core_application_host_tests > /out/build.log 2>&1 || { tail -70 /out/build.log; exit 1; }
set +e
ctest --test-dir /tmp/graphicsui -V -R '^(x11_host_contracts|core_application_host_contracts)$' --no-tests=error --output-log /out/tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/detail.log
exit "$status"
