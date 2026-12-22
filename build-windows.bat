@echo off
@REM SlateX - 2026
@REM usage: build-windows.bat [release] [clean]

setlocal
set "CONFIG=Debug"
set "CLEAN="

for %%A in (%*) do (
    if /i "%%A"=="release" set "CONFIG=Release"
    if /i "%%A"=="clean" set "CLEAN=1"
)

pushd "%~dp0"

if defined CLEAN if exist build\CMakeCache.txt del /q build\CMakeCache.txt

rem pin the generator explicitly. cmake defaults to the NEWEST Visual
rem Studio it can find, and the VS18 2026 instance on this machine is
rem half-registered ("directory exists, but the instance is not known
rem to the Visual Studio Installer"). vcpkg already built every
rem dependency with the VS2019 toolchain (14.29), so 16 2019 is the
rem matching generator.
set "GENERATOR=Visual Studio 16 2019"

rem if a previous configure recorded a DIFFERENT generator, drop only
rem the config artifacts (CMakeCache.txt + CMakeFiles). build\vcpkg_installed
rem stays untouched - vcpkg revalidates it against the manifest in seconds,
rem nothing rebuilds.
if exist build\CMakeCache.txt (
    findstr /C:"CMAKE_GENERATOR:INTERNAL=%GENERATOR%" build\CMakeCache.txt >nul 2>&1
    if errorlevel 1 (
        echo [build] build dir was configured for a different generator, clearing config cache only
        del /q build\CMakeCache.txt
        if exist build\CMakeFiles rmdir /s /q build\CMakeFiles
    )
)

set "TOOLCHAIN="
if defined VCPKG_ROOT if exist "%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" set "TOOLCHAIN=-DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake"

cmake -S . -B build -G "%GENERATOR%" -A x64 %TOOLCHAIN%
if errorlevel 1 (
    echo [build] configure failed
    popd
    exit /b 1
)

cmake --build build --config %CONFIG% --parallel
if errorlevel 1 (
    echo [build] build failed
    popd
    exit /b 1
)

popd
echo [build] OK (%CONFIG%)
exit /b 0
