@echo off
rem Installs FM-1 Native: the VST3 in Common Files, the app in Program Files, a Start menu shortcut
cd /d "%~dp0"
set VST=%CommonProgramFiles%\VST3
set APP=%ProgramFiles%\FM-1 Native
if not exist "%VST%" mkdir "%VST%"
if exist "%VST%\FM-1 Native.vst3" rmdir /s /q "%VST%\FM-1 Native.vst3"
xcopy /e /i /q /y "FM-1 Native.vst3" "%VST%\FM-1 Native.vst3" >nul || goto fail
if not exist "%APP%" mkdir "%APP%"
copy /y "FM-1 Native App\*" "%APP%\" >nul || goto fail
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('CommonPrograms')+'\FM-1 Native.lnk'); $s.TargetPath=$env:APP+'\FM-1 Native.exe'; $s.Save()"
echo Installed. Rescan VST3s in your DAW; the app is in the Start menu.
pause
exit /b 0
:fail
echo Could not copy the files. Right-click install-windows.bat and choose Run as administrator.
pause
exit /b 1
