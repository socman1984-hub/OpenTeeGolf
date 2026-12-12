@echo off
rem Double-click to start OpenTeeGolf, then play at http://localhost:8080
cd /d "%~dp0"
rem The release zip carries its own Node.js in node\; otherwise use the installed one
set "NODE=node"
if exist "%~dp0node\node.exe" set "NODE=%~dp0node\node.exe"
rem The game opens your browser once it is running (on the next free port if 8080 is taken, or the
rem copy already running); after an update it passes --no-browser, as the page is already open
"%NODE%" server.js %*
rem (kept open only when something went wrong, to read why)
if errorlevel 1 pause
