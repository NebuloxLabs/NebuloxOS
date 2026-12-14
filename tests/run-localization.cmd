@echo off
setlocal
python "%~dp0..\scripts\Check-Hotfix02UiPaths.py"
if errorlevel 1 exit /b 1
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
set "localization_dir=%~dp0..\src\h\RC4\Build-Eingaben\NEBULOX\localization"
if not "%~1"=="" set "localization_dir=%~f1"
pushd "%~dp0"
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /WX /I"%localization_dir%" LocalizationHost.cpp "%localization_dir%\localization.cpp" /Fe:LocalizationHost.exe
if errorlevel 1 exit /b 1
LocalizationHost.exe

