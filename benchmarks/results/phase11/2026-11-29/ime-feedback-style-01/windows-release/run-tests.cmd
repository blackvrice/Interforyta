@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 > out\p11-17-ime-feedback-windows-01\test-devshell.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" --test-dir out/p11-17-ime-feedback-windows-01/build -V -R "^(core_application_host_contracts|core_text_contracts|core_settings_composition_contracts|application_host_win32_contracts)$" --no-tests=error --output-log out/p11-17-ime-feedback-windows-01/tests.log
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" --install out/p11-17-ime-feedback-windows-01/build --component Core --prefix out/p11-17-ime-feedback-windows-01/stage > out\p11-17-ime-feedback-windows-01\core-install.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" -S tests/core-consumer -B out/p11-17-ime-feedback-windows-01/consumer -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/source/GraphicsUI/out/p11-17-ime-feedback-windows-01/stage > out\p11-17-ime-feedback-windows-01\core-consumer-configure.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" --build out/p11-17-ime-feedback-windows-01/consumer --parallel 2 > out\p11-17-ime-feedback-windows-01\core-consumer-build.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" --test-dir out/p11-17-ime-feedback-windows-01/consumer -V --no-tests=error --output-log out/p11-17-ime-feedback-windows-01/core-consumer-tests.log
if errorlevel 1 exit /b 1
