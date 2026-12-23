#ifndef PATIENT_QUEUE_HPP
#define PATIENT_QUEUE_HPP

// Custom FIFO Queue (linked list) for normal non-emergency patients.
#include "Models.hpp"
#include <cstddef>
#include <string>
#include <vector>

struct QNode {
    QueueEntry data;
    QNode* next = nullptr;
    explicit QNode(const QueueEntry& entry) : data(entry) {}
};

class PatientQueue {
private:
    QNode* frontNode = nullptr;
    QNode* rearNode = nullptr;
    size_t count = 0;

public:
    PatientQueue() = default;
    ~PatientQueue();

    // Disable copying to avoid double-free of raw queue node pointers.
    PatientQueue(const PatientQueue&) = delete;
    PatientQueue& operator=(const PatientQueue&) = delete;

    void enqueue(const QueueEntry& entry);                          // O(1)
    bool dequeue(QueueEntry& outEntry);                             // O(1)
    const QueueEntry* peek() const;                                 // O(1)
    bool hasPatient(const std::string& patientId) const;            // O(n)
    bool findByQueueId(int queueId, QueueEntry& outEntry) const;    // O(n)
    bool removeByQueueId(int queueId, QueueEntry& removedEntry);    // O(n)
    void removeByPatient(const std::string& patientId);             // O(n)
    std::vector<QueueEntry> toVector() const;                       // O(n)
    void clear();                                                   // O(n)
    bool isEmpty() const { return count == 0; }                     // O(1)
    size_t size() const { return count; }                           // O(1)
};

#endif
