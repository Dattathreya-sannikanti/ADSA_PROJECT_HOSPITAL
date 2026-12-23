// Shared business logic keeping SQLite and all 4 custom DSAs strictly in sync.
#include "HospitalSystem.hpp"
#include "Validation.hpp"

using namespace std;

HospitalSystem::HospitalSystem(const string& dbPath) : db(dbPath) {}

string HospitalSystem::getDisplayName(const QueueEntry& entry) {
    Patient* patient = patientsTable.search(entry.patientId);
    if (patient != nullptr) return patient->name;
    return entry.patientName;
}

void HospitalSystem::fillDisplayNames(vector<QueueEntry>& entries) {
    for (QueueEntry& entry : entries) {
        entry.patientName = getDisplayName(entry);
    }
}

bool HospitalSystem::init(const string& schemaPath, string& errorOut) {
    if (!db.open() || !db.initSchema(schemaPath)) {
        errorOut = db.getLastError();
        return false;
    }
    ServiceResult reloadRes = reloadFromDB();
    if (!reloadRes.ok) {
        errorOut = reloadRes.message;
        return false;
    }
    return true;
}

// Rebuilds all in-memory data structures from SQLite (handy after DB Browser edits).
ServiceResult HospitalSystem::reloadFromDB() {
    patientsTable.clear();
    visitHistory.clear();
    normalQueue.clear();
    emergencyHeap.clear();
    seqCounter = 0;

    vector<Patient> patients = db.loadAllPatients();
    for (const Patient& patient : patients) {
        patientsTable.insert(patient);
    }

    vector<Visit> visits = db.loadAllVisits();
    for (const Visit& visit : visits) {
        visitHistory.append(visit);
    }

    vector<QueueEntry> waiting = db.loadWaitingQueue();
    for (QueueEntry entry : waiting) {
        entry.arrivalSeq = ++seqCounter;
        if (entry.queueType == "EMERGENCY") {
            emergencyHeap.push(entry);
        } else {
            normalQueue.enqueue(entry);
        }
    }

    return {true, 200, "Reloaded all records from SQLite.", "All 4 DSAs + SQLite"};
}

ServiceResult HospitalSystem::registerPatient(const Patient& input, Patient& savedOut) {
    Patient patient;
    patient.patientId = normalizePatientId(input.patientId);
    patient.name      = trim(input.name);
    patient.age       = input.age;
    patient.phone     = trim(input.phone);
    patient.address   = trim(input.address);

    if (!isValidPatientId(patient.patientId)) {
        return {false, 400, "Invalid Patient ID. Use letters, digits, '-' or '_' (no spaces).", "Validation"};
    }
    if (patientsTable.search(patient.patientId) != nullptr) {
        return {false, 409, "Duplicate Patient ID: " + patient.patientId + " already exists.", "HashTable"};
    }
    if (!isValidName(patient.name)) {
        return {false, 400, "Invalid name. Use letters only (spaces, ., -, ' allowed).", "Validation"};
    }
    if (!isValidAge(patient.age)) {
        return {false, 400, "Invalid age. Enter a whole number from 0 to 130.", "Validation"};
    }
    if (!normalizeGender(input.gender, patient.gender)) {
        return {false, 400, "Invalid gender. Use M, F, or O.", "Validation"};
    }
    if (!isValidPhone(patient.phone)) {
        return {false, 400, "Invalid phone number. Enter exactly 10 digits.", "Validation"};
    }

    if (!db.insertPatient(patient)) {
        return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
    }

    patientsTable.insert(patient);
    savedOut = patient;
    return {true, 201, "Patient registered (" + patient.patientId + ").", "HashTable"};
}

ServiceResult HospitalSystem::searchPatient(const string& rawId, Patient& foundOut) {
    string id = normalizePatientId(rawId);
    if (!isValidPatientId(id)) {
        return {false, 400, "Enter a valid Patient ID (e.g., P101).", "Validation"};
    }
    Patient* patient = patientsTable.search(id);
    if (patient == nullptr) {
        return {false, 404, "Patient not found: " + id, "HashTable"};
    }
    foundOut = *patient;
    return {true, 200, "Patient found.", "HashTable"};
}

vector<Patient> HospitalSystem::listPatients() const {
    return patientsTable.getAll();
}

ServiceResult HospitalSystem::updatePatient(const Patient& input, Patient& updatedOut) {
    string id = normalizePatientId(input.patientId);
    Patient* existing = patientsTable.search(id);
    if (existing == nullptr) {
        return {false, 404, "Patient not found: " + id, "HashTable"};
    }

    Patient updated;
    updated.patientId = existing->patientId;
    updated.createdAt = existing->createdAt;
    updated.name      = trim(input.name);
    updated.age       = input.age;
    updated.phone     = trim(input.phone);
    updated.address   = trim(input.address);

    if (!isValidName(updated.name)) {
        return {false, 400, "Invalid name. Use letters only (spaces, ., -, ' allowed).", "Validation"};
    }
    if (!isValidAge(updated.age)) {
        return {false, 400, "Invalid age. Enter a whole number from 0 to 130.", "Validation"};
    }
    if (isValidStoredGender(input.gender)) {
        updated.gender = input.gender;
    } else if (!normalizeGender(input.gender, updated.gender)) {
        return {false, 400, "Invalid gender. Use M, F, or O.", "Validation"};
    }
    if (!isValidPhone(updated.phone)) {
        return {false, 400, "Invalid phone number. Enter exactly 10 digits.", "Validation"};
    }

    if (!db.updatePatient(updated)) {
        return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
    }

    patientsTable.update(updated);
    updatedOut = updated;
    return {true, 200, "Patient details updated.", "HashTable"};
}

ServiceResult HospitalSystem::deletePatient(const string& rawId) {
    string id = normalizePatientId(rawId);
    if (patientsTable.search(id) == nullptr) {
        return {false, 404, "Patient not found: " + id, "HashTable"};
    }
    if (!db.deletePatient(id)) {
        return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
    }

    patientsTable.remove(id);
    visitHistory.removeByPatient(id);
    normalQueue.removeByPatient(id);
    emergencyHeap.removeByPatient(id);
    return {true, 200, "Patient and associated records deleted.", "HashTable + VisitList + Queues"};
}

ServiceResult HospitalSystem::enqueuePatient(const string& rawId, const string& rawQueueType,
                                             int priority, const string& rawSymptoms,
                                             QueueEntry& entryOut) {
    string id = normalizePatientId(rawId);
    Patient* patient = patientsTable.search(id);
    if (patient == nullptr) {
        return {false, 404, "Patient is not registered: " + id, "HashTable"};
    }

    string queueType = toUpper(trim(rawQueueType));
    if (queueType != "NORMAL" && queueType != "EMERGENCY") {
        return {false, 400, "Queue type must be NORMAL or EMERGENCY.", "Validation"};
    }

    int finalPriority = 0;
    if (queueType == "EMERGENCY") {
        if (!isValidPriority(priority)) {
            return {false, 400, "Emergency priority must be between 1 (Critical) and 5 (Minor).", "Validation"};
        }
        finalPriority = priority;
        if (emergencyHeap.hasPatient(id)) {
            return {false, 409, "Patient " + id + " is already waiting in the Emergency queue.", "EmergencyHeap"};
        }
    } else {
        if (normalQueue.hasPatient(id)) {
            return {false, 409, "Patient " + id + " is already waiting in the Normal queue.", "PatientQueue"};
        }
    }

    string symptoms = trim(rawSymptoms);
    if (symptoms.empty()) {
        return {false, 400, "Symptoms cannot be empty.", "Validation"};
    }

    QueueEntry entry;
    entry.patientId   = patient->patientId;
    entry.patientName = patient->name;
    entry.queueType   = queueType;
    entry.priority    = finalPriority;
    entry.status      = "WAITING";

    Visit visit;
    visit.patientId     = patient->patientId;
    visit.visitType     = queueType;
    visit.priorityLevel = finalPriority;
    visit.symptoms      = symptoms;

    if (!db.enqueueWithVisit(entry, visit)) {
        return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
    }

    entry.arrivalSeq = ++seqCounter;
    visitHistory.append(visit);
    if (queueType == "EMERGENCY") {
        emergencyHeap.push(entry);
        entryOut = entry;
        return {true, 201, "Added " + id + " to Emergency queue (P" + to_string(finalPriority) + ").", "EmergencyHeap"};
    }

    normalQueue.enqueue(entry);
    entryOut = entry;
    return {true, 201, "Added " + id + " to Normal queue.", "PatientQueue"};
}

// Updates SQLite first so a database lock never drops a patient from memory.
ServiceResult HospitalSystem::serveNextPatient(const string& rawDiagnosis, QueueEntry& servedOut) {
    bool isEmergency = !emergencyHeap.isEmpty();
    const QueueEntry* nextPtr = isEmergency ? emergencyHeap.peek() : normalQueue.peek();
    if (nextPtr == nullptr) {
        return {false, 404, "No patients waiting.", "EmergencyHeap + PatientQueue"};
    }

    QueueEntry target = *nextPtr;
    string diagnosis = trim(rawDiagnosis);
    if (!db.markServed(target.queueId, target.visitId, diagnosis)) {
        return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
    }

    QueueEntry popped;
    if (isEmergency) emergencyHeap.pop(popped);
    else normalQueue.dequeue(popped);

    popped.patientName = getDisplayName(popped);
    popped.status = "SERVED";
    if (popped.visitId > 0 && !diagnosis.empty()) {
        visitHistory.updateDiagnosis(popped.visitId, diagnosis);
    }

    servedOut = popped;
    string dsaName = isEmergency ? "EmergencyHeap" : "PatientQueue";
    return {true, 200, "Serving " + popped.patientName + " (" + popped.patientId + ").", dsaName};
}

ServiceResult HospitalSystem::escalateQueueEntry(int queueId, int newPriority, QueueEntry& updatedOut) {
    if (!isValidPriority(newPriority)) {
        return {false, 400, "New priority must be between 1 (Critical) and 5 (Minor).", "Validation"};
    }

    QueueEntry found;
    if (normalQueue.findByQueueId(queueId, found)) {
        if (emergencyHeap.hasPatient(found.patientId)) {
            return {false, 409,
                    "Patient " + found.patientId + " is already in the Emergency queue. Cancel one entry first.",
                    "EmergencyHeap"};
        }
        if (!db.updateQueuePriority(found.queueId, found.visitId, "EMERGENCY", newPriority)) {
            return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
        }
        QueueEntry moved;
        normalQueue.removeByQueueId(queueId, moved);
        moved.queueType = "EMERGENCY";
        moved.priority = newPriority;
        moved.patientName = getDisplayName(moved);
        emergencyHeap.push(moved);
        if (moved.visitId > 0) {
            visitHistory.updateTypeAndPriority(moved.visitId, "EMERGENCY", newPriority);
        }
        updatedOut = moved;
        return {true, 200,
                "Escalated " + moved.patientId + " from Normal to Emergency P" + to_string(newPriority) + ".",
                "PatientQueue -> EmergencyHeap"};
    }

    if (emergencyHeap.findByQueueId(queueId, found)) {
        if (!db.updateQueuePriority(found.queueId, found.visitId, "EMERGENCY", newPriority)) {
            return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
        }
        emergencyHeap.updatePriority(queueId, newPriority);
        found.priority = newPriority;
        found.patientName = getDisplayName(found);
        if (found.visitId > 0) {
            visitHistory.updateTypeAndPriority(found.visitId, "EMERGENCY", newPriority);
        }
        updatedOut = found;
        return {true, 200,
                "Updated priority for " + found.patientId + " to P" + to_string(newPriority) + ".",
                "EmergencyHeap"};
    }

    return {false, 404, "Waiting queue entry not found (ID " + to_string(queueId) + ").", "Queues"};
}

ServiceResult HospitalSystem::cancelQueueEntry(int queueId, QueueEntry& cancelledOut) {
    QueueEntry found;
    bool inEmergency = emergencyHeap.findByQueueId(queueId, found);
    bool inNormal = !inEmergency && normalQueue.findByQueueId(queueId, found);
    if (!inEmergency && !inNormal) {
        return {false, 404, "Waiting queue entry not found (ID " + to_string(queueId) + ").", "Queues"};
    }

    if (!db.cancelQueueEntry(queueId)) {
        return {false, 500, "Database error: " + db.getLastError(), "SQLite"};
    }

    QueueEntry removed;
    if (inEmergency) emergencyHeap.removeByQueueId(queueId, removed);
    else normalQueue.removeByQueueId(queueId, removed);
    removed.status = "CANCELLED";
    removed.patientName = getDisplayName(removed);
    cancelledOut = removed;

    string dsaName = inEmergency ? "EmergencyHeap" : "PatientQueue";
    return {true, 200, "Cancelled waiting entry #" + to_string(queueId) + ".", dsaName};
}

QueueSnapshot HospitalSystem::getQueueSnapshot() {
    QueueSnapshot snapshot;
    snapshot.emergency = emergencyHeap.getSortedSnapshot();
    snapshot.normal = normalQueue.toVector();
    fillDisplayNames(snapshot.emergency);
    fillDisplayNames(snapshot.normal);

    if (!snapshot.emergency.empty()) {
        snapshot.hasNext = true;
        snapshot.nextPatient = snapshot.emergency.front();
    } else if (!snapshot.normal.empty()) {
        snapshot.hasNext = true;
        snapshot.nextPatient = snapshot.normal.front();
    }
    return snapshot;
}

ServiceResult HospitalSystem::getVisitHistory(const string& rawId, vector<Visit>& visitsOut) {
    string id = normalizePatientId(rawId);
    if (patientsTable.search(id) == nullptr) {
        return {false, 404, "Patient not found: " + id, "HashTable"};
    }
    visitsOut = visitHistory.getByPatient(id);
    return {true, 200, "Loaded visit history.", "VisitList"};
}
