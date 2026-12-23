# Builds both the web server (server.exe) and CLI backup (hospital.exe).
if ($PSScriptRoot) { Set-Location $PSScriptRoot }

$ErrorActionPreference = "Stop"

# Warn early if a running executable would block the linker on Windows
$running = Get-Process -Name "server", "hospital" -ErrorAction SilentlyContinue
if ($running) {
    Write-Host "ERROR: Close running server.exe / hospital.exe first (press Ctrl + C in its terminal)." -ForegroundColor Red
    exit 1
}

if (-not (Get-Command g++ -ErrorAction SilentlyContinue)) {
    Write-Host "ERROR: g++ not found in PATH. Run .\setup.ps1 first (and reopen PowerShell after installing MinGW)." -ForegroundColor Red
    exit 1
}

# Verify gitignored dependencies in lib/
$requiredLibs = @(
    @{ Path = "lib/sqlite3.h";    MinBytes = 100000 },
    @{ Path = "lib/libsqlite3.a"; MinBytes = 100000 },
    @{ Path = "lib/httplib.h";    MinBytes = 50000  },
    @{ Path = "lib/json.hpp";     MinBytes = 50000  }
)
foreach ($item in $requiredLibs) {
    if (-not (Test-Path $item.Path) -or (Get-Item $item.Path).Length -lt $item.MinBytes) {
        Write-Host "ERROR: Missing or incomplete dependency: $($item.Path). Run .\setup.ps1 first." -ForegroundColor Red
        exit 1
    }
}

Write-Host "Compiling server.exe (Web UI + C++ REST API)..." -ForegroundColor Cyan
& g++ -std=c++17 -Wall -Wextra -D_WIN32_WINNT=0x0A00 `
    src/server.cpp src/HospitalSystem.cpp src/Validation.cpp src/Database.cpp `
    src/HashTable.cpp src/VisitList.cpp src/PatientQueue.cpp src/EmergencyHeap.cpp `
    -Iinclude -isystem lib -Llib -lsqlite3 -lws2_32 -pthread -o server.exe
if ($LASTEXITCODE -ne 0) {
    Write-Host "FAILED to build server.exe." -ForegroundColor Red
    exit 1
}

Write-Host "Compiling hospital.exe (CLI backup)..." -ForegroundColor Cyan
& g++ -std=c++17 -Wall -Wextra `
    src/main.cpp src/HospitalSystem.cpp src/Validation.cpp src/Database.cpp `
    src/HashTable.cpp src/VisitList.cpp src/PatientQueue.cpp src/EmergencyHeap.cpp `
    -Iinclude -isystem lib -Llib -lsqlite3 -o hospital.exe
if ($LASTEXITCODE -ne 0) {
    Write-Host "FAILED to build hospital.exe." -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "BUILD SUCCEEDED!" -ForegroundColor Green
Write-Host "  Web App : .\server.exe   -> http://127.0.0.1:8080"
Write-Host "  CLI App : .\hospital.exe"
