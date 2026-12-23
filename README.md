# Hospital Patient & Emergency Queue Management System

A C++17 hospital desk and triage application backed by **custom data structures**, **SQLite persistence**, a **working CLI backup**, and a lightweight **flat clinical web dashboard** served directly from C++ (no Node.js or `npm` required).

## Features

- **Patient CRUD & Lookup:** Register, search by ID, list/filter directory, update, and delete (cascades across visits and waiting queues).
- **Normal & Emergency Queues:** Separate FIFO Normal queue and Priority 1-5 Emergency Min-Heap (`1` = Critical, `5` = Minor) with FIFO tie-breaking for equal priorities.
- **Queue Operations:** Block duplicate active entries per queue, serve next patient (Emergency first) with an optional diagnosis note, escalate Normal -> Emergency or update Emergency priority, and cancel waiting entries without deleting the patient.
- **Visit History & Timestamps:** Chronological visit log with `created_at`, `enqueued_at`, `visited_at`, symptoms, diagnosis notes, and a print-ready view in the web UI.
- **DSA Transparency & DB Sync:** Every API action reports which custom data structure handled it (`Last DSA` badge + session activity feed), and **Reload from DB** rebuilds all four in-memory structures after external SQL edits.
- **Strict Shared Validation:** One `Validation` module enforces identical rules across both the web API and the CLI.

## Custom Data Structures & Time Complexities

| Component | Structure | Key Operations | Time Complexity |
| :--- | :--- | :--- | :--- |
| Patient Lookup | Hash Table (separate chaining, 101 buckets) | `insert`, `search`, `update`, `remove` | Avg `O(1)` / Worst `O(n)` |
| Emergency Triage | Binary Min-Heap (FIFO tie-break) | `push`, `pop`, `peek`, `getSortedSnapshot` | `O(log n)` / `O(1)` / `O(n log n)` |
| Normal Queue | FIFO Queue (linked list) | `enqueue`, `dequeue`, `peek` | `O(1)` |
| Visit History | Singly Linked List (tail pointer) | `append`, `getByPatient` | `O(1)` / `O(n)` |
| Persistence | SQLite (`patients`, `visits`, `active_queue`) | Foreign keys, `CHECK` rules, transactions | ACID on disk |

## Project Structure

```text
hospital_dsa/
|-- include/                # C++ headers (std:: explicit)
|   |-- Models.hpp
|   |-- Validation.hpp
|   |-- Database.hpp
|   |-- HashTable.hpp
|   |-- VisitList.hpp
|   |-- PatientQueue.hpp
|   |-- EmergencyHeap.hpp
|   `-- HospitalSystem.hpp
|-- src/                    # C++ implementations + entry points
|   |-- Validation.cpp
|   |-- Database.cpp
|   |-- HashTable.cpp
|   |-- VisitList.cpp
|   |-- PatientQueue.cpp
|   |-- EmergencyHeap.cpp
|   |-- HospitalSystem.cpp
|   |-- main.cpp            # CLI backup (hospital.exe)
|   `-- server.cpp          # HTTP API + static server (server.exe)
|-- web/                    # Plain HTML/CSS/JS flat dashboard
|   |-- index.html
|   |-- styles.css
|   `-- app.js
|-- db/
|   |-- schema.sql          # Table definitions & constraints
|   `-- seed.sql            # Synthetic demo data (9 patients, 13 visits)
|-- lib/                    # Gitignored external deps (built by setup.ps1)
|-- setup.ps1               # Windows dependency installer & initial build
|-- build.ps1               # Windows rebuild script
`-- .gitignore
```

## Windows Setup From Scratch (Teammates)

### Prerequisites
- Git and PowerShell (Windows 10/11).
- Internet access once to download `httplib.h`, `json.hpp`, and optionally MinGW-w64 / DB Browser for SQLite.

### Steps
1. **Clone the repository and open its folder in PowerShell:**
   ```powershell
   git clone https://github.com/Dattathreya-sannikanti/ADSA_PROJECT_HOSPITAL.git
   cd ADSA_PROJECT_HOSPITAL
   ```

2. **Download the SQLite amalgamation source zip:**
   - Open `https://www.sqlite.org/download.html`.
   - Under **Source Code**, download `sqlite-amalgamation-*.zip`.
   - Leave the `.zip` inside your `Downloads` folder (no need to extract it).

3. **Run the setup script:**
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\setup.ps1
   ```
   What `setup.ps1` does:
   - Checks for `g++`, `gcc`, and `ar`; if missing, offers to install MinGW-w64 via `winget` (reopen PowerShell afterward and rerun `setup.ps1`).
   - Compiles `lib/sqlite3.h` and `lib/libsqlite3.a` in `%TEMP%` (keeping `sqlite3.c` out of the repo).
   - Downloads `lib/httplib.h` (`cpp-httplib`) and `lib/json.hpp` (`nlohmann/json`) into `lib/`.
   - Optionally installs **DB Browser for SQLite** via `winget`.
   - Runs `.\build.ps1` to produce `server.exe` and `hospital.exe`.

4. **Start the Web App:**
   ```powershell
   .\server.exe
   ```
   Leave that PowerShell window open and visit **`http://127.0.0.1:8080`** in your browser. Press `Ctrl + C` in the terminal to stop the server.

5. **Run the CLI Backup (optional):**
   ```powershell
   .\hospital.exe
   ```

### Rebuilding After Code Edits
Stop any running `server.exe` or `hospital.exe` (`Ctrl + C`), then run:
```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

## Loading Demo Data & Using DB Browser for SQLite

`db/hospital.db` is created automatically the first time `server.exe` or `hospital.exe` starts (from `db/schema.sql`).

1. Open **DB Browser for SQLite** -> **Open Database** -> select `db/hospital.db`.
2. Turn on **Foreign Keys** under **Edit Pragmas** before deleting patients in DB Browser so linked `visits` and `active_queue` rows cascade cleanly.
3. Open the **Execute SQL** tab -> open `db/seed.sql` -> click **Execute all** -> click **Write Changes** (`Ctrl + S`).
   *(Note: `db/seed.sql` clears existing rows and inserts 9 synthetic patients, 13 visits, and 13 queue rows—6 emergency across P1-P5, 3 normal, 3 served with diagnoses, and 1 cancelled.)*
4. Browse, add, edit, or delete rows in **Browse Data** (click **Write Changes** when finished).
5. In the web UI at `http://127.0.0.1:8080`, click **Reload from DB** in the sidebar footer so the in-memory C++ data structures sync with your SQL edits.

## Manual Compile Commands

### Windows (MinGW-w64)
```powershell
# Web server + frontend host
g++ -std=c++17 -Wall -Wextra -D_WIN32_WINNT=0x0A00 src/server.cpp src/HospitalSystem.cpp src/Validation.cpp src/Database.cpp src/HashTable.cpp src/VisitList.cpp src/PatientQueue.cpp src/EmergencyHeap.cpp -Iinclude -isystem lib -Llib -lsqlite3 -lws2_32 -pthread -o server.exe

# CLI backup
g++ -std=c++17 -Wall -Wextra src/main.cpp src/HospitalSystem.cpp src/Validation.cpp src/Database.cpp src/HashTable.cpp src/VisitList.cpp src/PatientQueue.cpp src/EmergencyHeap.cpp -Iinclude -isystem lib -Llib -lsqlite3 -o hospital.exe
```

### macOS / Linux (Approximate Equivalent)
Install a C++17 compiler and system SQLite development headers (typically `libsqlite3-dev` on Debian/Ubuntu or via Homebrew on macOS), place `httplib.h` and `json.hpp` inside `lib/`, and compile without `-lws2_32`:
```bash
g++ -std=c++17 -Wall -Wextra src/server.cpp src/HospitalSystem.cpp src/Validation.cpp src/Database.cpp src/HashTable.cpp src/VisitList.cpp src/PatientQueue.cpp src/EmergencyHeap.cpp -Iinclude -isystem lib -lsqlite3 -pthread -o server
g++ -std=c++17 -Wall -Wextra src/main.cpp src/HospitalSystem.cpp src/Validation.cpp src/Database.cpp src/HashTable.cpp src/VisitList.cpp src/PatientQueue.cpp src/EmergencyHeap.cpp -Iinclude -isystem lib -lsqlite3 -o hospital
```

## Input Validation Rules

- **Patient ID:** Trimmed and normalized to uppercase (`p101` -> `P101`), 1-32 chars, letters/digits/`-`/`_` only, no spaces, unique.
- **Name:** Letters only (spaces, `.`, `-`, `'` allowed), at least one letter.
- **Age:** Whole number `0` to `130`.
- **Gender:** Input `M`, `F`, or `O` (case-insensitive); stored strictly as `Male`, `Female`, or `Other` (enforced by SQLite `CHECK`).
- **Phone:** Exactly `10` digits.
- **Emergency Priority:** Whole number `1` (Critical) to `5` (Minor).
- **Symptoms:** Non-empty text after trimming.

## HTTP API Endpoints

| Method | Route | Purpose | Primary DSA |
| :--- | :--- | :--- | :--- |
| `GET` | `/api/patients` | List all patients sorted by ID | Hash Table |
| `POST` | `/api/patients` | Register a new patient | Hash Table |
| `GET` | `/api/patients/:id` | Search one patient by ID | Hash Table |
| `PUT` | `/api/patients/:id` | Update patient details | Hash Table |
| `DELETE` | `/api/patients/:id` | Delete patient + cascade records | All 4 DSAs + SQLite |
| `GET` | `/api/patients/:id/visits` | Fetch chronological visit history | Linked List |
| `GET` | `/api/queues` | Live queue snapshot & counts | Min-Heap + FIFO Queue |
| `POST` | `/api/queue/normal` | Enqueue normal patient + create visit | FIFO Queue |
| `POST` | `/api/queue/emergency` | Enqueue emergency patient + create visit | Min-Heap |
| `POST` | `/api/queue/serve` | Serve next patient (Emergency first) + diagnosis | Min-Heap / FIFO Queue |
| `PATCH` | `/api/queue/:queueId/escalate` | Move Normal -> Emergency or change priority | FIFO Queue / Min-Heap |
| `DELETE` | `/api/queue/:queueId` | Cancel a waiting entry | FIFO Queue / Min-Heap |
| `POST` | `/api/reload` | Rebuild all in-memory DSAs from SQLite | All 4 DSAs + SQLite |

## Troubleshooting

- **Script blocked or opens in editor:** Run `powershell -ExecutionPolicy Bypass -File .\setup.ps1` (or `.\build.ps1`).
- **`g++` not recognized right after install:** Close and reopen VS Code / PowerShell so the updated `PATH` loads.
- **Browser shows Offline / Server unreachable:** Make sure `.\server.exe` is running in a PowerShell window and open `http://127.0.0.1:8080` directly (do not double-click `web/index.html` or use VS Code Live Server).
- **Port `8080` already in use:** Stop the older `server.exe` window (`Ctrl + C`) or check which process holds port 8080 via `netstat -ano | findstr :8080`.
- **`Permission denied` when rebuilding:** Stop running `server.exe` or `hospital.exe` before running `.\build.ps1`.
- **Database locked / edits missing:** Click **Write Changes** (`Ctrl + S`) in DB Browser for SQLite, then click **Reload from DB** in the web UI.
- **`cannot start a transaction within a transaction` in DB Browser:** Use the updated `db/seed.sql` (without `BEGIN TRANSACTION;` / `COMMIT;`) and click **Write Changes** afterward.

## Repository Hygiene

Keep `lib/`, `db/*.db`, `*.exe`, `*.o`, and `*.a` out of Git (already excluded via `.gitignore`). Use only synthetic sample data in `db/seed.sql` and avoid storing secrets or personal folder paths in tracked files.
