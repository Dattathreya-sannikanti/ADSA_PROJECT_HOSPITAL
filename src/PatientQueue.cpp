// Custom FIFO Queue implemented with a singly linked list.
#include "PatientQueue.hpp"

using namespace std;

PatientQueue::~PatientQueue() {
    clear();
}

// Time: O(1).
void PatientQueue::enqueue(const QueueEntry& entry) {
    QNode* newNode = new QNode(entry);
    if (rearNode == nullptr) {
        frontNode = rearNode = newNode;
    } else {
        rearNode->next = newNode;
        rearNode = newNode;
    }
    ++count;
}

// Time: O(1).
bool PatientQueue::dequeue(QueueEntry& outEntry) {
    if (frontNode == nullptr) return false;
    QNode* oldFront = frontNode;
    outEntry = oldFront->data;
    frontNode = frontNode->next;
    if (frontNode == nullptr) rearNode = nullptr;
    delete oldFront;
    --count;
    return true;
}

// Time: O(1).
const QueueEntry* PatientQueue::peek() const {
    return frontNode ? &frontNode->data : nullptr;
}

// Time: O(n). Used to stop duplicate active entries in the normal queue.
bool PatientQueue::hasPatient(const string& patientId) const {
    QNode* current = frontNode;
    while (current != nullptr) {
        if (current->data.patientId == patientId) return true;
        current = current->next;
    }
    return false;
}

// Time: O(n).
bool PatientQueue::findByQueueId(int queueId, QueueEntry& outEntry) const {
    QNode* current = frontNode;
    while (current != nullptr) {
        if (current->data.queueId == queueId) {
            outEntry = current->data;
            return true;
        }
        current = current->next;
    }
    return false;
}

// Time: O(n). Removes one waiting entry (used by cancel and Normal->Emergency escalate).
bool PatientQueue::removeByQueueId(int queueId, QueueEntry& removedEntry) {
    QNode* current = frontNode;
    QNode* previous = nullptr;
    while (current != nullptr) {
        if (current->data.queueId == queueId) {
            removedEntry = current->data;
            if (previous != nullptr) previous->next = current->next;
            else frontNode = current->next;
            if (current == rearNode) rearNode = previous;
            delete current;
            --count;
            return true;
        }
        previous = current;
        current = current->next;
    }
    return false;
}

// Time: O(n).
void PatientQueue::removeByPatient(const string& patientId) {
    QNode* current = frontNode;
    QNode* previous = nullptr;
    while (current != nullptr) {
        if (current->data.patientId == patientId) {
            QNode* toDelete = current;
            if (previous != nullptr) {
                previous->next = current->next;
                current = previous->next;
            } else {
                frontNode = current->next;
                current = frontNode;
            }
            if (toDelete == rearNode) rearNode = previous;
            delete toDelete;
            --count;
        } else {
            previous = current;
            current = current->next;
        }
    }
}

// Time: O(n).
vector<QueueEntry> PatientQueue::toVector() const {
    vector<QueueEntry> items;
    items.reserve(count);
    QNode* current = frontNode;
    while (current != nullptr) {
        items.push_back(current->data);
        current = current->next;
    }
    return items;
}

// Time: O(n).
void PatientQueue::clear() {
    while (frontNode != nullptr) {
        QNode* nextNode = frontNode->next;
        delete frontNode;
        frontNode = nextNode;
    }
    rearNode = nullptr;
    count = 0;
}
