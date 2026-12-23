// Readable CLI backup reusing HospitalSystem and shared Validation rules.
#include "HospitalSystem.hpp"
#include "Validation.hpp"
#include <iostream>
#include <string>
#include <vector>

using namespace std;

static string readLineTrimmed() {
    string line;
    if (!getline(cin, line)) return "";
    return trim(line);
}

static string promptName(const string& label, bool allowKeep = false, const string& current = "") {
    while (true) {
        cout << label;
        string input = readLineTrimmed();
        if (!cin) return current;
        if (allowKeep && input.empty()) return current;
        if (isValidName(input)) return input;
        cout << "Invalid name. Use letters only (e.g., Asha Rao).\n";
    }
}

static int promptIntInRange(const string& label, int minVal, int maxVal,
                            bool allowKeep = false, int current = 0) {
    while (true) {
        cout << label;
        string input = readLineTrimmed();
        if (!cin) return current;
        if (allowKeep && input.empty()) return current;
        int value = 0;
        if (parseIntStrict(input, value) && value >= minVal && value <= maxVal) {
            return value;
        }
        cout << "Invalid number. Enter " << minVal << " to " << maxVal << ".\n";
    }
}

static string promptGender(const string& label, bool allowKeep = false, const string& current = "") {
    while (true) {
        cout << label;
        string input = readLineTrimmed();
        if (!cin) return current;
        if (allowKeep && input.empty()) return current;
        string normalized;
        if (normalizeGender(input, normalized)) return normalized;
        cout << "Invalid gender. Enter M, F, or O.\n";
    }
}

static string promptPhone(const string& label, bool allowKeep = false, const string& current = "") {
    while (true) {
        cout << label;
        string input = readLineTrimmed();
        if (!cin) return current;
        if (allowKeep && input.empty()) return current;
        if (isValidPhone(input)) return input;
        cout << "Invalid phone. Enter exactly 10 digits (e.g., 9876543210).\n";
    }
}

static void handleRegister(HospitalSystem& system) {
    Patient patient;
    cout << "Patient ID (e.g., P101, no spaces): ";
    patient.patientId = readLineTrimmed();
    if (!cin) return;

    patient.name = promptName("Name (e.g., Asha Rao): ");
    patient.age  = promptIntInRange("Age (0-130, e.g., 28): ", 0, 130);
    // Keep prompt strictly M/F/O while storing normalized full words.
    string genderText = promptGender("Gender (M/F/O): ");
    patient.gender = (genderText == "Male") ? "M" : (genderText == "Female" ? "F" : "O");
    patient.phone = promptPhone("Phone (10 digits, e.g., 9876543210): ");
    cout << "Address (optional, e.g., 12 MG Road): ";
    patient.address = readLineTrimmed();

    Patient saved;
    ServiceResult res = system.registerPatient(patient, saved);
    cout << res.message;
    if (res.ok) cout << " [" << saved.gender << " | DSA: " << res.dsaUsed << "]";
    cout << "\n";
}

static void handleSearch(HospitalSystem& system) {
    cout << "Enter Patient ID (e.g., P101): ";
    string id = readLineTrimmed();
    Patient found;
    ServiceResult res = system.searchPatient(id, found);
    if (!res.ok) {
        cout << res.message << "\n";
        return;
    }
    cout << "ID: " << found.patientId
         << " | Name: " << found.name
         << " | Age: " << found.age
         << " | Gender: " << found.gender
         << " | Phone: " << found.phone
         << " | Address: " << found.address
         << " | Created: " << found.createdAt << "\n";
}

static void handleListPatients(HospitalSystem& system) {
    vector<Patient> patients = system.listPatients();
    if (patients.empty()) {
        cout << "No patients registered yet.\n";
        return;
    }
    cout << "\n-- Registered Patients (" << patients.size() << ") --\n";
    for (const Patient& patient : patients) {
        cout << patient.patientId << " | " << patient.name
             << " | " << patient.age << "y, " << patient.gender
             << " | " << patient.phone << "\n";
    }
}

static void handleUpdate(HospitalSystem& system) {
    cout << "Enter Patient ID to update (e.g., P101): ";
    string id = readLineTrimmed();
    Patient existing;
    ServiceResult findRes = system.searchPatient(id, existing);
    if (!findRes.ok) {
        cout << findRes.message << "\n";
        return;
    }

    Patient updated = existing;
    updated.name   = promptName("New Name [" + existing.name + "] (Enter to keep): ", true, existing.name);
    updated.age    = promptIntInRange("New Age [" + to_string(existing.age) + "] (0-130, Enter to keep): ", 0, 130, true, existing.age);
    updated.gender = promptGender("New Gender [" + existing.gender + "] (M/F/O, Enter to keep): ", true, existing.gender);
    updated.phone  = promptPhone("New Phone [" + existing.phone + "] (10 digits, Enter to keep): ", true, existing.phone);
    cout << "New Address [" << existing.address << "] (Enter to keep): ";
    string addrInput = readLineTrimmed();
    if (!addrInput.empty()) updated.address = addrInput;

    Patient saved;
    ServiceResult res = system.updatePatient(updated, saved);
    cout << res.message << "\n";
}

static void handleDelete(HospitalSystem& system) {
    cout << "Enter Patient ID to delete (e.g., P101): ";
    string id = readLineTrimmed();
    ServiceResult res = system.deletePatient(id);
    cout << res.message << "\n";
}

static void handleEnqueue(HospitalSystem& system, const string& queueType) {
    cout << "Enter Patient ID (e.g., P101): ";
    string id = readLineTrimmed();
    int priority = 0;
    if (queueType == "EMERGENCY") {
        priority = promptIntInRange(
            "Priority (1=Critical, 2=Severe, 3=Moderate, 4=Low, 5=Minor): ", 1, 5);
    }
    cout << "Symptoms (e.g., Fever, Chest pain): ";
    string symptoms = readLineTrimmed();

    QueueEntry entry;
    ServiceResult res = system.enqueuePatient(id, queueType, priority, symptoms, entry);
    cout << res.message;
    if (res.ok) cout << " [Queue #" << entry.queueId << " | DSA: " << res.dsaUsed << "]";
    cout << "\n";
}

static void handleViewQueues(HospitalSystem& system) {
    QueueSnapshot snap = system.getQueueSnapshot();
    size_t total = snap.emergency.size() + snap.normal.size();
    cout << "\nWaiting -> Emergency: " << snap.emergency.size()
         << " | Normal: " << snap.normal.size()
         << " | Total: " << total << "\n";

    if (!snap.hasNext) {
        cout << "Both queues are empty.\n";
        return;
    }

    cout << "Next Patient: [" << snap.nextPatient.queueType;
    if (snap.nextPatient.queueType == "EMERGENCY") cout << " P" << snap.nextPatient.priority;
    cout << "] " << snap.nextPatient.patientName
         << " (" << snap.nextPatient.patientId << ", #" << snap.nextPatient.queueId << ")\n";

    if (!snap.emergency.empty()) {
        cout << "\n-- Emergency Queue (Min-Heap Priority Order) --\n";
        for (size_t i = 0; i < snap.emergency.size(); ++i) {
            const QueueEntry& item = snap.emergency[i];
            cout << (i + 1) << ". #" << item.queueId << " [P" << item.priority << "] "
                 << item.patientName << " (" << item.patientId << ") @ " << item.enqueuedAt << "\n";
        }
    }

    if (!snap.normal.empty()) {
        cout << "\n-- Normal Queue (FIFO Order) --\n";
        for (size_t i = 0; i < snap.normal.size(); ++i) {
            const QueueEntry& item = snap.normal[i];
            cout << (i + 1) << ". #" << item.queueId << " "
                 << item.patientName << " (" << item.patientId << ") @ " << item.enqueuedAt << "\n";
        }
    }
}

static void handleServeNext(HospitalSystem& system) {
    cout << "Diagnosis note (optional, Enter to skip): ";
    string diagnosis = readLineTrimmed();
    QueueEntry served;
    ServiceResult res = system.serveNextPatient(diagnosis, served);
    cout << res.message;
    if (res.ok) cout << " [DSA: " << res.dsaUsed << "]";
    cout << "\n";
}

static void handleEscalate(HospitalSystem& system) {
    int queueId = promptIntInRange("Enter waiting Queue # (from View Queues): ", 1, 1000000);
    int newPriority = promptIntInRange(
        "New Emergency Priority (1=Critical to 5=Minor): ", 1, 5);
    QueueEntry updated;
    ServiceResult res = system.escalateQueueEntry(queueId, newPriority, updated);
    cout << res.message;
    if (res.ok) cout << " [DSA: " << res.dsaUsed << "]";
    cout << "\n";
}

static void handleCancel(HospitalSystem& system) {
    int queueId = promptIntInRange("Enter waiting Queue # to cancel: ", 1, 1000000);
    QueueEntry cancelled;
    ServiceResult res = system.cancelQueueEntry(queueId, cancelled);
    cout << res.message;
    if (res.ok) cout << " [DSA: " << res.dsaUsed << "]";
    cout << "\n";
}

static void handleVisitHistory(HospitalSystem& system) {
    cout << "Enter Patient ID (e.g., P101): ";
    string id = readLineTrimmed();
    vector<Visit> visits;
    ServiceResult res = system.getVisitHistory(id, visits);
    if (!res.ok) {
        cout << res.message << "\n";
        return;
    }
    if (visits.empty()) {
        cout << "No visit history found.\n";
        return;
    }
    cout << "\n-- Visit History (Linked List) --\n";
    for (const Visit& visit : visits) {
        cout << "- [" << visit.visitType;
        if (visit.visitType == "EMERGENCY") cout << " P" << visit.priorityLevel;
        cout << "] " << visit.visitedAt << " | Symptoms: " << visit.symptoms;
        if (!visit.diagnosis.empty()) cout << " | Diagnosis: " << visit.diagnosis;
        cout << "\n";
    }
}

int main() {
    HospitalSystem system("db/hospital.db");
    string errorMessage;
    if (!system.init("db/schema.sql", errorMessage)) {
        cerr << "Startup error: " << errorMessage
             << "\nMake sure you run this from C:\\hospital_dsa.\n";
        return 1;
    }

    int choice = -1;
    while (choice != 0) {
        cout << "\n=== Hospital Patient & Emergency Queue (CLI) ===\n"
             << "1. Register Patient\n"
             << "2. Search Patient by ID\n"
             << "3. List All Patients\n"
             << "4. Update Patient Details\n"
             << "5. Delete Patient\n"
             << "6. Add to Normal Queue\n"
             << "7. Add to Emergency Queue (Priority 1-5)\n"
             << "8. View Next Patient, Waiting Counts & Current Queues\n"
             << "9. Serve Next Patient (Emergency First + Optional Diagnosis)\n"
             << "10. Escalate / Change Priority of Waiting Entry\n"
             << "11. Cancel Waiting Entry\n"
             << "12. View Patient Visit History\n"
             << "0. Exit\n"
             << "Choice (0-12): ";

        if (!cin) break;
        string input = readLineTrimmed();
        if (!cin) break;
        if (!parseIntStrict(input, choice)) {
            choice = -1;
            cout << "Invalid input. Enter a number from 0 to 12.\n";
            continue;
        }

        if (choice == 1) handleRegister(system);
        else if (choice == 2) handleSearch(system);
        else if (choice == 3) handleListPatients(system);
        else if (choice == 4) handleUpdate(system);
        else if (choice == 5) handleDelete(system);
        else if (choice == 6) handleEnqueue(system, "NORMAL");
        else if (choice == 7) handleEnqueue(system, "EMERGENCY");
        else if (choice == 8) handleViewQueues(system);
        else if (choice == 9) handleServeNext(system);
        else if (choice == 10) handleEscalate(system);
        else if (choice == 11) handleCancel(system);
        else if (choice == 12) handleVisitHistory(system);
        else if (choice != 0) cout << "Invalid choice. Select 0 to 12.\n";
    }
    return 0;
}
