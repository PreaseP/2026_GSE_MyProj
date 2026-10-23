@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "MonitorVS=%%i"
call "%MonitorVS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0.."
if not exist x64\SocietyTests mkdir x64\SocietyTests
cl /nologo /EHsc /std:c++14 /utf-8 /W4 /I SimpleGame tools\test_monitor_snapshot.cpp SimpleGame\WorldSociety.cpp SimpleGame\NpcBehavior.cpp SimpleGame\MonitoringSnapshot.cpp SimpleGame\RuntimeFiles.cpp /Fo:x64\SocietyTests\ /Fe:x64\SocietyTests\test_monitor_snapshot.exe
if errorlevel 1 exit /b 1
python tools\test_monitoring.py --snapshot-exe x64\SocietyTests\test_monitor_snapshot.exe
set "MonitorResult=%errorlevel%"
popd
exit /b %MonitorResult%
