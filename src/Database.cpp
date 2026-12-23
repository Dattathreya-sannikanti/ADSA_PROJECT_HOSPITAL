// SQLite persistence layer with busy timeout, parameterized queries, and transactions.
#include "Database.hpp"
#include <fstream>
#include <sstream>

using namespace std;

// Helper to safely read a nullable SQLite text column as std::string.
static string getColumnText(sqlite3_stmt* stmt, int columnIndex) {
    const unsigned char* text = sqlite3_column_text(stmt, columnIndex);
    return text ? reinterpret_cast<const char*>(text) : "";
}

// Helper to bind a std::string cleanly with SQLITE_TRANSIENT so SQLite copies it.
static void bindText(sqlite3_stmt* stmt, int paramIndex, const string& value) {
    sqlite3_bind_text(stmt, paramIndex, value.c_str(), -1, SQLITE_TRANSIENT);
}

Database::Database(const string& path) : dbPath(path) {}

Database::~Database() {
    if (db) sqlite3_close(db);
}

bool Database::executeSimple(const string& sql) {
    char* errorMsg = nullptr;
    int result = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errorMsg);
    if (result != SQLITE_OK) {
        lastError = errorMsg ? errorMsg : sqlite3_errmsg(db);
        sqlite3_free(errorMsg);
        return false;
    }
    return true;
}

string Database::fetchTimestampByText(const char* sql, const string& key) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return "";
    bindText(stmt, 1, key);
    string value;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        value = getColumnText(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return value;
}

string Database::fetchTimestampByInt(const char* sql, int key) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return "";
    sqlite3_bind_int(stmt, 1, key);
    string value;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        value = getColumnText(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return value;
}

bool Database::open() {
    if (sqlite3_open(dbPath.c_str(), &db) != SQLITE_OK) {
        lastError = db ? sqlite3_errmsg(db) : "Could not allocate SQLite handle.";
        if (db) {
            sqlite3_close(db);
            db = nullptr;
        }
        return false;
    }
    // Wait up to 3 seconds when DB Browser briefly locks the database file.
    sqlite3_busy_timeout(db, 3000);
    return executeSimple("PRAGMA foreign_keys = ON;");
}

bool Database::initSchema(const string& schemaPath) {
    ifstream file(schemaPath);
    if (!file.is_open()) {
        lastError = "Could not open schema file: " + schemaPath;
        return false;
    }
    stringstream buffer;
    buffer << file.rdbuf();
    return executeSimple(buffer.str());
}

bool Database::beginTransaction() {
    return executeSimple("BEGIN IMMEDIATE TRANSACTION;");
}

bool Database::commitTransaction() {
    return executeSimple("COMMIT;");
}

void Database::rollbackTransaction() {
    sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
}

bool Database::insertPatient(Patient& patient) {
    const char* sql =
        "INSERT INTO patients (patient_id, name, age, gender, phone, address) "
        "VALUES (?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return false;
    }

    bindText(stmt, 1, patient.patientId);
    bindText(stmt, 2, patient.name);
    sqlite3_bind_int(stmt, 3, patient.age);
    bindText(stmt, 4, patient.gender);
    bindText(stmt, 5, patient.phone);
    bindText(stmt, 6, patient.address);

    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    if (!ok) lastError = sqlite3_errmsg(db);
    sqlite3_finalize(stmt);

    if (ok) {
        patient.createdAt = fetchTimestampByText(
            "SELECT created_at FROM patients WHERE patient_id = ?;", patient.patientId);
    }
    return ok;
}

bool Database::updatePatient(const Patient& patient) {
    const char* sql =
        "UPDATE patients SET name = ?, age = ?, gender = ?, phone = ?, address = ? "
        "WHERE patient_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return false;
    }

    bindText(stmt, 1, patient.name);
    sqlite3_bind_int(stmt, 2, patient.age);
    bindText(stmt, 3, patient.gender);
    bindText(stmt, 4, patient.phone);
    bindText(stmt, 5, patient.address);
    bindText(stmt, 6, patient.patientId);

    int stepResult = sqlite3_step(stmt);
    int changed = sqlite3_changes(db);
    if (stepResult != SQLITE_DONE) lastError = sqlite3_errmsg(db);
    sqlite3_finalize(stmt);
    return stepResult == SQLITE_DONE && changed > 0;
}

bool Database::deletePatient(const string& patientId) {
    const char* sql = "DELETE FROM patients WHERE patient_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return false;
    }

    bindText(stmt, 1, patientId);
    int stepResult = sqlite3_step(stmt);
    int changed = sqlite3_changes(db);
    if (stepResult != SQLITE_DONE) lastError = sqlite3_errmsg(db);
    sqlite3_finalize(stmt);
    return stepResult == SQLITE_DONE && changed > 0;
}

vector<Patient> Database::loadAllPatients() {
    vector<Patient> patients;
    const char* sql =
        "SELECT patient_id, name, age, gender, phone, COALESCE(address,''), created_at "
        "FROM patients ORDER BY patient_id ASC;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return patients;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Patient patient;
        patient.patientId = getColumnText(stmt, 0);
        patient.name      = getColumnText(stmt, 1);
        patient.age       = sqlite3_column_int(stmt, 2);
        patient.gender    = getColumnText(stmt, 3);
        patient.phone     = getColumnText(stmt, 4);
        patient.address   = getColumnText(stmt, 5);
        patient.createdAt = getColumnText(stmt, 6);
        patients.push_back(patient);
    }
    sqlite3_finalize(stmt);
    return patients;
}

int Database::insertVisitRow(Visit& visit) {
    const char* sql =
        "INSERT INTO visits (patient_id, visit_type, priority_level, symptoms, diagnosis) "
        "VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return -1;
    }

    bindText(stmt, 1, visit.patientId);
    bindText(stmt, 2, visit.visitType);
    sqlite3_bind_int(stmt, 3, visit.priorityLevel);
    bindText(stmt, 4, visit.symptoms);
    bindText(stmt, 5, visit.diagnosis);

    int visitId = -1;
    if (sqlite3_step(stmt) == SQLITE_DONE) {
        visitId = static_cast<int>(sqlite3_last_insert_rowid(db));
    } else {
        lastError = sqlite3_errmsg(db);
    }
    sqlite3_finalize(stmt);

    if (visitId != -1) {
        visit.visitId = visitId;
        visit.visitedAt = fetchTimestampByInt(
            "SELECT visited_at FROM visits WHERE visit_id = ?;", visitId);
    }
    return visitId;
}

int Database::insertQueueRow(QueueEntry& entry) {
    const char* sql =
        "INSERT INTO active_queue (patient_id, visit_id, queue_type, priority, status) "
        "VALUES (?, ?, ?, ?, 'WAITING');";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return -1;
    }

    bindText(stmt, 1, entry.patientId);
    if (entry.visitId > 0) sqlite3_bind_int(stmt, 2, entry.visitId);
    else sqlite3_bind_null(stmt, 2);
    bindText(stmt, 3, entry.queueType);
    sqlite3_bind_int(stmt, 4, entry.priority);

    int queueId = -1;
    if (sqlite3_step(stmt) == SQLITE_DONE) {
        queueId = static_cast<int>(sqlite3_last_insert_rowid(db));
    } else {
        lastError = sqlite3_errmsg(db);
    }
    sqlite3_finalize(stmt);

    if (queueId != -1) {
        entry.queueId = queueId;
        entry.enqueuedAt = fetchTimestampByInt(
            "SELECT enqueued_at FROM active_queue WHERE queue_id = ?;", queueId);
    }
    return queueId;
}

vector<Visit> Database::loadAllVisits() {
    vector<Visit> visits;
    const char* sql =
        "SELECT visit_id, patient_id, visit_type, priority_level, symptoms, "
        "COALESCE(diagnosis,''), visited_at FROM visits ORDER BY visit_id ASC;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return visits;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        Visit visit;
        visit.visitId       = sqlite3_column_int(stmt, 0);
        visit.patientId     = getColumnText(stmt, 1);
        visit.visitType     = getColumnText(stmt, 2);
        visit.priorityLevel = sqlite3_column_int(stmt, 3);
        visit.symptoms      = getColumnText(stmt, 4);
        visit.diagnosis     = getColumnText(stmt, 5);
        visit.visitedAt     = getColumnText(stmt, 6);
        visits.push_back(visit);
    }
    sqlite3_finalize(stmt);
    return visits;
}

// Wrap visit creation and queue insert in one transaction so both succeed or roll back together.
bool Database::enqueueWithVisit(QueueEntry& entry, Visit& visit) {
    if (!beginTransaction()) return false;

    int visitId = insertVisitRow(visit);
    if (visitId == -1) {
        rollbackTransaction();
        return false;
    }

    entry.visitId = visitId;
    int queueId = insertQueueRow(entry);
    if (queueId == -1 || !commitTransaction()) {
        rollbackTransaction();
        visit.visitId = 0;
        entry.visitId = 0;
        entry.queueId = 0;
        return false;
    }
    return true;
}

bool Database::markServed(int queueId, int visitId, const string& diagnosis) {
    if (!beginTransaction()) return false;

    const char* queueSql =
        "UPDATE active_queue SET status = 'SERVED' WHERE queue_id = ? AND status = 'WAITING';";
    sqlite3_stmt* qStmt = nullptr;
    if (sqlite3_prepare_v2(db, queueSql, -1, &qStmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        rollbackTransaction();
        return false;
    }
    sqlite3_bind_int(qStmt, 1, queueId);
    int qStep = sqlite3_step(qStmt);
    int qChanged = sqlite3_changes(db);
    if (qStep != SQLITE_DONE) lastError = sqlite3_errmsg(db);
    sqlite3_finalize(qStmt);

    if (qStep != SQLITE_DONE || qChanged == 0) {
        if (lastError.empty()) lastError = "Queue entry is not waiting.";
        rollbackTransaction();
        return false;
    }

    if (visitId > 0 && !diagnosis.empty()) {
        const char* visitSql = "UPDATE visits SET diagnosis = ? WHERE visit_id = ?;";
        sqlite3_stmt* vStmt = nullptr;
        if (sqlite3_prepare_v2(db, visitSql, -1, &vStmt, nullptr) != SQLITE_OK) {
            lastError = sqlite3_errmsg(db);
            rollbackTransaction();
            return false;
        }
        bindText(vStmt, 1, diagnosis);
        sqlite3_bind_int(vStmt, 2, visitId);
        int vStep = sqlite3_step(vStmt);
        if (vStep != SQLITE_DONE) lastError = sqlite3_errmsg(db);
        sqlite3_finalize(vStmt);

        if (vStep != SQLITE_DONE) {
            rollbackTransaction();
            return false;
        }
    }

    if (!commitTransaction()) {
        rollbackTransaction();
        return false;
    }
    return true;
}

bool Database::cancelQueueEntry(int queueId) {
    const char* sql =
        "UPDATE active_queue SET status = 'CANCELLED' WHERE queue_id = ? AND status = 'WAITING';";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return false;
    }
    sqlite3_bind_int(stmt, 1, queueId);
    int stepResult = sqlite3_step(stmt);
    int changed = sqlite3_changes(db);
    if (stepResult != SQLITE_DONE) lastError = sqlite3_errmsg(db);
    sqlite3_finalize(stmt);
    return stepResult == SQLITE_DONE && changed > 0;
}

bool Database::updateQueuePriority(int queueId, int visitId,
                                   const string& newQueueType, int newPriority) {
    if (!beginTransaction()) return false;

    const char* queueSql =
        "UPDATE active_queue SET queue_type = ?, priority = ? "
        "WHERE queue_id = ? AND status = 'WAITING';";
    sqlite3_stmt* qStmt = nullptr;
    if (sqlite3_prepare_v2(db, queueSql, -1, &qStmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        rollbackTransaction();
        return false;
    }
    bindText(qStmt, 1, newQueueType);
    sqlite3_bind_int(qStmt, 2, newPriority);
    sqlite3_bind_int(qStmt, 3, queueId);
    int qStep = sqlite3_step(qStmt);
    int qChanged = sqlite3_changes(db);
    if (qStep != SQLITE_DONE) lastError = sqlite3_errmsg(db);
    sqlite3_finalize(qStmt);

    if (qStep != SQLITE_DONE || qChanged == 0) {
        rollbackTransaction();
        return false;
    }

    if (visitId > 0) {
        const char* visitSql =
            "UPDATE visits SET visit_type = ?, priority_level = ? WHERE visit_id = ?;";
        sqlite3_stmt* vStmt = nullptr;
        if (sqlite3_prepare_v2(db, visitSql, -1, &vStmt, nullptr) != SQLITE_OK) {
            lastError = sqlite3_errmsg(db);
            rollbackTransaction();
            return false;
        }
        bindText(vStmt, 1, newQueueType);
        sqlite3_bind_int(vStmt, 2, newPriority);
        sqlite3_bind_int(vStmt, 3, visitId);
        int vStep = sqlite3_step(vStmt);
        if (vStep != SQLITE_DONE) lastError = sqlite3_errmsg(db);
        sqlite3_finalize(vStmt);

        if (vStep != SQLITE_DONE) {
            rollbackTransaction();
            return false;
        }
    }

    if (!commitTransaction()) {
        rollbackTransaction();
        return false;
    }
    return true;
}

vector<QueueEntry> Database::loadWaitingQueue() {
    vector<QueueEntry> entries;
    const char* sql =
        "SELECT q.queue_id, COALESCE(q.visit_id, 0), q.patient_id, p.name, "
        "q.queue_type, q.priority, q.status, q.enqueued_at "
        "FROM active_queue q "
        "JOIN patients p ON q.patient_id = p.patient_id "
        "WHERE q.status = 'WAITING' "
        "ORDER BY q.queue_id ASC;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        lastError = sqlite3_errmsg(db);
        return entries;
    }

    long long seq = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        QueueEntry entry;
        entry.queueId     = sqlite3_column_int(stmt, 0);
        entry.visitId     = sqlite3_column_int(stmt, 1);
        entry.patientId   = getColumnText(stmt, 2);
        entry.patientName = getColumnText(stmt, 3);
        entry.queueType   = getColumnText(stmt, 4);
        entry.priority    = sqlite3_column_int(stmt, 5);
        entry.arrivalSeq  = ++seq;
        entry.status      = getColumnText(stmt, 6);
        entry.enqueuedAt  = getColumnText(stmt, 7);
        entries.push_back(entry);
    }
    sqlite3_finalize(stmt);
    return entries;
}
