@echo off
cd /d "%~dp0"
netsh advfirewall firewall add rule name="LogGuard lab" dir=in action=allow protocol=TCP localport=5555-6100,8091 remoteip=localsubnet
pause
