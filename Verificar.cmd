@echo off
cd /d "%~dp0"
Testes.exe && BIOS.exe
if errorlevel 1 echo ERRO nos testes
pause
