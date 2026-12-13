param([string]$ToolchainBin = $env:LLVM_MINGW_BIN, [switch]$Clean)
$ErrorActionPreference = 'Stop'
if (!$ToolchainBin) {
    $localTools = Join-Path (Split-Path $PSScriptRoot) '.analysis-tools/cpp'
    if (Test-Path -LiteralPath $localTools) {
        $candidate = Get-ChildItem -LiteralPath $localTools -Directory -Filter 'llvm-mingw-*' | Sort-Object Name -Descending | Select-Object -First 1
        if ($candidate) { $ToolchainBin = Join-Path $candidate.FullName 'bin' }
    }
}
if (!$ToolchainBin) { throw 'Pass -ToolchainBin C:\path\to\llvm-mingw\bin or set LLVM_MINGW_BIN.' }
$ToolchainBin = (Resolve-Path -LiteralPath $ToolchainBin).Path
$cc = Join-Path $ToolchainBin 'x86_64-w64-mingw32-clang.exe'
$cxx = Join-Path $ToolchainBin 'x86_64-w64-mingw32-clang++.exe'
$windres = Join-Path $ToolchainBin 'llvm-windres.exe'
foreach ($tool in @($cc, $cxx, $windres)) {
    if (!(Test-Path -LiteralPath $tool -PathType Leaf)) { throw "Missing compiler tool: $tool" }
}
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$build = Join-Path $projectRoot '.build/portable'
$out = Join-Path $projectRoot 'dist'
if ($Clean) {
    foreach ($directory in @($build, $out)) {
        $absolute = [IO.Path]::GetFullPath($directory)
        if (!$absolute.StartsWith($projectRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Cleanup path is outside the project.' }
        if (Test-Path -LiteralPath $absolute) {
            if ((Get-Item -LiteralPath $absolute).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Cleanup target must not be a junction or symlink.' }
            Remove-Item -LiteralPath $absolute -Recurse -Force
        }
    }
}
New-Item -ItemType Directory -Path $build, $out -Force | Out-Null
function Invoke-Tool([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Build failed: $Executable (exit $LASTEXITCODE)" }
}
$common = @('-O2', '-fms-extensions', '-DUNICODE', '-D_UNICODE', '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-D_WIN32_WINNT=0x0A00')
$includes = @('.', 'imgui', 'imgui/backends', 'src', 'hooks/minhook/include') | ForEach-Object { '-I' + (Join-Path $PSScriptRoot $_) }
$sources = @(
    'src/DllMain.cpp', 'src/Runtime.cpp', 'src/GameOverlay.cpp', 'src/Resources.cpp', 'src/UiTrace.cpp', 'src/RecoveredBlur.cpp',
    'gui/gui.cpp', 'gui/Overlays.cpp', 'gui/RecoveredWidgets.cpp', 'gui/WindowTransitions.cpp',
    'imgui/imgui.cpp', 'imgui/imgui_draw.cpp', 'imgui/imgui_tables.cpp', 'imgui/imgui_widgets.cpp',
    'imgui/backends/imgui_impl_win32.cpp', 'imgui/backends/imgui_impl_dx11.cpp',
    'hooks/minhook/src/buffer.c', 'hooks/minhook/src/hook.c', 'hooks/minhook/src/trampoline.c', 'hooks/minhook/src/hde/hde64.c'
)
$assets = @('MuseoSansCyrl-500.ttf', 'MuseoSansCyrl-700.ttf', 'MuseoSansCyrl-900.ttf', 'icons.ttf', 'manifest.json', 'translations-en.json', 'MuseoSansCyrl-300.ttf', 'Roboto-Medium.ttf', 'Newest-Pixel.ttf', 'brands.ttf', 'models/RobotExpressive.ihm', 'models/ChaosPreview.ihc')
$rcLines = @('#include <windows.h>')
for ($i = 0; $i -lt $assets.Count; ++$i) {
    $asset = Join-Path (Join-Path $PSScriptRoot 'assets') $assets[$i]
    if (!(Test-Path -LiteralPath $asset -PathType Leaf)) { throw "Missing resource: $asset" }
    $rcLines += ('{0} RCDATA "{1}"' -f (101 + $i), $asset.Replace('\', '/'))
}
Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'assets/item-icons') -Filter 'item_*.png' | Sort-Object Name | ForEach-Object {
    $rcLines += ('{0} RCDATA "{1}"' -f (2000 + [int]($_.BaseName.Substring(5))), $_.FullName.Replace('\', '/'))
}
$rc = Join-Path $build 'Resources.rc'
$rcLines | Set-Content -LiteralPath $rc -Encoding UTF8
$resource = Join-Path $build 'Resources.o'
Invoke-Tool $windres @('-i', $rc, '-o', $resource)
$latestHeader = (Get-ChildItem -LiteralPath $PSScriptRoot -Recurse -File | Where-Object { $_.Extension -in '.h', '.inc' -and $_.FullName -notlike '*\build-*\*' } | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1).LastWriteTimeUtc
$objects = @()
foreach ($source in $sources) {
    $sourcePath = Join-Path $PSScriptRoot $source
    $object = Join-Path $build ($source.Replace('/', '_') + '.o')
    $rebuild = !(Test-Path -LiteralPath $object)
    if (!$rebuild) {
        $objectTime = (Get-Item -LiteralPath $object).LastWriteTimeUtc
        $rebuild = (Get-Item -LiteralPath $sourcePath).LastWriteTimeUtc -gt $objectTime -or $latestHeader -gt $objectTime
    }
    if ($rebuild) {
        Write-Output "Compiling $source"
        $compiler = $cc; $extra = @()
        if ($source.EndsWith('.cpp')) { $compiler = $cxx; $extra = @('-std=c++17', '-DSOUFIW_BUILD_DLL') }
        Invoke-Tool $compiler ($common + $extra + $includes + @('-c', $sourcePath, '-o', $object))
    }
    $objects += $object
}
$libraries = @('-ld3d11', '-ldxgi', '-ld3dcompiler', '-ldwmapi', '-luser32', '-limm32', '-lbcrypt', '-lgdi32', '-lwindowscodecs', '-lole32')
$dll = Join-Path $out 'Inhook-Internal.dll'
Invoke-Tool $cxx (@('-shared', '-static', '-s') + $objects + @($resource) + $libraries + @('-o', $dll))
Write-Output "Built: $dll"
