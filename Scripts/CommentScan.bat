@echo off

REM Comment scanner: writes MissingClassComments.md / MissingFunctionComments.md to the repository root.
REM   CommentScan.bat                 filtered list
REM   CommentScan.bat --all           all items
REM   CommentScan.bat --ranking 50    also print top 50 long functions with few comments

cd /d "%~dp0"

powershell -ExecutionPolicy Bypass -NoProfile -File "%~dp0src\CommentScan.ps1" %*

pause
