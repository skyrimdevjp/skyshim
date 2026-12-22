@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
if errorlevel 1 exit /b 1
set VCPKG_ROOT=E:\work\work_skyrim\src\SE\skse\vcpkg
cd /d "%~dp0"
if not exist build-se\CMakeCache.txt (
  cmake -S . -B build-se -G Ninja -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_TOOLCHAIN_FILE=E:/work/work_skyrim/src/SE/skse/vcpkg/scripts/buildsystems/vcpkg.cmake ^
    -DVCPKG_TARGET_TRIPLET=x64-windows-static-md ^
    -DSKYRIM_SUPPORT_AE=OFF
  if errorlevel 1 exit /b 1
)
cmake --build build-se -j 2
exit /b %ERRORLEVEL%
