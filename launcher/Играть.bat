@echo off
rem Иллюзия тени — запуск с озвучкой
chcp 65001 >nul
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0voice_player.ps1"
if errorlevel 1 start "" Quanta.exe --run game
