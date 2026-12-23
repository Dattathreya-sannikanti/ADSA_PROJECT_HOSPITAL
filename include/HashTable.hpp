#ifndef HASH_TABLE_HPP
#define HASH_TABLE_HPP

// Custom Hash Table (separate chaining) for fast patient lookup by ID.
#include "Models.hpp"
#include <cstddef>
#include <string>
#include <vector>

struct HashNode {
    Patient data;
    HashNode* next = nullptr;
    explicit HashNode(const Patient& patient) : data(patient) {}
};

class HashTable {
private:
    std::vector<HashNode*> buckets;
    size_t capacity;
    size_t count = 0;

    size_t hashKey(const std::string& key) const;

public:
    explicit HashTable(size_t size = 101);
    ~HashTable();

    // Disable copying to avoid double-free of raw bucket node pointers.
    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    bool insert(const Patient& patient);          // Avg O(1), Worst O(n)
    Patient* search(const std::string& id);       // Avg O(1), Worst O(n)
    bool update(const Patient& patient);          // Avg O(1), Worst O(n)
    bool remove(const std::string& id);           // Avg O(1), Worst O(n)
    std::vector<Patient> getAll() const;          // O(buckets + n log n) sorted by ID
    void clear();                                 // O(buckets + n)
    size_t size() const { return count; }         // O(1)
};

#endif
