@echo off
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERRO] Visual Studio 2022 / Build Tools nao encontrado.
    echo Instale o "Desktop development with C++" no Visual Studio Build Tools.
    exit /b 1
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VSINSTALL=%%i"
)

if not defined VSINSTALL (
    echo [ERRO] Ferramentas MSVC x64 nao encontradas.
    exit /b 1
)

call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
cl.exe /nologo /O2 /MT /EHsc /std:c++20 /LD "src\pns_unlocker.cpp" /Fe:"pns_unlocker.dll" /Fo:"pns_unlocker.obj" /link /OPT:REF /OPT:ICF
if errorlevel 1 exit /b %errorlevel%

del /q "pns_unlocker.obj" "pns_unlocker.exp" "pns_unlocker.lib" 2>nul
echo [OK] Compilado com sucesso: %~dp0pns_unlocker.dll
