@echo off
setlocal enabledelayedexpansion

cd ../

set /p SUBJECT_NAME="Please Input SubjectName: "

:LOOP
echo.
echo ------------------------------------
set /p INPUT_NUM="Enter 4-digit number: "

REM --- Input Validation ---
REM 1. Empty check
if "%INPUT_NUM%"=="" (
    echo [ERROR] Input is empty. Please enter 4 digits.
    goto LOOP
)

REM 2. Length check (Error if 5th character exists)
if not "%INPUT_NUM:~4,1%"=="" (
    echo [ERROR] Input must be exactly 4 digits.
    goto LOOP
)

REM 3. Numeric check
echo %INPUT_NUM%| findstr /r "^[0-9][0-9][0-9][0-9]$" > nul
if errorlevel 1 (
    echo [ERROR] Input contains non-numeric characters.
    goto LOOP
)

REM --- String Formatting ---
set "AB=%INPUT_NUM:~0,2%"
set "CD=%INPUT_NUM:~2,2%"

set "TAG_NAME=%SUBJECT_NAME%_%AB%_%CD%"

REM --- Get current commit ---
set "HEAD_SHA="
for /f "delims=" %%i in ('git rev-parse HEAD') do set "HEAD_SHA=%%i"
if "%HEAD_SHA%"=="" (
    echo [ERROR] Failed to get current commit.
    goto LOOP
)

REM --- Current commit must exist on remote ---
set "PUSHED="
for /f "delims=" %%i in ('git branch -r --contains %HEAD_SHA% 2^>nul') do set "PUSHED=1"
if not defined PUSHED (
    echo [ERROR] Current commit %HEAD_SHA% is not pushed. Please push first.
    goto LOOP
)

REM --- Remove existing release / tag ---
gh release view "%TAG_NAME%" > nul 2>&1
if not errorlevel 1 (
    echo Release %TAG_NAME% already exists. Deleting...
    gh release delete "%TAG_NAME%" --yes --cleanup-tag
)

git ls-remote --exit-code --tags origin "refs/tags/%TAG_NAME%" > nul 2>&1
if not errorlevel 1 (
    echo Remote tag %TAG_NAME% already exists. Deleting...
    git push origin ":refs/tags/%TAG_NAME%"
)

git tag -d "%TAG_NAME%" > nul 2>&1

echo.
echo Creating release... [%TAG_NAME%] at %HEAD_SHA%

REM Execute gh release create
gh release create "%TAG_NAME%" --target "%HEAD_SHA%" --title "%TAG_NAME%" --notes ""

if %ERRORLEVEL% equ 0 (
    echo [SUCCESS] Released %TAG_NAME% successfully.
) else (
    echo [ERROR] Failed to create release %TAG_NAME%.
)

goto LOOP