// Custom Hash Table using separate chaining for fast patient lookup by ID.
#include "HashTable.hpp"
#include <algorithm>

using namespace std;

static bool comparePatientsById(const Patient& first, const Patient& second) {
    return first.patientId < second.patientId;
}

HashTable::HashTable(size_t size) : buckets(size, nullptr), capacity(size) {}

HashTable::~HashTable() {
    clear();
}

// Polynomial rolling hash; Time: O(length of key).
size_t HashTable::hashKey(const string& key) const {
    size_t hashValue = 0;
    for (char ch : key) {
        hashValue = (hashValue * 31 + static_cast<unsigned char>(ch)) % capacity;
    }
    return hashValue;
}

// Average O(1), Worst O(n) if all IDs collide into one bucket.
bool HashTable::insert(const Patient& patient) {
    if (search(patient.patientId) != nullptr) return false;
    size_t index = hashKey(patient.patientId);
    HashNode* newNode = new HashNode(patient);
    newNode->next = buckets[index];
    buckets[index] = newNode;
    ++count;
    return true;
}

// Average O(1), Worst O(n).
Patient* HashTable::search(const string& id) {
    size_t index = hashKey(id);
    HashNode* current = buckets[index];
    while (current != nullptr) {
        if (current->data.patientId == id) return &current->data;
        current = current->next;
    }
    return nullptr;
}

// Average O(1), Worst O(n).
bool HashTable::update(const Patient& patient) {
    Patient* existing = search(patient.patientId);
    if (existing == nullptr) return false;
    *existing = patient;
    return true;
}

// Average O(1), Worst O(n).
bool HashTable::remove(const string& id) {
    size_t index = hashKey(id);
    HashNode* current = buckets[index];
    HashNode* previous = nullptr;
    while (current != nullptr) {
        if (current->data.patientId == id) {
            if (previous != nullptr) previous->next = current->next;
            else buckets[index] = current->next;
            delete current;
            --count;
            return true;
        }
        previous = current;
        current = current->next;
    }
    return false;
}

// Returns all patients sorted by ID for the UI/CLI directory.
vector<Patient> HashTable::getAll() const {
    vector<Patient> allPatients;
    allPatients.reserve(count);
    for (HashNode* head : buckets) {
        HashNode* current = head;
        while (current != nullptr) {
            allPatients.push_back(current->data);
            current = current->next;
        }
    }
    sort(allPatients.begin(), allPatients.end(), comparePatientsById);
    return allPatients;
}

// Frees all nodes and resets bucket pointers without changing bucket count.
void HashTable::clear() {
    for (size_t i = 0; i < buckets.size(); ++i) {
        HashNode* current = buckets[i];
        while (current != nullptr) {
            HashNode* nextNode = current->next;
            delete current;
            current = nextNode;
        }
        buckets[i] = nullptr;
    }
    count = 0;
}
