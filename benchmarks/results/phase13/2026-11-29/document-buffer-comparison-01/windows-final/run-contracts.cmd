@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 > out\p13-01-document-windows-02\devshell.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" -S . -B out/p13-01-document-windows-02/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DGUI_BUILD_DOCUMENT_BUFFER_STUDY=ON -DGUI_BUILD_SDK_ADAPTER=OFF -DPython3_EXECUTABLE=C:/Users/black/AppData/Local/Programs/Python/Python314/python.exe > out\p13-01-document-windows-02\configure.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe" --build out/p13-01-document-windows-02/build --parallel 2 --target gui_document_buffer_study > out\p13-01-document-windows-02\build.log 2>&1
if errorlevel 1 (type out\p13-01-document-windows-02\build.log & exit /b 1)
"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" --test-dir out/p13-01-document-windows-02/build -V -R "^document_buffer_(contracts|driver_contracts)$" --no-tests=error --output-log out/p13-01-document-windows-02/tests.log
if errorlevel 1 exit /b 1
