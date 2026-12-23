PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS patients (
    patient_id   TEXT PRIMARY KEY,
    name         TEXT NOT NULL,
    age          INTEGER NOT NULL CHECK (age >= 0 AND age <= 130),
    gender       TEXT NOT NULL CHECK (gender IN ('Male', 'Female', 'Other')),
    phone        TEXT NOT NULL,
    address      TEXT DEFAULT '',
    created_at   TEXT DEFAULT (datetime('now', 'localtime'))
);

CREATE TABLE IF NOT EXISTS visits (
    visit_id       INTEGER PRIMARY KEY AUTOINCREMENT,
    patient_id     TEXT NOT NULL,
    visit_type     TEXT NOT NULL CHECK (visit_type IN ('NORMAL', 'EMERGENCY')),
    priority_level INTEGER NOT NULL DEFAULT 0 CHECK (priority_level >= 0 AND priority_level <= 5),
    symptoms       TEXT NOT NULL,
    diagnosis      TEXT DEFAULT '',
    visited_at     TEXT DEFAULT (datetime('now', 'localtime')),
    FOREIGN KEY (patient_id) REFERENCES patients(patient_id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS active_queue (
    queue_id     INTEGER PRIMARY KEY AUTOINCREMENT,
    patient_id   TEXT NOT NULL,
    visit_id     INTEGER,
    queue_type   TEXT NOT NULL CHECK (queue_type IN ('NORMAL', 'EMERGENCY')),
    priority     INTEGER NOT NULL DEFAULT 0 CHECK (priority >= 0 AND priority <= 5),
    status       TEXT NOT NULL DEFAULT 'WAITING' CHECK (status IN ('WAITING', 'SERVED', 'CANCELLED')),
    enqueued_at  TEXT DEFAULT (datetime('now', 'localtime')),
    FOREIGN KEY (patient_id) REFERENCES patients(patient_id) ON DELETE CASCADE,
    FOREIGN KEY (visit_id) REFERENCES visits(visit_id) ON DELETE SET NULL
);
