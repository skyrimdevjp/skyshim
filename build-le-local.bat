@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvarsamd64_x86.bat" -vcvars_ver=14.44
if errorlevel 1 exit /b 1
set VCPKG_ROOT=E:\work\work_skyrim\src\SE\skse\vcpkg
cd /d "%~dp0"
if not exist "build-le\deps\x86-windows-static-md\include\mimalloc.h" (
  echo Installing 32-bit mimalloc and tbb into build-le\deps ...
  "%VCPKG_ROOT%\vcpkg.exe" install mimalloc tbb --triplet x86-windows-static-md --classic --vcpkg-root "%VCPKG_ROOT%" --x-install-root="%CD%\build-le\deps"
  if errorlevel 1 exit /b 1
)
if not exist build-le\CMakeCache.txt (
  cmake --preset le-1-9-32
  if errorlevel 1 exit /b 1
)
cmake --build build-le -j 2
exit /b %ERRORLEVEL%