#ifndef DATABASE_HPP
#define DATABASE_HPP

// SQLite persistence wrapper using parameterized queries and transactions.
#include "Models.hpp"
#include "sqlite3.h"
#include <string>
#include <vector>

class Database {
private:
    sqlite3* db = nullptr;
    std::string dbPath;
    std::string lastError;

    bool executeSimple(const std::string& sql);
    int insertVisitRow(Visit& visit);
    int insertQueueRow(QueueEntry& entry);
    std::string fetchTimestampByText(const char* sql, const std::string& key);
    std::string fetchTimestampByInt(const char* sql, int key);

public:
    explicit Database(const std::string& path = "db/hospital.db");
    ~Database();

    // Disable copying because this class owns a raw sqlite3* connection handle.
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open();
    bool initSchema(const std::string& schemaPath = "db/schema.sql");
    std::string getLastError() const { return lastError; }

    bool beginTransaction();
    bool commitTransaction();
    void rollbackTransaction();

    // Patient CRUD
    bool insertPatient(Patient& patient);
    bool updatePatient(const Patient& patient);
    bool deletePatient(const std::string& patientId);
    std::vector<Patient> loadAllPatients();

    // Visit History
    std::vector<Visit> loadAllVisits();

    // Active Queue (atomic with linked visit row)
    bool enqueueWithVisit(QueueEntry& entry, Visit& visit);
    bool markServed(int queueId, int visitId, const std::string& diagnosis);
    bool cancelQueueEntry(int queueId);
    bool updateQueuePriority(int queueId, int visitId,
                             const std::string& newQueueType, int newPriority);
    std::vector<QueueEntry> loadWaitingQueue();
};

#endif
