// Custom Binary Min-Heap ordering emergencies by priority (1-5), then arrival order.
#include "EmergencyHeap.hpp"
#include <utility>

using namespace std;

// Lower priority value is more urgent; ties are broken FIFO using arrivalSeq.
bool EmergencyHeap::hasHigherUrgency(const QueueEntry& first, const QueueEntry& second) const {
    if (first.priority != second.priority) {
        return first.priority < second.priority;
    }
    return first.arrivalSeq < second.arrivalSeq;
}

// Time: O(log n).
void EmergencyHeap::siftUp(size_t index) {
    while (index > 0) {
        size_t parent = (index - 1) / 2;
        if (hasHigherUrgency(heap[index], heap[parent])) {
            swap(heap[index], heap[parent]);
            index = parent;
        } else {
            break;
        }
    }
}

// Time: O(log n).
void EmergencyHeap::siftDown(size_t index) {
    size_t length = heap.size();
    while (true) {
        size_t left = 2 * index + 1;
        size_t right = 2 * index + 2;
        size_t mostUrgent = index;

        if (left < length && hasHigherUrgency(heap[left], heap[mostUrgent])) {
            mostUrgent = left;
        }
        if (right < length && hasHigherUrgency(heap[right], heap[mostUrgent])) {
            mostUrgent = right;
        }

        if (mostUrgent != index) {
            swap(heap[index], heap[mostUrgent]);
            index = mostUrgent;
        } else {
            break;
        }
    }
}

// Time: O(log n).
void EmergencyHeap::push(const QueueEntry& entry) {
    heap.push_back(entry);
    siftUp(heap.size() - 1);
}

// Time: O(log n).
bool EmergencyHeap::pop(QueueEntry& outEntry) {
    if (heap.empty()) return false;
    outEntry = heap.front();
    heap.front() = heap.back();
    heap.pop_back();
    if (!heap.empty()) siftDown(0);
    return true;
}

// Time: O(1).
const QueueEntry* EmergencyHeap::peek() const {
    return heap.empty() ? nullptr : &heap.front();
}

// Time: O(n).
bool EmergencyHeap::hasPatient(const string& patientId) const {
    for (const QueueEntry& entry : heap) {
        if (entry.patientId == patientId) return true;
    }
    return false;
}

// Time: O(n).
bool EmergencyHeap::findByQueueId(int queueId, QueueEntry& outEntry) const {
    for (const QueueEntry& entry : heap) {
        if (entry.queueId == queueId) {
            outEntry = entry;
            return true;
        }
    }
    return false;
}

// Time: O(n) to locate + O(log n) to restore heap order.
bool EmergencyHeap::removeByQueueId(int queueId, QueueEntry& removedEntry) {
    for (size_t i = 0; i < heap.size(); ++i) {
        if (heap[i].queueId == queueId) {
            removedEntry = heap[i];
            heap[i] = heap.back();
            heap.pop_back();
            // Replacement element may belong higher or lower in the tree.
            if (i < heap.size()) {
                siftUp(i);
                siftDown(i);
            }
            return true;
        }
    }
    return false;
}

// Time: O(n) to locate + O(log n) to restore heap order.
bool EmergencyHeap::updatePriority(int queueId, int newPriority) {
    for (size_t i = 0; i < heap.size(); ++i) {
        if (heap[i].queueId == queueId) {
            heap[i].priority = newPriority;
            siftUp(i);
            siftDown(i);
            return true;
        }
    }
    return false;
}

// Time: O(n) using bottom-up heapify after filtering.
void EmergencyHeap::removeByPatient(const string& patientId) {
    vector<QueueEntry> kept;
    kept.reserve(heap.size());
    for (const QueueEntry& entry : heap) {
        if (entry.patientId != patientId) {
            kept.push_back(entry);
        }
    }
    if (kept.size() == heap.size()) return;
    heap = move(kept);
    size_t i = heap.size() / 2;
    while (i > 0) {
        --i;
        siftDown(i);
    }
}

// Time: O(n log n), Space: O(n). Copies the heap so displaying never modifies it.
vector<QueueEntry> EmergencyHeap::getSortedSnapshot() const {
    EmergencyHeap copy = *this;
    vector<QueueEntry> ordered;
    ordered.reserve(copy.size());
    QueueEntry entry;
    while (copy.pop(entry)) {
        ordered.push_back(entry);
    }
    return ordered;
}

// Time: O(n).
void EmergencyHeap::clear() {
    heap.clear();
}
