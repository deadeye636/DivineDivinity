@echo off
setlocal
rem Opens the window that creates the HD textures. See docs/create-hd-textures.md.
cd /d "%~dp0"
rem Python and its packages are set up once. The number in the mark goes up when other packages are needed.
set "HOME_DIR=%LOCALAPPDATA%\DivineDivinityHD\python"
set "MARK=%HOME_DIR%\ready-1"
if exist "%MARK%" call :check && goto open
if exist "%MARK%" del "%MARK%"

set "PATH=%PATH%;%USERPROFILE%\.local\bin;%LOCALAPPDATA%\Microsoft\WinGet\Links"
where uv >nul 2>nul && goto prepare
echo The tool "uv" is missing. It fetches Python and everything else that is needed.
choice /m "Install uv now with winget"
if errorlevel 2 exit /b 1
winget install --id astral-sh.uv -e
where uv >nul 2>nul && goto prepare
echo uv is not ready yet. Start this file again. If that does not help, install uv from https://docs.astral.sh/uv/.
pause
exit /b 1

:prepare
echo Getting ready. This takes a few minutes, only the first time.
rem A virus scanner may hold a new file for a moment, so there are three tries.
for /l %%i in (1,1,3) do if not exist "%MARK%" call :setup
if exist "%MARK%" goto open
echo Python could not be set up. The reason is above.
pause
exit /b 1

:open
start "" "%HOME_DIR%\Scripts\pythonw.exe" "%~dp0tools\textures\window.py" %*
exit /b 0

:setup
uv venv -q --clear --python 3.13 "%HOME_DIR%" || goto wait
uv pip install -q --python "%HOME_DIR%\Scripts\python.exe" lzallright numpy pillow scipy etcpak texture2ddecoder || goto wait
call :check || goto wait
echo ready> "%MARK%"
exit /b 0
:check
"%HOME_DIR%\Scripts\python.exe" -c "import tkinter, lzallright, numpy, PIL, scipy, etcpak, texture2ddecoder"
exit /b %errorlevel%

:wait
ping -n 6 127.0.0.1 >nul
exit /b 1
