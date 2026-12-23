#ifndef HOSPITAL_SYSTEM_HPP
#define HOSPITAL_SYSTEM_HPP

// Coordinates SQLite and all 4 custom DSAs so CLI and HTTP server share identical logic.
#include "Database.hpp"
#include "EmergencyHeap.hpp"
#include "HashTable.hpp"
#include "PatientQueue.hpp"
#include "VisitList.hpp"
#include <string>
#include <vector>

struct ServiceResult {
    bool ok = false;
    int statusCode = 200;       // HTTP-style code: 200, 201, 400, 404, 409, 500
    std::string message;
    std::string dsaUsed;        // Highlights which custom DSA handled the operation
};

struct QueueSnapshot {
    std::vector<QueueEntry> emergency;
    std::vector<QueueEntry> normal;
    bool hasNext = false;
    QueueEntry nextPatient;
};

class HospitalSystem {
private:
    Database db;
    HashTable patientsTable;
    VisitList visitHistory;
    PatientQueue normalQueue;
    EmergencyHeap emergencyHeap;
    long long seqCounter = 0;

    std::string getDisplayName(const QueueEntry& entry);
    void fillDisplayNames(std::vector<QueueEntry>& entries);

public:
    explicit HospitalSystem(const std::string& dbPath = "db/hospital.db");

    bool init(const std::string& schemaPath, std::string& errorOut);
    ServiceResult reloadFromDB();

    ServiceResult registerPatient(const Patient& input, Patient& savedOut);
    ServiceResult searchPatient(const std::string& rawId, Patient& foundOut);
    std::vector<Patient> listPatients() const;
    ServiceResult updatePatient(const Patient& input, Patient& updatedOut);
    ServiceResult deletePatient(const std::string& rawId);

    ServiceResult enqueuePatient(const std::string& rawId, const std::string& queueType,
                                 int priority, const std::string& rawSymptoms,
                                 QueueEntry& entryOut);
    ServiceResult serveNextPatient(const std::string& rawDiagnosis, QueueEntry& servedOut);
    ServiceResult escalateQueueEntry(int queueId, int newPriority, QueueEntry& updatedOut);
    ServiceResult cancelQueueEntry(int queueId, QueueEntry& cancelledOut);

    QueueSnapshot getQueueSnapshot();
    ServiceResult getVisitHistory(const std::string& rawId, std::vector<Visit>& visitsOut);
};

#endif
