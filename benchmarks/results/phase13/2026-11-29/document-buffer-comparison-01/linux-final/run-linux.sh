set -eu
uname -a > /out/environment.log
lscpu >> /out/environment.log
c++ --version >> /out/environment.log
cmake --version >> /out/environment.log
cmake -S /ui -B /out/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_DOCUMENT_BUFFER_STUDY=ON -DGUI_BUILD_SDK_ADAPTER=OFF > /out/configure.log 2>&1
cmake --build /out/build --parallel 2 --target gui_document_buffer_study > /out/build.log 2>&1 || { cat /out/build.log; exit 1; }
ctest --test-dir /out/build -R '^document_buffer_(contracts|driver_contracts)$' -V --no-tests=error --output-log /out/tests.log
