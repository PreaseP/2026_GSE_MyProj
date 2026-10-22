@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "GltfVS=%%i"
call "%GltfVS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0.."
if not exist x64\GltfTests mkdir x64\GltfTests
cl /nologo /EHsc /std:c++14 /utf-8 /W4 /D_CRT_SECURE_NO_WARNINGS /I SimpleGame tools\test_gltf.cpp SimpleGame\GltfAsset.cpp SimpleGame\ModelLibrary.cpp SimpleGame\RuntimeFiles.cpp /Fo:x64\GltfTests\ /Fe:x64\GltfTests\test_gltf.exe
if errorlevel 1 exit /b 1
x64\GltfTests\test_gltf.exe
set "GltfResult=%errorlevel%"
popd
exit /b %GltfResult%
