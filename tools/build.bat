@echo off
rem Configures and builds the port without prompts. Output: out\build\release\SpyHunter2.exe
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR echo Visual Studio with the C++ build tools was not found. & exit /b 1
call "%VSDIR%\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >nul 2>nul
set "VSCMAKE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "PATH=%PATH%;%VSCMAKE%\CMake\bin;%VSCMAKE%\Ninja;%VSDIR%\VC\Tools\Llvm\x64\bin"
if exist "%ProgramFiles%\LLVM\bin\clang++.exe" set "PATH=%ProgramFiles%\LLVM\bin;%PATH%"
cd /d "%~dp0.."
if not exist out\build\release\build.ninja cmake --preset release || exit /b 1
findstr /b /l /c:"[symbols]" config\game.toml >nul 2>nul && goto :game
cmake --build out\build\release --target xbe_symbols || exit /b 1
out\build\release\xbe_symbols.exe assets\default.xbe sdk\xdk --library SpyHunter2.dll --out config\game.toml || exit /b 1
:game
cmake --build out\build\release %* || exit /b 1
rem The exe rebuilds the DLL itself when a stamp file disagrees or the DLL is older than the exe. This build's DLL
rem is the current one: no stamp, and a fresh time.
del out\build\release\SpyHunter2_built.txt 2>nul
copy /b out\build\release\SpyHunter2.dll+,, out\build\release\SpyHunter2.dll >nul
echo BUILD OK
