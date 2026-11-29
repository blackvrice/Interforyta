set -eu
cat /etc/os-release > /out/environment.log
c++ --version >> /out/environment.log
cmake --version >> /out/environment.log
cmake -S /ui -B /tmp/graphicsui -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_SDK_ADAPTER=OFF > /out/configure.log 2>&1
cmake --build /tmp/graphicsui --parallel 3 --target gui_core_settings gui_core_inspector gui_core_screens gui_core_application_host_tests > /out/build.log 2>&1 || { tail -60 /out/build.log; exit 1; }
set +e
ctest --test-dir /tmp/graphicsui -V -R '^core_(settings_.*contracts|example_lifetime_contracts|application_host_contracts|inspector_contracts|layout_debugger_contracts|binding_inspector_contracts|common_screen.*contracts|screens.*contracts)$' --no-tests=error --output-log /out/headless-tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/headless-detail.log
exit "$status"
