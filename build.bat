@echo off
rem SceneForge build (calls build.ps1, uses g++ from D:\AI\tools\w64devkit)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
exit /b %ERRORLEVEL%
