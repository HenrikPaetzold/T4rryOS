@echo off
rem T4rry diagnostics console, Windows. Needs only Python 3.9+ (or uv): the first
rem start sets up diagnostics\.venv with requirements.txt. Arguments pass through.
rem Plain gotos, no parenthesised blocks: %errorlevel% inside a block is read
rem before the block runs.
setlocal
set "HERE=%~dp0"
set "VENV=%HERE%.venv"
set "PY=%VENV%\Scripts\python.exe"
set "REQ=%HERE%requirements.txt"
set "STAMP=%VENV%\installed-requirements.txt"

if not exist "%PY%" goto setup
fc /b "%REQ%" "%STAMP%" >nul 2>&1 || goto setup
goto run

:setup
echo t4rry-diag: setting up %VENV% (first start, or requirements.txt changed)
if exist "%VENV%" rmdir /s /q "%VENV%"
where uv >nul 2>&1 && goto setup_uv
where py >nul 2>&1 && goto setup_py
python -m venv "%VENV%" || goto nopython
goto install

:setup_py
py -3 -m venv "%VENV%" || goto nopython
goto install

:setup_uv
uv venv -q --python ">=3.9" "%VENV%" || goto fail
uv pip install -q --python "%PY%" -r "%REQ%" || goto fail
goto installed

:install
"%PY%" -m pip install -q --disable-pip-version-check -r "%REQ%" || goto fail

:installed
copy /y "%REQ%" "%STAMP%" >nul

:run
cd /d "%HERE%"
"%PY%" -m t4diag %*
exit /b %errorlevel%

:nopython
echo t4rry-diag: Python 3.9 or newer is needed: winget install Python.Python.3.12  (or: winget install astral-sh.uv)
exit /b 1

:fail
echo t4rry-diag: installing the requirements failed (see above)
exit /b 1
