@echo off
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86
if errorlevel 1 (
  echo vcvarsall failed
  pause
  exit /b 1
)
cd /d "%~dp0"
cl /nologo /LD /O2 /W3 /D_CRT_SECURE_NO_WARNINGS CVTouchAPI.c /link /DEF:CVTouchAPI.def user32.lib winmm.lib /OUT:"%~dp0CVTouchAPI.dll"
if errorlevel 1 (
  echo build failed
  pause
  exit /b 1
)
if not exist "%~dp0..\CVTouchAPI.nexio.dll" if exist "%~dp0..\CVTouchAPI.dll" (
  copy /Y "%~dp0..\CVTouchAPI.dll" "%~dp0..\CVTouchAPI.nexio.dll"
  if errorlevel 1 (
    echo backup to CVTouchAPI.nexio.dll failed
    pause
    exit /b 1
  )
  echo backed up %~dp0..\CVTouchAPI.dll
  echo to %~dp0..\CVTouchAPI.nexio.dll
)
copy /Y "%~dp0CVTouchAPI.dll" "%~dp0..\CVTouchAPI.dll"
if errorlevel 1 (
  echo built TouchPatch\CVTouchAPI.dll
  echo copy to the game folder failed. Close Client.exe and run this again.
  pause
  exit /b 1
)
del /q "%~dp0CVTouchAPI.obj" "%~dp0CVTouchAPI.lib" "%~dp0CVTouchAPI.exp" 2>nul
echo built %~dp0CVTouchAPI.dll
echo copied %~dp0..\CVTouchAPI.dll
exit /b 0
