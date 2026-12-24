# Sets up MinGW-w64 (if missing), SQLite, cpp-httplib, nlohmann/json, and builds both executables.
if ($PSScriptRoot) { Set-Location $PSScriptRoot }

[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$ErrorActionPreference = "Stop"

Write-Host "=== Hospital Patient & Emergency Queue - Windows Setup ===" -ForegroundColor Cyan

# Step 1: Check / install MinGW-w64 toolchain (g++, gcc, ar)
$hasCompiler = (Get-Command g++ -ErrorAction SilentlyContinue) -and
               (Get-Command gcc -ErrorAction SilentlyContinue) -and
               (Get-Command ar  -ErrorAction SilentlyContinue)

if (-not $hasCompiler) {
    Write-Host "MinGW-w64 (g++, gcc, ar) was not found in PATH." -ForegroundColor Yellow
    if (Get-Command winget -ErrorAction SilentlyContinue) {
        $choice = Read-Host "Install MinGW-w64 via winget now? (Y/N)"
        if ($choice -match '^[Yy]') {
            winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
            Write-Host ""
            Write-Host "MinGW-w64 install finished. Close and reopen PowerShell/VS Code so PATH refreshes, then run .\setup.ps1 again." -ForegroundColor Green
            exit 0
        }
    }
    Write-Host "Install MinGW-w64 manually (or run: winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT), reopen PowerShell, and rerun .\setup.ps1." -ForegroundColor Red
    exit 1
}
Write-Host "[OK] Found g++, gcc, and ar." -ForegroundColor Green

# Step 2: Prepare gitignored lib/ folder
New-Item -ItemType Directory -Force -Path "lib" | Out-Null

# Step 3: Build lib/sqlite3.h and lib/libsqlite3.a from the official SQLite amalgamation zip
$sqliteReady = (Test-Path "lib/sqlite3.h")    -and (Get-Item "lib/sqlite3.h").Length    -ge 100000 -and
               (Test-Path "lib/libsqlite3.a") -and (Get-Item "lib/libsqlite3.a").Length -ge 100000

if (-not $sqliteReady) {
    $searchDirs = @($PWD.Path, (Join-Path $env:USERPROFILE "Downloads"))
    $zip = $null
    foreach ($dir in $searchDirs) {
        if (Test-Path $dir) {
            $match = Get-ChildItem -Path $dir -Filter "sqlite-amalgamation-*.zip" -ErrorAction SilentlyContinue |
                     Sort-Object LastWriteTime -Descending | Select-Object -First 1
            if ($match) { $zip = $match; break }
        }
    }

    if (-not $zip) {
        Write-Host ""
        Write-Host "SQLite amalgamation zip not found in this folder or your Downloads folder." -ForegroundColor Yellow
        Write-Host "1. Open https://www.sqlite.org/download.html"
        Write-Host "2. Under 'Source Code', download sqlite-amalgamation-*.zip"
        Write-Host "3. Leave it in Downloads (no need to extract), then run .\setup.ps1 again."
        exit 1
    }

    Write-Host "Building SQLite static library from $($zip.Name)..." -ForegroundColor Cyan
    $tmp = Join-Path $env:TEMP "hospital_sqlite_tmp"
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    Expand-Archive -Path $zip.FullName -DestinationPath $tmp -Force

    $headerFile = Get-ChildItem -Path $tmp -Recurse -Filter "sqlite3.h" | Select-Object -First 1
    $sourceFile = Get-ChildItem -Path $tmp -Recurse -Filter "sqlite3.c" | Select-Object -First 1
    if (-not $headerFile -or -not $sourceFile) {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
        Write-Host "ERROR: sqlite3.h or sqlite3.c not found inside $($zip.Name)." -ForegroundColor Red
        exit 1
    }

    Copy-Item $headerFile.FullName "lib/sqlite3.h" -Force
    $objFile = Join-Path $tmp "sqlite3.o"
    & gcc -c -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 $sourceFile.FullName -o $objFile
    if ($LASTEXITCODE -ne 0) {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
        Write-Host "ERROR: Failed to compile sqlite3.c." -ForegroundColor Red
        exit 1
    }

    if (Test-Path "lib/libsqlite3.a") { Remove-Item -Force "lib/libsqlite3.a" }
    & ar rcs "lib/libsqlite3.a" $objFile
    if ($LASTEXITCODE -ne 0) {
        Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
        Write-Host "ERROR: Failed to archive lib/libsqlite3.a." -ForegroundColor Red
        exit 1
    }

    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
Write-Host "[OK] SQLite ready (lib/sqlite3.h, lib/libsqlite3.a)." -ForegroundColor Green

# Step 4: Download single-header C++ HTTP library (cpp-httplib)
if (-not (Test-Path "lib/httplib.h") -or (Get-Item "lib/httplib.h").Length -lt 50000) {
    Write-Host "Downloading lib/httplib.h (cpp-httplib)..." -ForegroundColor Cyan
    try {
        Invoke-WebRequest -Uri "https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h" `
                          -OutFile "lib/httplib.h" -UseBasicParsing
    } catch {
        Write-Host "ERROR: Could not download httplib.h. Check your internet connection." -ForegroundColor Red
        exit 1
    }
}
Write-Host "[OK] httplib.h ready." -ForegroundColor Green

# Step 5: Download single-header JSON library (nlohmann/json)
if (-not (Test-Path "lib/json.hpp") -or (Get-Item "lib/json.hpp").Length -lt 50000) {
    Write-Host "Downloading lib/json.hpp (nlohmann/json)..." -ForegroundColor Cyan
    try {
        Invoke-WebRequest -Uri "https://github.com/nlohmann/json/releases/latest/download/json.hpp" `
                          -OutFile "lib/json.hpp" -UseBasicParsing
    } catch {
        Write-Host "ERROR: Could not download json.hpp. Check your internet connection." -ForegroundColor Red
        exit 1
    }
}
Write-Host "[OK] json.hpp ready." -ForegroundColor Green

# Step 6: Optional visual SQL app (DB Browser for SQLite)
$dbBrowserFound = (Get-Command "DB Browser for SQLite" -ErrorAction SilentlyContinue) -or
                  ($env:ProgramFiles -and (Test-Path (Join-Path $env:ProgramFiles "DB Browser for SQLite\DB Browser for SQLite.exe"))) -or
                  (${env:ProgramFiles(x86)} -and (Test-Path (Join-Path ${env:ProgramFiles(x86)} "DB Browser for SQLite\DB Browser for SQLite.exe")))

if (-not $dbBrowserFound) {
    if (Get-Command winget -ErrorAction SilentlyContinue) {
        $installDb = Read-Host "Optional: Install DB Browser for SQLite to view/edit hospital.db visually? (Y/N)"
        if ($installDb -match '^[Yy]') {
            winget install -e --id DBBrowserForSQLite.DBBrowserForSQLite
        }
    } else {
        Write-Host "Optional visual SQL viewer: https://sqlitebrowser.org/dl/" -ForegroundColor Gray
    }
} else {
    Write-Host "[OK] DB Browser for SQLite detected." -ForegroundColor Green
}

Write-Host ""
Write-Host "Dependencies ready:" -ForegroundColor Cyan
Get-ChildItem "lib" | Select-Object Name, Length

# Step 7: Build server.exe and hospital.exe
Write-Host ""
if (Test-Path ".\build.ps1") {
    & ".\build.ps1"
}
