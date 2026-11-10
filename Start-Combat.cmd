@echo off
setlocal
if not exist "%~dp0build\wrecklight.exe" (
  echo Build Wrecklight first using the instructions in README.md.
  pause
  exit /b 1
)
"%~dp0build\wrecklight.exe" --combat
