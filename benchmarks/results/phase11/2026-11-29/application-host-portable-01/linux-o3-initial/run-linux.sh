set -eu
uname -a > /out/environment.log
cat /etc/os-release >> /out/environment.log
c++ --version >> /out/environment.log
cmake --version >> /out/environment.log
cmake -S /ui -B /tmp/graphicsui -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_SDK_ADAPTER=OFF > /out/configure.log 2>&1
cmake --build /tmp/graphicsui --parallel 3 --target gui_core_contract_tests gui_core_lifecycle_tests gui_core_state_tests gui_core_input_tests gui_core_application_host_tests gui_core_layout_tests gui_core_docking_tests gui_core_render_tests gui_core_style_tests gui_core_controls_tests gui_core_scroll_tests gui_core_data_view_tests gui_core_text_tests gui_core_hello_world gui_core_settings gui_core_virtual_list gui_core_data_views gui_core_visual_effects gui_core_screens gui_core_inspector gui_core_snapshot_learning gui_docking_demo gui_media_editor_demo gui_game_editor_demo gui_game_graph_demo > /out/build.log 2>&1 || { tail -60 /out/build.log; exit 1; }
set +e
ctest --test-dir /tmp/graphicsui -V -R '^(core_.*contracts|docking_demo_contracts|(media|game)_editor_demo_contracts|game_graph_demo_contracts)$' --no-tests=error --output-log /out/regression-tests.log
status=$?
cp /tmp/graphicsui/Testing/Temporary/LastTest.log /out/regression-detail.log
set -e
if [ "$status" -ne 0 ]; then exit "$status"; fi
cmake --install /tmp/graphicsui --component Core --prefix /tmp/graphicsui-stage > /out/core-install.log
cmake -S /ui/tests/core-consumer -B /tmp/consumer -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/tmp/graphicsui-stage > /out/core-consumer-configure.log 2>&1
cmake --build /tmp/consumer --parallel 2 > /out/core-consumer-build.log 2>&1
ctest --test-dir /tmp/consumer -V --no-tests=error --output-log /out/core-consumer-tests.log
ldd /tmp/consumer/core_consumer > /out/core-consumer-ldd.log
if grep -Ei 'GraphicsSDK|pango|harfbuzz|fontconfig|freetype|vulkan|X11|xcb|gtk' /out/core-consumer-ldd.log; then
    echo "Unexpected OS/GPU dependency in installed Core consumer"; exit 1
fi
echo "Installed Core consumer has no OS/GPU framework dependency"
