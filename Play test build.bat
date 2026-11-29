@echo off
rem Play the game as it is in the project right now (the latest built code and assets), before a
rem release - no packaging. It keeps its own settings, not the installed game's.
rem   Play test build.bat          the menu
rem   Play test build.bat -range   straight to the driving range
start "" "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0unreal\OpenTeeGolf\OpenTeeGolf.uproject" -game %*
