@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 > out\p11-17-ime-feedback-windows-01\gpu-devshell.log 2>&1
if errorlevel 1 exit /b 1
out\p11-17-ime-feedback-windows-01\build\gui_sdk_settings.exe --verify-ime --warp --validation > out\p11-17-ime-feedback-windows-01\ime-validation.log 2>&1
if errorlevel 1 (type out\p11-17-ime-feedback-windows-01\ime-validation.log & exit /b 1)
type out\p11-17-ime-feedback-windows-01\ime-validation.log
