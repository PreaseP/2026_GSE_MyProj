@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "SaveVS=%%i"
call "%SaveVS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0.."
if not exist x64\SaveTests mkdir x64\SaveTests
cl /nologo /EHsc /std:c++14 /utf-8 /W4 /D_CRT_SECURE_NO_WARNINGS /I SimpleGame tools\test_save.cpp SimpleGame\SaveGame.cpp SimpleGame\WorldSociety.cpp SimpleGame\NpcBehavior.cpp SimpleGame\PlayerStats.cpp SimpleGame\QuestJournal.cpp SimpleGame\RuntimeFiles.cpp /Fo:x64\SaveTests\ /Fe:x64\SaveTests\test_save.exe
if errorlevel 1 (
    popd
    exit /b 1
)
x64\SaveTests\test_save.exe
set "SaveResult=%errorlevel%"
popd
exit /b %SaveResult%
