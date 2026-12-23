#ifndef MODELS_HPP
#define MODELS_HPP

// Core plain structs shared across SQLite, custom DSAs, CLI, and HTTP server.
#include <string>

struct Patient {
    std::string patientId;  // Normalized uppercase ID (e.g., "P101")
    std::string name;
    int age = 0;
    std::string gender;     // Strictly "Male", "Female", or "Other"
    std::string phone;      // Exactly 10 digits
    std::string address;
    std::string createdAt;
};

struct Visit {
    int visitId = 0;
    std::string patientId;
    std::string visitType;  // "NORMAL" or "EMERGENCY"
    int priorityLevel = 0;  // 0 for NORMAL, 1 (Critical) to 5 (Minor) for EMERGENCY
    std::string symptoms;
    std::string diagnosis;  // Optional note saved when the patient is served
    std::string visitedAt;
};

struct QueueEntry {
    int queueId = 0;
    int visitId = 0;          // Links back to the visit row for diagnosis updates
    std::string patientId;
    std::string patientName;
    std::string queueType;    // "NORMAL" or "EMERGENCY"
    int priority = 0;         // Lower value = higher urgency in Min-Heap
    long long arrivalSeq = 0; // Tie-breaker so equal priorities stay FIFO
    std::string status;       // "WAITING", "SERVED", or "CANCELLED"
    std::string enqueuedAt;
};

#endif
