set -eu
cmake -S /ui -B /tmp/core -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_DOCUMENT_BUFFER_STUDY=OFF -DGUI_BUILD_SDK_ADAPTER=OFF >/out/configure.log 2>&1
cmake --build /tmp/core --target help >/out/targets.log
ctest --test-dir /tmp/core -N >/out/test-list.log
if grep -E 'gui_document_buffer_study' /out/targets.log; then exit 1; fi
if grep -E 'document_buffer_(contracts|driver_contracts)' /out/test-list.log; then exit 1; fi
cmake --build /tmp/core --parallel 3 --target gui_core_text_tests gui_core_application_host_tests >/out/build.log 2>&1
ctest --test-dir /tmp/core -V -R '^(core_text_contracts|core_application_host_contracts)$' --no-tests=error --output-log /out/tests.log
