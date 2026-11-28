set -eu
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export VK_ICD_FILENAMES=$VK_DRIVER_FILES
export VK_LAYER_PATH=/validation
export XDG_RUNTIME_DIR=/tmp/graphicsui-runtime
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
export DISPLAY=:94
Xvfb "$DISPLAY" -screen 0 640x480x24 -nolisten tcp > /out/xvfb.log 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$server"
python3 /ui/tests/test_external_sdk_target.py --source /ui --sdk-source /sdk --scratch /ui/out/p11-05-linux-current-sdk-01 --cmake /usr/bin/cmake --generator Ninja --configuration Release --parallel 4 --images --surface --vulkan-software --vulkan-headers /sdk/.deps/Vulkan-Headers
