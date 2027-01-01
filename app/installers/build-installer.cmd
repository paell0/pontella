@echo off
rem Builds the Windows installer. Usage: build-installer.cmd <Qt> <OpenSSL> <FFmpeg> <build> <output>
rem Places the staged files in <output>\package and, if Inno Setup 7.0.2 or later is present, the installer in <output>.
setlocal
if "%~5"=="" echo Usage: build-installer.cmd ^<Qt^> ^<OpenSSL^> ^<FFmpeg^> ^<build^> ^<output^>& exit /b 1
set "P=%~f5\package"
if exist "%P%" echo "%P%" already exists: delete it first to avoid mixing versions.& exit /b 1
for /f "tokens=3" %%v in ('findstr /b /c:"project(pontella VERSION" "%~dp0..\CMakeLists.txt"') do set V=%%v
if not defined V echo Version not found in CMakeLists.txt.& exit /b 1
call "%~dp0..\package.cmd" "%~1" "%~2" "%~3" "%~4" "%P%" || exit /b 1

rem Visual C++ runtime: ship its DLLs next to the program, as Microsoft allows for the Redist folder
set VS=
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VS=%%i"
set /p R=<"%VS%\VC\Auxiliary\Build\Microsoft.VCRedistVersion.default.txt"
for /d %%d in ("%VS%\VC\Redist\MSVC\%R%\x64\Microsoft.VC*.CRT") do copy /y "%%d\*.dll" "%P%" >nul
if not exist "%P%\vcruntime140.dll" echo Missing Visual C++ runtime in "%VS%".& exit /b 1

mkdir "%P%\licencias"
copy /y "%~dp0licenses\*.txt" "%P%\licencias" >nul || exit /b 1
copy /y "%~dp0controlador\LICENSE" "%P%\licencias\Virtual-Display-Driver.txt" >nul || exit /b 1
copy /y "%~3\LICENSE.txt" "%P%\licencias\FFmpeg.txt" >nul || exit /b 1

if /i "%~6"=="--stage-only" exit /b 0
set ISCC=
for %%i in ("%ProgramFiles%\Inno Setup 7\ISCC.exe" "%LocalAppData%\Programs\Inno Setup 7\ISCC.exe") do if exist %%i set "ISCC=%%~i"
if not defined ISCC echo Missing Inno Setup ^(jrsoftware.org^). Staged files are in "%P%".& exit /b 1
"%ISCC%" /Qp "/DVersion=%V%" "/DPackage=%P%" "/O%~f5" "%~dp0pontella.iss"
