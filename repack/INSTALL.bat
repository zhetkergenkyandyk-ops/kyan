@echo off
setlocal
cd /d "%~dp0"
title NOL - install
echo.
echo   NOL: sborka iz chastey / joining parts...
if not exist NOL.part00 (echo   Net faylov NOL.part00.. Raspakuyte arhiv repozitoriya celikom. & pause & exit /b 1)
copy /b NOL.part00+NOL.part01+NOL.part02+NOL.part03+NOL.part04+NOL.part05+NOL.part06+NOL.part07+NOL.part08+NOL.part09 NOL.zip >nul
if errorlevel 1 (echo   Oshibka: malo mesta na diske ili net chastey. & pause & exit /b 1)
echo   Proverka / checking...
certutil -hashfile NOL.zip SHA256 | findstr /i "35f30bea1ef82395637c437f61ee06d6a227d0fd44c64e7c5d5093d39a852414" >nul
if errorlevel 1 (echo   Oshibka: chasti povrezhdeny, skachayte zanovo. & del NOL.zip & pause & exit /b 1)
echo   Raspakovka / unpacking...
if not exist "..\NOL" mkdir "..\NOL"
tar -xf NOL.zip -C "..\NOL" 2>nul
if errorlevel 1 powershell -NoProfile -Command "Expand-Archive -Force -LiteralPath 'NOL.zip' -DestinationPath '..\NOL'"
if not exist "..\NOL\NOL.exe" (echo   Oshibka raspakovki. & pause & exit /b 1)
del NOL.zip
echo   Obnovlenie 1.1 / update 1.1...
copy /b UPD.part00+UPD.part01+UPD.part02 UPD.zip >nul
if errorlevel 1 (echo   Oshibka: net faylov UPD.part ili malo mesta. & pause & exit /b 1)
certutil -hashfile UPD.zip SHA256 | findstr /i "1c6059c40ed64a6d2cd7f11c46d9f52a20fc5ae68f82b1f9478fbd3672ad7cec" >nul
if errorlevel 1 (echo   Oshibka: chasti obnovleniya povrezhdeny, skachayte zanovo. & del UPD.zip & pause & exit /b 1)
tar -xf UPD.zip -C "..\NOL" 2>nul
if errorlevel 1 powershell -NoProfile -Command "Expand-Archive -Force -LiteralPath 'UPD.zip' -DestinationPath '..\NOL'"
if not exist "..\NOL\game\story4.lua" (echo   Oshibka raspakovki obnovleniya. & pause & exit /b 1)
del UPD.zip
echo.
echo   Gotovo: papka NOL, zapusk NOL.exe
start "" explorer "..\NOL"
pause
