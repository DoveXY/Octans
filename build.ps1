param(
    [switch]$DebugBuild,
    [switch]$StageOnly
)

$ErrorActionPreference = "Stop"

function Find-ToolchainBin {
    $cmd = Get-Command clang.exe -ErrorAction SilentlyContinue
    if ($cmd) {
        return Split-Path $cmd.Source -Parent
    }
    $pkgRoot = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\MartinStorsjo.LLVM-MinGW.UCRT*" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($pkgRoot) {
        $clangExe = Get-ChildItem $pkgRoot.FullName -Filter "clang.exe" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($clangExe) {
            return $clangExe.DirectoryName
        }
    }
    return Split-Path (Get-Command gcc.exe -ErrorAction Stop).Source -Parent
}

$binDir = Find-ToolchainBin
if (-not ($env:PATH -split ";" | Where-Object { $_ -eq $binDir })) {
    $env:PATH = "$binDir;$env:PATH"
}
Write-Host "Using toolchain: $binDir"

New-Item -ItemType Directory -Force -Path "build" | Out-Null
New-Item -ItemType Directory -Force -Path "build\obj_ui" | Out-Null
New-Item -ItemType Directory -Force -Path "build\obj_app" | Out-Null

$gcc = !(Test-Path (Join-Path $binDir 'clang.exe'))
$cc = 'clang'; $cxx = 'clang++'; $dump = 'llvm-objdump'
$strict = @('-Werror')
if ($gcc) {
    $cc = 'gcc'; $cxx = 'g++'; $dump = 'objdump'
    $strict += "-Wno-error=cast-function-type"  # Win32 GetProcAddress casts
}
$coreSources = @(
    "core\hid_enum.c",
    "core\hid_dev.c",
    "core\hid_parse.c",
    "core\hotplug.c",
    "core\bluetooth.c",
    "core\xinput.c"
)
$engineSources = @(
    "engine\frame.c",
    "engine\sony_h9.c",
    "engine\hidpp.c",
    "engine\family_request.c",
    "engine\user_rules.c",
    "engine\broad_scan.c",
    "engine\merge.c",
    "engine\engine.c"
)
$selectedSources = @($engineSources | Where-Object { $_ -ne 'engine\hidpp.c' })
$uiSources = @(
    "ui\ui_theme.cpp",
    "ui\ui_fonts.cpp",
    "ui\ui_brand.cpp",
    "ui\ui_glyphs.cpp",
    "ui\ui_tray.cpp",
    "ui\ui_rename_dlg.cpp",
    "ui\ui_menu.cpp",
    "ui\ui_panel.cpp",
    "ui\ui_api.cpp"
)

$backendLibs = @("-lhid", "-lsetupapi", "-lcfgmgr32", "-ladvapi32", "-lole32", "-luuid")
$uiLibs      = @("-ld2d1", "-ldwrite", "-ldwmapi", "-lshell32", "-luser32", "-lgdi32", "-lole32", "-ladvapi32", "-lwinmm", "-luuid")

Write-Host "`n[1/7] Checking include/octans_ui_api.h C++ compatibility..."
& $cxx -std=c++17 -fsyntax-only -Wall -Wextra -Werror -x c++ -Iinclude include\octans_ui_api.h
if ($LASTEXITCODE -ne 0) { throw "octans_ui_api.h C++ syntax check failed." }

Write-Host "[2/7] Building build\octans-cli.exe (Headless Release -Os)..."
$cliArgs = @("-std=c11", "-Os", "-Wall", "-Wextra", "-ffunction-sections", "-fdata-sections", "-Iinclude") +
           $strict + $coreSources + $selectedSources + @("cli\main.c", "-o", "build\octans-cli.exe", "-Wl,--gc-sections", "-s") + $backendLibs
& $cc @cliArgs
if ($LASTEXITCODE -ne 0) { throw "Failed to build build\octans-cli.exe." }

Write-Host "[3/7] Building & running build\test_engine.exe..."
$testArgs = @("-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Iinclude") +
            $strict + @("-DOCTANS_FULL_TEST") + $coreSources + $engineSources + @("tests\test_engine.c", "-o", "build\test_engine.exe") + $backendLibs
& $cc @testArgs
if ($LASTEXITCODE -ne 0) { throw "Failed to build build\test_engine.exe." }

& .\build\test_engine.exe
if ($LASTEXITCODE -ne 0) { throw "Unit tests failed." }

Write-Host "`n[4/7] Compiling native UI..."
$uiFlags = @(
    "-std=c++17", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
    "-Wall", "-Wextra", "-Wshadow",
    "-DUNICODE", "-D_UNICODE", "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX",
    "-Iinclude", "-Iui"
)
if ($DebugBuild) {
    $uiFlags += @("-O0", "-g")
} else {
    if ($gcc) { $uiFlags += "-flto" }
    $uiFlags += @("-Oz", "-ffunction-sections", "-fdata-sections")
}

$uiObjs = @()
foreach ($src in $uiSources) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($src)
    $objPath = "build\obj_ui\$name.o"
    & $cxx @uiFlags -c $src -o $objPath
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed for $src" }
    $uiObjs += $objPath
}

Write-Host "[5/7] Building build\Octans.exe (Combined Tray App)..."
$resObj = "build\obj_app\octans_res.o"
& windres -I app -I assets app\octans.rc -O coff -o $resObj
if ($LASTEXITCODE -ne 0) { throw "Resource compilation failed for app\octans.rc" }

$cFlags = @("-std=c11", "-Wall", "-Wextra", "-Iinclude")
if ($DebugBuild) {
    $cFlags += @("-O0", "-g")
} else {
    if ($gcc) { $cFlags += "-flto" }
    $cFlags += @("-Oz", "-ffunction-sections", "-fdata-sections")
}

$appObjs = @($resObj)
foreach ($src in ($coreSources + $selectedSources + @("app\app_main.c"))) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($src)
    $objPath = "build\obj_app\$name.o"
    & $cc @strict @cFlags -c $src -o $objPath
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed for $src" }
    $appObjs += $objPath
}

$deviceObjs = @($appObjs | Where-Object { $_ -notmatch '(octans_res|app_main)\.o$' })
& $cc -std=c11 -Iinclude -Iengine tests/test_profile.c @deviceObjs @backendLibs -o build/obj_app/test_profile.exe
if ($LASTEXITCODE) { throw "Profile test build failed" }
& .\build\obj_app\test_profile.exe
if ($LASTEXITCODE) { throw "Profile tests failed" }

$linkFlags = @("-mwindows", "-municode", "-Wl,--gc-sections")
if ($gcc) {
    $linkFlags += "-static"
    # GCC 15 can crash when splitting the Direct2D code across LTO partitions.
    if (!$DebugBuild) { $linkFlags += @("-Oz", "-flto-partition=one") }
} else { $linkFlags += "-nostdlib++" }
if (-not $DebugBuild) {
    if (!$gcc) { $linkFlags += "-Wl,--icf=safe" }
    $linkFlags += "-Wl,-s"
}
$allLibs = ($backendLibs + $uiLibs) | Select-Object -Unique
& $cxx @linkFlags @appObjs @uiObjs @allLibs -o "build\obj_app\Octans.exe"
if ($LASTEXITCODE -ne 0) { throw "Link failed for build\Octans.exe" }

Write-Host "`n[6/7] Checking binary footprints..."
$cliItem = Get-Item "build\octans-cli.exe"
$appItem = Get-Item "build\obj_app\Octans.exe"
Write-Host ("  build\octans-cli.exe : {0} bytes ({1} KB)" -f $cliItem.Length, [math]::Round($cliItem.Length / 1024.0, 1))
Write-Host ("  build\obj_app\Octans.exe : {0} bytes ({1} KB)" -f $appItem.Length, [math]::Round($appItem.Length / 1024.0, 1))

Write-Host "[7/7] Checking DLL imports (offline & zero non-system dependencies)..."
foreach ($bin in @("build\octans-cli.exe", "build\obj_app\Octans.exe")) {
    Write-Host "  $bin imports:"
    $imports = & $dump -p $bin | Select-String "DLL Name:"
    if ($LASTEXITCODE -or !$imports) { throw "Could not inspect DLL imports" }
    $imports | ForEach-Object { Write-Host ("    " + $_.Line.Trim()) }
    if ($imports -match "ws2_32|winhttp|wininet|libstdc\+\+|libgcc_s|tdh\.dll") {
        throw "Forbidden network, ETW, or C++ runtime DLL imported by $bin!"
    }
}

if (!$StageOnly) { Copy-Item build/obj_app/Octans.exe build/Octans.exe -Force }
Write-Host "`nALL BUILD & VERIFICATION CHECKS PASSED." -ForegroundColor Green
