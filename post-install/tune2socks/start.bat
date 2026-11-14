@echo off

net session >nul 2>&1
if %errorlevel% neq 0 (
    powershell -Command "Start-Process '%~f0' -Verb RunAs"
    exit /b
)

setlocal EnableDelayedExpansion

set proxy=host:port:user:password

for /f "tokens=1-4 delims=:" %%a in ("%proxy%") do (
    set host=%%a
    set port=%%b
    set user=%%c
    set pass=%%d
)

pushd "%~dp0"

tun2socks.exe --dns-addresses=8.8.8.8 --product-mode=yes --proxyserver=!host! --proxyport=!port! --proxyuser=!user! --proxypassword=!pass!

popd
