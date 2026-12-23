// Custom Singly Linked List storing patient visits in chronological order.
#include "VisitList.hpp"

using namespace std;

VisitList::~VisitList() {
    clear();
}

// Time: O(1) using the tail pointer.
void VisitList::append(const Visit& visit) {
    VisitNode* newNode = new VisitNode(visit);
    if (tail == nullptr) {
        head = tail = newNode;
    } else {
        tail->next = newNode;
        tail = newNode;
    }
}

// Time: O(n) linear scan across stored visits (simple single-list design).
vector<Visit> VisitList::getByPatient(const string& patientId) const {
    vector<Visit> matches;
    VisitNode* current = head;
    while (current != nullptr) {
        if (current->data.patientId == patientId) {
            matches.push_back(current->data);
        }
        current = current->next;
    }
    return matches;
}

// Time: O(n).
bool VisitList::updateDiagnosis(int visitId, const string& diagnosis) {
    VisitNode* current = head;
    while (current != nullptr) {
        if (current->data.visitId == visitId) {
            current->data.diagnosis = diagnosis;
            return true;
        }
        current = current->next;
    }
    return false;
}

// Time: O(n). Keeps visit history consistent when a queued entry is escalated.
bool VisitList::updateTypeAndPriority(int visitId, const string& visitType, int priorityLevel) {
    VisitNode* current = head;
    while (current != nullptr) {
        if (current->data.visitId == visitId) {
            current->data.visitType = visitType;
            current->data.priorityLevel = priorityLevel;
            return true;
        }
        current = current->next;
    }
    return false;
}

// Time: O(n). Deletes all visit nodes belonging to the given patient.
void VisitList::removeByPatient(const string& patientId) {
    VisitNode* current = head;
    VisitNode* previous = nullptr;
    while (current != nullptr) {
        if (current->data.patientId == patientId) {
            VisitNode* toDelete = current;
            if (previous != nullptr) {
                previous->next = current->next;
                current = previous->next;
            } else {
                head = current->next;
                current = head;
            }
            if (toDelete == tail) tail = previous;
            delete toDelete;
        } else {
            previous = current;
            current = current->next;
        }
    }
}

// Time: O(n).
void VisitList::clear() {
    while (head != nullptr) {
        VisitNode* nextNode = head->next;
        delete head;
        head = nextNode;
    }
    tail = nullptr;
}
