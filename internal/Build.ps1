param([ValidateSet('x64')][string]$Architecture='x64')
$ErrorActionPreference='Stop'
$cmakeCommand=Get-Command cmake.exe -ErrorAction SilentlyContinue
if($cmakeCommand){$cmakePath=$cmakeCommand.Source}else{
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if(!(Test-Path -LiteralPath $vswhere)){throw 'Install Visual Studio 2022 C++ Build Tools, CMake and Windows SDK.'}
    $cmakePath=@(& $vswhere -latest -products '*' -find 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')[0]
    if(!$cmakePath){throw 'CMake was not found in Visual Studio.'}
}
$buildPath=Join-Path (Split-Path $PSScriptRoot) '.build/msvc'
& $cmakePath -S $PSScriptRoot -B $buildPath -G 'Visual Studio 17 2022' -A x64
if($LASTEXITCODE){throw 'CMake configuration failed.'}
& $cmakePath --build $buildPath --config Release --parallel 4
if($LASTEXITCODE){throw 'CMake build failed.'}
$dll = Join-Path (Split-Path $PSScriptRoot) 'dist/Inhook-Internal.dll'
Write-Output "Built: $dll"
