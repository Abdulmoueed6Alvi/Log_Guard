@echo off
cd /d "%~dp0"
netsh advfirewall firewall delete rule name="LogGuard lab"
pause
