@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 > out\p13-01-document-windows-02\matrix-devshell.log 2>&1
if errorlevel 1 exit /b 1
"C:\Users\black\AppData\Local\Programs\Python\Python314\python.exe" tools/document_buffer_study.py run --exe out/p13-01-document-windows-02/build/gui_document_buffer_study.exe --output out/p13-01-document-windows-02/matrix --platform windows-msvc-native
if errorlevel 1 exit /b 1
