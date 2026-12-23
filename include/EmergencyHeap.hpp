#ifndef EMERGENCY_HEAP_HPP
#define EMERGENCY_HEAP_HPP

// Custom Binary Min-Heap for emergency triage (P1 Critical served before P5 Minor).
#include "Models.hpp"
#include <cstddef>
#include <string>
#include <vector>

class EmergencyHeap {
private:
    std::vector<QueueEntry> heap;

    bool hasHigherUrgency(const QueueEntry& first, const QueueEntry& second) const;
    void siftUp(size_t index);
    void siftDown(size_t index);

public:
    void push(const QueueEntry& entry);                             // O(log n)
    bool pop(QueueEntry& outEntry);                                 // O(log n)
    const QueueEntry* peek() const;                                 // O(1)
    bool hasPatient(const std::string& patientId) const;            // O(n)
    bool findByQueueId(int queueId, QueueEntry& outEntry) const;    // O(n)
    bool removeByQueueId(int queueId, QueueEntry& removedEntry);    // O(n)
    bool updatePriority(int queueId, int newPriority);              // O(n)
    void removeByPatient(const std::string& patientId);             // O(n)
    std::vector<QueueEntry> getSortedSnapshot() const;              // O(n log n)
    void clear();                                                   // O(n)
    bool isEmpty() const { return heap.empty(); }                   // O(1)
    size_t size() const { return heap.size(); }                     // O(1)
};

#endif
