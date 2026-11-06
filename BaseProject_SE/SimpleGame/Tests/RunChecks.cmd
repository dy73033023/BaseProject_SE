@echo off
setlocal
set "GameRoot=%~dp0..\..\.."
set "GameCheckSource=%~dp0.."
set "GameCmake=cmake"
set "GameCtest=ctest"
set "GameConfiguration=Release"
if "%3"=="debug" set "GameConfiguration=Debug"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "GameVS=%%i"
if exist "%GameVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" (
    set "GameCmake=%GameVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    set "GameCtest=%GameVS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe"
)
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $root=$env:GameCheckSource; $baseline=Get-Content (Join-Path $root 'Tests/QualityBaseline.json') -Raw | ConvertFrom-Json; foreach($asset in $baseline.assets) { $hash=(Get-FileHash -LiteralPath (Join-Path $root $asset.path) -Algorithm SHA256).Hash; if($hash -ne $asset.sha256) { throw ('Asset baseline mismatch: '+$asset.path) } }"
if errorlevel 1 exit /b 1
set "GameCheckBuild=%GameRoot%\out\checks"
"%GameCmake%" -S "%GameRoot%" -B "%GameCheckBuild%" -A x64 -DBUILD_TESTING=ON
if errorlevel 1 exit /b 1
"%GameCmake%" --build "%GameCheckBuild%" --config %GameConfiguration%
if errorlevel 1 exit /b 1
if "%1"=="performance" goto performance
"%GameCtest%" --test-dir "%GameCheckBuild%" -C %GameConfiguration% --output-on-failure -E GamePerformanceTests
exit /b %errorlevel%

:performance
set "GameCapturePrefix=%~2"
if not defined GameCapturePrefix set "GameCapturePrefix=%GameCheckBuild%\bin\%GameConfiguration%\performance"
"%GameCheckBuild%\bin\%GameConfiguration%\GamePerformanceTests.exe" "%GameCapturePrefix%"
exit /b %errorlevel%
