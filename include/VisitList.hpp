#ifndef VISIT_LIST_HPP
#define VISIT_LIST_HPP

// Custom Singly Linked List preserving chronological visit history.
#include "Models.hpp"
#include <string>
#include <vector>

struct VisitNode {
    Visit data;
    VisitNode* next = nullptr;
    explicit VisitNode(const Visit& visit) : data(visit) {}
};

class VisitList {
private:
    VisitNode* head = nullptr;
    VisitNode* tail = nullptr;

public:
    VisitList() = default;
    ~VisitList();

    // Disable copying to avoid double-free of raw linked-list pointers.
    VisitList(const VisitList&) = delete;
    VisitList& operator=(const VisitList&) = delete;

    void append(const Visit& visit);                                          // O(1)
    std::vector<Visit> getByPatient(const std::string& patientId) const;      // O(n)
    bool updateDiagnosis(int visitId, const std::string& diagnosis);          // O(n)
    bool updateTypeAndPriority(int visitId, const std::string& visitType,
                               int priorityLevel);                            // O(n)
    void removeByPatient(const std::string& patientId);                       // O(n)
    void clear();                                                             // O(n)
};

#endif
