@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "InteractionVS=%%i"
call "%InteractionVS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0.."
if not exist x64\InteractionTests mkdir x64\InteractionTests
cl /nologo /EHsc /std:c++14 /utf-8 /W4 /I SimpleGame tools\test_interaction.cpp SimpleGame\WorldSociety.cpp SimpleGame\NpcBehavior.cpp SimpleGame\InteractionPath.cpp SimpleGame\NpcInteraction.cpp /Fo:x64\InteractionTests\ /Fe:x64\InteractionTests\test_interaction.exe
if errorlevel 1 (
    popd
    exit /b 1
)
x64\InteractionTests\test_interaction.exe
set "InteractionResult=%errorlevel%"
popd
exit /b %InteractionResult%
