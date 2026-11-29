@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 > out\p11-17-ime-feedback-windows-01\devshell.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" -S . -B out/p11-17-ime-feedback-windows-01/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_CORE_EXAMPLES=ON -DGUI_BUILD_SDK_ADAPTER=ON -DGFX_ENABLE_D3D12=ON -DGFX_ENABLE_VULKAN=OFF -DPython3_EXECUTABLE=C:/Users/black/AppData/Local/Programs/Python/Python314/python.exe > out\p11-17-ime-feedback-windows-01\configure.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" --build out/p11-17-ime-feedback-windows-01/build --parallel 4 --target gui_core_application_host_tests gui_core_text_tests gui_core_settings gui_win32_application_host_tests gui_sdk_settings > out\p11-17-ime-feedback-windows-01\build.log 2>&1
if errorlevel 1 exit /b 1
