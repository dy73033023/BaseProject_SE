@echo off
setlocal
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "TestVisualStudio=%%i"
if not defined TestVisualStudio exit /b 1
call "%TestVisualStudio%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
pushd "%~dp0.."
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $baseline=Get-Content 'Tests/QualityBaseline.json' -Raw | ConvertFrom-Json; foreach($asset in $baseline.assets) { $sha=[System.Security.Cryptography.SHA256]::Create(); try { $hash=[BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes((Join-Path (Get-Location) $asset.path)))).Replace('-','') } finally { $sha.Dispose() }; if($hash -ne $asset.sha256) { throw ('Asset baseline mismatch: '+$asset.path) } }"
if errorlevel 1 exit /b 1
if not exist x64\Debug\Checks mkdir x64\Debug\Checks
if "%1"=="performance" goto performance
cl /nologo /EHsc /std:c++14 /utf-8 /MD /Y- /Fo:x64\Debug\Checks\ Tests\RendererBatchTests.cpp Renderer.cpp ResourceMeshes.cpp /Fe:..\x64\Debug\RendererBatchTests.exe /link /LIBPATH:Dependencies\x64 freeglut.lib glew32.lib shell32.lib
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++14 /utf-8 /MD /Y- /Fo:x64\Debug\Checks\ Tests\SceneGraphTests.cpp Actor.cpp SceneGraph.cpp /Fe:..\x64\Debug\SceneGraphTests.exe
if errorlevel 1 exit /b 1
..\x64\Debug\SceneGraphTests.exe
if errorlevel 1 exit /b 1
..\x64\Debug\RendererBatchTests.exe
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /std:c++14 /utf-8 /MD /Y- /Fo:x64\Debug\Checks\ Tests\ProfilerTests.cpp /Fe:..\x64\Debug\ProfilerTests.exe
if errorlevel 1 exit /b 1
..\x64\Debug\ProfilerTests.exe
exit /b %errorlevel%

:performance
set "TestCompile=/O2 /MD"
if "%3"=="debug" goto debugPerformance
cl /nologo %TestCompile% /EHsc /std:c++14 /utf-8 /Y- /Fo:x64\Debug\Checks\ Tests\GamePerformanceTests.cpp Renderer.cpp ResourceMeshes.cpp Actor.cpp SceneGraph.cpp LevelOneGame.cpp LevelOneNpcs.cpp LevelOneActivities.cpp VillageEnvironment.cpp WorldTravel.cpp RegionPopulation.cpp LevelMap.cpp NavigationGrid.cpp /Fe:..\x64\Debug\GamePerformanceTests.exe /link /LIBPATH:Dependencies\x64 freeglut.lib glew32.lib shell32.lib
if errorlevel 1 exit /b 1
..\x64\Debug\GamePerformanceTests.exe %2
exit /b %errorlevel%


:debugPerformance
cl /nologo /c /O2 /Ob2 /EHsc /std:c++14 /utf-8 /MDd /Zi /Y- /Fo:x64\Debug\Checks\ Renderer.cpp ResourceMeshes.cpp Actor.cpp SceneGraph.cpp LevelMap.cpp NavigationGrid.cpp
if errorlevel 1 exit /b 1
cl /nologo /Od /EHsc /std:c++14 /utf-8 /MDd /Zi /Y- /Fo:x64\Debug\Checks\ Tests\GamePerformanceTests.cpp LevelOneGame.cpp LevelOneNpcs.cpp LevelOneActivities.cpp VillageEnvironment.cpp WorldTravel.cpp RegionPopulation.cpp /Fe:..\x64\Debug\GamePerformanceTests.exe /link x64\Debug\Checks\Renderer.obj x64\Debug\Checks\ResourceMeshes.obj x64\Debug\Checks\Actor.obj x64\Debug\Checks\SceneGraph.obj x64\Debug\Checks\LevelMap.obj x64\Debug\Checks\NavigationGrid.obj /LIBPATH:Dependencies\x64 freeglut.lib glew32.lib shell32.lib
if errorlevel 1 exit /b 1
..\x64\Debug\GamePerformanceTests.exe %2
exit /b %errorlevel%
