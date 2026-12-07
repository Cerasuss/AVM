@echo off
rem Build AVM with Visual Studio 2026 (x64, RelWithDebInfo)
setlocal

cd /d "%~dp0.."

where cmake >nul 2>nul
if errorlevel 1 (
    echo error: cmake not found in PATH
    exit /b 1
)

cmake --preset windows-vs2026
if errorlevel 1 (
    echo error: configure failed
    exit /b 1
)

cmake --build --preset windows-vs2026
if errorlevel 1 (
    echo error: build failed
    exit /b 1
)

echo Build succeeded: build\vs2026\RelWithDebInfo\avm.exe
echo Run: build\vs2026\RelWithDebInfo\avm.exe --config configs\static_demo.yaml
endlocal
