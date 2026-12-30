@echo off
rem Compila el plugin, corre las pruebas y deja "Trafo JA.vst3" en esta carpeta.
rem
rem   compilar.bat                      usa la carpeta JUCE que este al lado, o la ruta escrita en ruta_juce.txt
rem   compilar.bat "C:\ruta\a\JUCE"     usa esa copia de JUCE 8
rem
rem Compila en la carpeta temporal: una herramienta de JUCE falla si la ruta tiene enies o tildes.
setlocal
set "AQUI=%~dp0"
set "SAL=%TEMP%\trafo-ja"
set "JUCE=%~1"
if not defined JUCE if exist "%AQUI%ruta_juce.txt" set /p JUCE=<"%AQUI%ruta_juce.txt"
if not defined JUCE set "JUCE=%AQUI%JUCE"
if not defined CMAKE_BUILD_PARALLEL_LEVEL set "CMAKE_BUILD_PARALLEL_LEVEL=%NUMBER_OF_PROCESSORS%"

set "CM=cmake"
where cmake >nul 2>nul
if not errorlevel 1 goto configura
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSW%" goto falta
set "VS="
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -property installationPath`) do set "VS=%%i"
set "CM=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CM%" goto falta

:configura
rem sin esto falla al compilar desde otra copia del proyecto
if exist "%SAL%\CMakeCache.txt" del /q "%SAL%\CMakeCache.txt"
"%CM%" -S "%AQUI%cpp" -B "%SAL%" "-DJUCE_RUTA=%JUCE%"
if errorlevel 1 goto mal
"%CM%" --build "%SAL%" --config Release
if errorlevel 1 goto mal

set "PLUG=%SAL%\TrafoJA_artefacts\Release\VST3\Trafo JA.vst3"
"%SAL%\Release\prueba_nucleo.exe"
if errorlevel 1 goto mal
"%SAL%\prueba_vst3_artefacts\Release\prueba_vst3.exe" "%PLUG%"
if errorlevel 1 goto mal

xcopy /e /i /y /q "%PLUG%" "%AQUI%Trafo JA.vst3" >nul
if errorlevel 1 goto mal
echo.
echo LISTO: el plugin quedo en la carpeta del proyecto (Trafo JA.vst3).
exit /b 0

:falta
echo No encuentro CMake. Instala Visual Studio con "Desarrollo para el escritorio con C++".
exit /b 1

:mal
echo.
echo ALGO FALLO: revisa el primer error de arriba.
exit /b 1
