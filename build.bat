@echo off
setlocal
cd /d "%~dp0"

rem Aberto com dois cliques a janela some ao terminar: so' nesse caso espera uma tecla.
set "LINHA=%cmdcmdline:"=%"
call :principal
set "RESULTADO=%errorlevel%"
if /i "%LINHA%"=="%ComSpec% /c %~f0 " pause
exit /b %RESULTADO%

:principal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto sem_vs
set "VS="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS goto sem_vs

set "CMAKE="
set "NINJA="
for %%i in (cmake.exe) do set "CMAKE=%%~$PATH:i"
for %%i in (ninja.exe) do set "NINJA=%%~$PATH:i"
set "VSCMAKE=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake"
if not defined CMAKE set "CMAKE=%VSCMAKE%\CMake\bin\cmake.exe"
if not defined NINJA set "NINJA=%VSCMAKE%\Ninja\ninja.exe"
if not exist "%CMAKE%" goto sem_cmake
if not exist "%NINJA%" goto sem_ninja

rem O vcvars64 chama o vswhere pelo PATH e reclama quando nao o acha.
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto erro_vcvars

if exist "Build\build.ninja" goto compilar
echo Configurando o projeto. A primeira vez baixa as bibliotecas e precisa de internet.
"%CMAKE%" -S . -B Build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_MAKE_PROGRAM=%NINJA%"
if errorlevel 1 goto erro_configurar

:compilar
echo Compilando o jogo...
"%CMAKE%" --build Build --target TerraForma
if errorlevel 1 goto erro_compilar

echo Copiando o jogo para a pasta Jogo...
if not exist "Jogo" mkdir "Jogo"
copy /y "Build\TerraForma.exe" "Jogo\" >nul
if errorlevel 1 goto erro_copiar
robocopy "assets" "Jogo\assets" /MIR /NJH /NJS /NDL /NFL /NP >nul
if errorlevel 8 goto erro_copiar
for %%i in (camera_config mining_config physics_config player_visual sky_config terrain_config) do (
  copy /y "%%i.json" "Jogo\" >nul || goto erro_copiar
)

echo.
echo Pronto. O jogo esta em: %CD%\Jogo\TerraForma.exe
exit /b 0

:sem_vs
echo ERRO: Visual Studio com C++ nao encontrado.
echo Instale o Visual Studio com a carga "Desenvolvimento para desktop com C++".
exit /b 1

:sem_cmake
echo ERRO: CMake nao encontrado no PATH nem no Visual Studio.
exit /b 1

:sem_ninja
echo ERRO: Ninja nao encontrado no PATH nem no Visual Studio.
exit /b 1

:erro_vcvars
echo ERRO: nao foi possivel preparar o ambiente do compilador.
exit /b 1

:erro_configurar
echo ERRO: o CMake nao conseguiu configurar o projeto.
echo Se a pasta Build veio de outra configuracao, apague-a e rode de novo.
exit /b 1

:erro_compilar
echo ERRO: a compilacao falhou. Veja as mensagens acima.
exit /b 1

:erro_copiar
echo ERRO: nao foi possivel copiar para a pasta Jogo. Feche o jogo e rode de novo.
exit /b 1
