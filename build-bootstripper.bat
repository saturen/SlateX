@echo off
@REM SlateX - 2026

setlocal
set "CONFIG=Debug"
set "CLEAN="

for %%A in (%*) do (
    if /i "%%A"=="debug" set "CONFIG=Debug"
    if /i "%%A"=="clean" set "CLEAN=1"
)

pushd "%~dp0"

if not defined VCPKG_ROOT (
    echo [bootstrapponer] VCPKG_ROOT is not set
    popd
    exit /b 1
)

if defined CLEAN if exist build-bootstrapper rmdir /s /q build-bootstrapper

cmake -S Bootstrapper -B build-bootstrapper ^
    -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake ^
    -DVCPKG_TARGET_TRIPLET=x64-windows-static ^
    -DSLATEX_STATIC_CRT=ON
if errorlevel 1 (
    echo [bootstripper] configure failed
    popd
    exit /b 1
)

cmake --build build-bootstrapper --config %CONFIG% --parallel
if errorlevel 1 (
    echo [bootstrappr] build failed
    popd
    exit /b 1
)

popd
echo [bootstriper] OK (%CONFIG%, onefile) -^> build-bootstrapper\%CONFIG%\SlateXBootstrapper.exe
exit /b 0