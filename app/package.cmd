@echo off
rem Gathers everything needed to run Pontella into one folder. Usage: package.cmd <Qt> <OpenSSL> <FFmpeg> <build> <destination>
setlocal
mkdir "%~5" 2>nul
copy /y "%~4\pontella.exe" "%~5\Pontella.exe" >nul || exit /b 1
copy /y "%~4\pontella-displays.exe" "%~5" >nul || exit /b 1
copy /y "%~4\pontella-camera.dll" "%~5" >nul || exit /b 1
xcopy /y /i /q "%~dp0installers\driver\MttVDD.*" "%~5\driver" >nul || exit /b 1
copy /y "%~2\bin\libssl-3-x64.dll" "%~5" >nul || exit /b 1
copy /y "%~2\bin\libcrypto-3-x64.dll" "%~5" >nul || exit /b 1
copy /y "%~3\bin\avcodec-*.dll" "%~5" >nul || exit /b 1
copy /y "%~3\bin\avutil-*.dll" "%~5" >nul || exit /b 1
copy /y "%~3\bin\swresample-*.dll" "%~5" >nul || exit /b 1
copy /y "%~3\bin\swscale-*.dll" "%~5" >nul || exit /b 1
"%~1\bin\windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime "%~5\Pontella.exe" >nul
if not exist "%~5\tls" mkdir "%~5\tls"
copy /y "%~1\plugins\tls\qopensslbackend.dll" "%~5\tls" >nul || exit /b 1
del "%~5\tls\qschannelbackend.dll" "%~5\tls\qcertonlybackend.dll" 2>nul
