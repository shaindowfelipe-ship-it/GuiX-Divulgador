@echo off
setlocal
cd /d "%~dp0"

set "VCVARS="
for %%E in (Community Professional Enterprise Insiders BuildTools) do (
  if exist "C:\Program Files\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat"
  if exist "C:\Program Files\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCVARS (
  echo [ERRO] vcvars64.bat nao encontrado. Instale o workload C++ no Visual Studio.
  pause & exit /b 1
)

if not exist main.cpp (
  echo [ERRO] main.cpp nao esta nesta pasta
  pause & exit /b 1
)

call "%VCVARS%" >nul 2>&1
if errorlevel 1 ( echo [ERRO] falha ao preparar o ambiente & pause & exit /b 1 )

cl /O2 /EHsc /std:c++17 /nologo /utf-8 main.cpp ^
  /link /SUBSYSTEM:WINDOWS /OUT:gtaspam.exe user32.lib comctl32.lib gdi32.lib

if errorlevel 1 ( echo [ERRO] compilacao falhou & pause & exit /b 1 )
echo.
echo [OK] gtaspam.exe gerado
pause