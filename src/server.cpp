// Local HTTP server exposing HospitalSystem JSON APIs and serving web/ static files.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "HospitalSystem.hpp"
#include "Validation.hpp"
#include "httplib.h"
#include "json.hpp"
#include <climits>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

using namespace std;
using json = nlohmann::json;
namespace fs = std::filesystem;

// Convert C++ structs into JSON objects.
static json patientToJson(const Patient& patient) {
    return {
        {"patientId", patient.patientId},
        {"name", patient.name},
        {"age", patient.age},
        {"gender", patient.gender},
        {"phone", patient.phone},
        {"address", patient.address},
        {"createdAt", patient.createdAt}
    };
}

static json visitToJson(const Visit& visit) {
    return {
        {"visitId", visit.visitId},
        {"patientId", visit.patientId},
        {"visitType", visit.visitType},
        {"priorityLevel", visit.priorityLevel},
        {"symptoms", visit.symptoms},
        {"diagnosis", visit.diagnosis},
        {"visitedAt", visit.visitedAt}
    };
}

static json queueEntryToJson(const QueueEntry& entry) {
    return {
        {"queueId", entry.queueId},
        {"visitId", entry.visitId},
        {"patientId", entry.patientId},
        {"patientName", entry.patientName},
        {"queueType", entry.queueType},
        {"priority", entry.priority},
        {"status", entry.status},
        {"enqueuedAt", entry.enqueuedAt}
    };
}

static void sendJson(httplib::Response& res, int statusCode, const json& payload) {
    res.status = statusCode;
    res.set_content(payload.dump(-1, ' ', false, json::error_handler_t::replace),
                    "application/json; charset=utf-8");
}

static void sendError(httplib::Response& res, int statusCode,
                      const string& message, const string& dsaUsed = "Validation") {
    sendJson(res, statusCode, {
        {"ok", false},
        {"message", message},
        {"dsaUsed", dsaUsed}
    });
}

// Parse request body safely without throwing exceptions on invalid JSON.
static bool parseBodyObject(const httplib::Request& req, json& bodyOut, httplib::Response& res) {
    if (trim(req.body).empty()) {
        sendError(res, 400, "Request body cannot be empty.");
        return false;
    }
    bodyOut = json::parse(req.body, nullptr, false);
    if (bodyOut.is_discarded() || !bodyOut.is_object()) {
        sendError(res, 400, "Invalid JSON payload.");
        return false;
    }
    return true;
}

static bool readStringField(const json& obj, const string& key, bool required,
                            string& outValue, string& errorOut) {
    if (!obj.contains(key) || obj[key].is_null()) {
        if (!required) {
            outValue = "";
            return true;
        }
        errorOut = "Missing required field: " + key;
        return false;
    }
    if (!obj[key].is_string()) {
        errorOut = "Field '" + key + "' must be text.";
        return false;
    }
    outValue = obj[key].get<string>();
    return true;
}

static bool readIntField(const json& obj, const string& key, int& outValue, string& errorOut) {
    if (!obj.contains(key) || obj[key].is_null()) {
        errorOut = "Missing required field: " + key;
        return false;
    }
    const json& val = obj[key];
    if (val.is_number_integer() || val.is_number_unsigned()) {
        long long raw = val.get<long long>();
        if (raw < INT_MIN || raw > INT_MAX) {
            errorOut = "Field '" + key + "' is out of integer range.";
            return false;
        }
        outValue = static_cast<int>(raw);
        return true;
    }
    if (val.is_string() && parseIntStrict(trim(val.get<string>()), outValue)) {
        return true;
    }
    errorOut = "Field '" + key + "' must be a whole number.";
    return false;
}

static bool parsePatientPayload(const json& body, bool requireId,
                                Patient& patientOut, string& errorOut) {
    if (requireId) {
        if (!readStringField(body, "patientId", true, patientOut.patientId, errorOut)) return false;
    }
    if (!readStringField(body, "name", true, patientOut.name, errorOut)) return false;
    if (!readIntField(body, "age", patientOut.age, errorOut)) return false;
    if (!readStringField(body, "gender", true, patientOut.gender, errorOut)) return false;
    if (!readStringField(body, "phone", true, patientOut.phone, errorOut)) return false;
    if (!readStringField(body, "address", false, patientOut.address, errorOut)) return false;
    return true;
}

int main() {
    if (!fs::exists("db/schema.sql")) {
        cerr << "Startup error: db/schema.sql not found. Run server.exe from C:\\hospital_dsa.\n";
        return 1;
    }
    if (!fs::exists("web/index.html")) {
        cerr << "Startup error: web/index.html not found. Run server.exe from C:\\hospital_dsa.\n";
        return 1;
    }

    HospitalSystem hospital("db/hospital.db");
    string initError;
    if (!hospital.init("db/schema.sql", initError)) {
        cerr << "Database startup error: " << initError << "\n";
        return 1;
    }

    // cpp-httplib handles requests on worker threads, so guard shared state with a mutex.
    mutex stateMutex;
    mutex logMutex;
    httplib::Server server;

    server.set_logger([&logMutex](const httplib::Request& req, const httplib::Response& res) {
        if (req.path.rfind("/api/", 0) == 0) {
            lock_guard<mutex> lock(logMutex);
            cout << "[API] " << req.method << " " << req.path << " -> " << res.status << endl;
        }
    });

    server.set_exception_handler([](const httplib::Request& /*req*/, httplib::Response& res,
                                    exception_ptr ep) {
        string message = "Unexpected server error.";
        try {
            if (ep) rethrow_exception(ep);
        } catch (const exception& ex) {
            message = ex.what();
        } catch (...) {
        }
        sendError(res, 500, message, "Server");
    });

    // 1. List all patients (HashTable::getAll)
    server.Get("/api/patients", [&](const httplib::Request& /*req*/, httplib::Response& res) {
        lock_guard<mutex> lock(stateMutex);
        vector<Patient> patients = hospital.listPatients();
        json items = json::array();
        for (const Patient& patient : patients) {
            items.push_back(patientToJson(patient));
        }
        sendJson(res, 200, {
            {"ok", true},
            {"patients", items},
            {"count", patients.size()},
            {"dsaUsed", "HashTable"}
        });
    });

    // 2. Register a new patient (HashTable::insert)
    server.Post("/api/patients", [&](const httplib::Request& req, httplib::Response& res) {
        json body;
        if (!parseBodyObject(req, body, res)) return;

        Patient input;
        string errorMessage;
        if (!parsePatientPayload(body, true, input, errorMessage)) {
            sendError(res, 400, errorMessage);
            return;
        }

        lock_guard<mutex> lock(stateMutex);
        Patient saved;
        ServiceResult result = hospital.registerPatient(input, saved);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, result.statusCode, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"patient", patientToJson(saved)}
        });
    });

    // 3. Visit history for one patient (VisitList linear scan)
    server.Get(R"(/api/patients/([^/]+)/visits)", [&](const httplib::Request& req, httplib::Response& res) {
        string rawId = req.matches[1].str();
        lock_guard<mutex> lock(stateMutex);

        Patient patient;
        ServiceResult foundRes = hospital.searchPatient(rawId, patient);
        if (!foundRes.ok) {
            sendError(res, foundRes.statusCode, foundRes.message, foundRes.dsaUsed);
            return;
        }

        vector<Visit> visits;
        ServiceResult visitRes = hospital.getVisitHistory(rawId, visits);
        if (!visitRes.ok) {
            sendError(res, visitRes.statusCode, visitRes.message, visitRes.dsaUsed);
            return;
        }

        json items = json::array();
        for (const Visit& visit : visits) {
            items.push_back(visitToJson(visit));
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", visitRes.message},
            {"dsaUsed", visitRes.dsaUsed},
            {"patient", patientToJson(patient)},
            {"visits", items}
        });
    });

    // 4. Search one patient by ID (HashTable::search)
    server.Get(R"(/api/patients/([^/]+))", [&](const httplib::Request& req, httplib::Response& res) {
        string rawId = req.matches[1].str();
        lock_guard<mutex> lock(stateMutex);
        Patient found;
        ServiceResult result = hospital.searchPatient(rawId, found);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"patient", patientToJson(found)}
        });
    });

    // 5. Update patient details (HashTable::update)
    server.Put(R"(/api/patients/([^/]+))", [&](const httplib::Request& req, httplib::Response& res) {
        json body;
        if (!parseBodyObject(req, body, res)) return;

        Patient input;
        string errorMessage;
        if (!parsePatientPayload(body, false, input, errorMessage)) {
            sendError(res, 400, errorMessage);
            return;
        }
        input.patientId = req.matches[1].str();

        lock_guard<mutex> lock(stateMutex);
        Patient updated;
        ServiceResult result = hospital.updatePatient(input, updated);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"patient", patientToJson(updated)}
        });
    });

    // 6. Delete patient and cascade across SQLite + all 4 DSAs
    server.Delete(R"(/api/patients/([^/]+))", [&](const httplib::Request& req, httplib::Response& res) {
        string rawId = req.matches[1].str();
        lock_guard<mutex> lock(stateMutex);
        ServiceResult result = hospital.deletePatient(rawId);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed}
        });
    });

    // 7. Live queue snapshot (Emergency Min-Heap + Normal FIFO Queue)
    server.Get("/api/queues", [&](const httplib::Request& /*req*/, httplib::Response& res) {
        lock_guard<mutex> lock(stateMutex);
        QueueSnapshot snap = hospital.getQueueSnapshot();
        size_t patientCount = hospital.listPatients().size();

        json emergencyArr = json::array();
        for (const QueueEntry& entry : snap.emergency) {
            emergencyArr.push_back(queueEntryToJson(entry));
        }
        json normalArr = json::array();
        for (const QueueEntry& entry : snap.normal) {
            normalArr.push_back(queueEntryToJson(entry));
        }

        json nextJson = nullptr;
        if (snap.hasNext) nextJson = queueEntryToJson(snap.nextPatient);

        sendJson(res, 200, {
            {"ok", true},
            {"emergency", emergencyArr},
            {"normal", normalArr},
            {"emergencyCount", snap.emergency.size()},
            {"normalCount", snap.normal.size()},
            {"totalWaiting", snap.emergency.size() + snap.normal.size()},
            {"patientCount", patientCount},
            {"hasNext", snap.hasNext},
            {"nextPatient", nextJson},
            {"dsaUsed", "EmergencyHeap + PatientQueue"}
        });
    });

    // 8. Enqueue normal patient (PatientQueue::enqueue)
    server.Post("/api/queue/normal", [&](const httplib::Request& req, httplib::Response& res) {
        json body;
        if (!parseBodyObject(req, body, res)) return;

        string patientId;
        string symptoms;
        string errorMessage;
        if (!readStringField(body, "patientId", true, patientId, errorMessage) ||
            !readStringField(body, "symptoms", true, symptoms, errorMessage)) {
            sendError(res, 400, errorMessage);
            return;
        }

        lock_guard<mutex> lock(stateMutex);
        QueueEntry entry;
        ServiceResult result = hospital.enqueuePatient(patientId, "NORMAL", 0, symptoms, entry);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, result.statusCode, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"entry", queueEntryToJson(entry)}
        });
    });

    // 9. Enqueue emergency patient (EmergencyHeap::push)
    server.Post("/api/queue/emergency", [&](const httplib::Request& req, httplib::Response& res) {
        json body;
        if (!parseBodyObject(req, body, res)) return;

        string patientId;
        string symptoms;
        int priority = 0;
        string errorMessage;
        if (!readStringField(body, "patientId", true, patientId, errorMessage) ||
            !readIntField(body, "priority", priority, errorMessage) ||
            !readStringField(body, "symptoms", true, symptoms, errorMessage)) {
            sendError(res, 400, errorMessage);
            return;
        }

        lock_guard<mutex> lock(stateMutex);
        QueueEntry entry;
        ServiceResult result = hospital.enqueuePatient(patientId, "EMERGENCY", priority, symptoms, entry);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, result.statusCode, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"entry", queueEntryToJson(entry)}
        });
    });

    // 10. Serve next patient (Emergency first, with optional diagnosis note)
    server.Post("/api/queue/serve", [&](const httplib::Request& req, httplib::Response& res) {
        string diagnosis;
        if (!trim(req.body).empty()) {
            json body;
            if (!parseBodyObject(req, body, res)) return;
            string errorMessage;
            if (!readStringField(body, "diagnosis", false, diagnosis, errorMessage)) {
                sendError(res, 400, errorMessage);
                return;
            }
        }

        lock_guard<mutex> lock(stateMutex);
        QueueEntry served;
        ServiceResult result = hospital.serveNextPatient(diagnosis, served);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"served", queueEntryToJson(served)}
        });
    });

    // 11. Escalate Normal->Emergency or change Emergency priority
    server.Patch(R"(/api/queue/(\d+)/escalate)", [&](const httplib::Request& req, httplib::Response& res) {
        int queueId = 0;
        if (!parseIntStrict(req.matches[1].str(), queueId) || queueId <= 0) {
            sendError(res, 400, "Invalid queue ID.");
            return;
        }

        json body;
        if (!parseBodyObject(req, body, res)) return;

        int newPriority = 0;
        string errorMessage;
        if (!readIntField(body, "priority", newPriority, errorMessage)) {
            sendError(res, 400, errorMessage);
            return;
        }

        lock_guard<mutex> lock(stateMutex);
        QueueEntry updated;
        ServiceResult result = hospital.escalateQueueEntry(queueId, newPriority, updated);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"entry", queueEntryToJson(updated)}
        });
    });

    // 12. Cancel a waiting queue entry without deleting the patient
    server.Delete(R"(/api/queue/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        int queueId = 0;
        if (!parseIntStrict(req.matches[1].str(), queueId) || queueId <= 0) {
            sendError(res, 400, "Invalid queue ID.");
            return;
        }

        lock_guard<mutex> lock(stateMutex);
        QueueEntry cancelled;
        ServiceResult result = hospital.cancelQueueEntry(queueId, cancelled);
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed},
            {"entry", queueEntryToJson(cancelled)}
        });
    });

    // 13. Rebuild all in-memory DSAs from SQLite (after edits in DB Browser)
    server.Post("/api/reload", [&](const httplib::Request& /*req*/, httplib::Response& res) {
        lock_guard<mutex> lock(stateMutex);
        ServiceResult result = hospital.reloadFromDB();
        if (!result.ok) {
            sendError(res, result.statusCode, result.message, result.dsaUsed);
            return;
        }
        sendJson(res, 200, {
            {"ok", true},
            {"message", result.message},
            {"dsaUsed", result.dsaUsed}
        });
    });

    if (!server.set_mount_point("/", "web")) {
        cerr << "Startup error: Could not mount web/ directory.\n";
        return 1;
    }

    const string host = "127.0.0.1";
    const int port = 8080;
    cout << "=====================================================\n"
         << "Hospital Patient & Emergency Queue Server\n"
         << "Open in browser: http://" << host << ":" << port << "\n"
         << "Press Ctrl + C to stop.\n"
         << "=====================================================\n" << flush;

    if (!server.listen(host, port)) {
        cerr << "Server failed to start on " << host << ":" << port
             << ". The port may already be in use.\n";
        return 1;
    }
    return 0;
}
