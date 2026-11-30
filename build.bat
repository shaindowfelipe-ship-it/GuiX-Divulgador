@echo off
setlocal
cd /d "%~dp0"
set "VCVARS="
for %%E in (Community Professional Enterprise Insiders BuildTools) do (
  if exist "C:\Program Files\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat"
  if exist "C:\Program Files\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\%%E\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VCVARS ( echo [ERRO] vcvars64.bat nao encontrado. & exit /b 1 )
if not exist main.cpp ( echo [ERRO] main.cpp nao esta nesta pasta & exit /b 1 )
if not exist resources.rc ( echo [ERRO] resources.rc nao encontrado & exit /b 1 )
call "%VCVARS%" >nul 2>&1
if errorlevel 1 ( echo [ERRO] falha ao preparar o ambiente & exit /b 1 )
rc /nologo /fo resources.res resources.rc
if errorlevel 1 ( echo [ERRO] falha ao incorporar logos e icone & exit /b 1 )
cl /O2 /EHsc /std:c++17 /nologo /utf-8 main.cpp resources.res /link /SUBSYSTEM:WINDOWS /OUT:gtaspam.exe user32.lib comctl32.lib gdi32.lib gdiplus.lib wininet.lib shell32.lib ole32.lib
if errorlevel 1 ( echo [ERRO] compilacao falhou & exit /b 1 )
echo [OK] gtaspam.exe gerado com logos e icone incorporados.
exit /b 0