// Shared input-cleaning and validation functions for CLI and HTTP API.
#include "Validation.hpp"
#include <cctype>

using namespace std;

string trim(const string& text) {
    size_t start = 0;
    while (start < text.size() && isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    size_t end = text.size();
    while (end > start && isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(start, end - start);
}

string toUpper(string text) {
    for (char& ch : text) {
        ch = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
    }
    return text;
}

string normalizePatientId(const string& rawId) {
    return toUpper(trim(rawId));
}

bool parseIntStrict(const string& text, int& outValue) {
    if (text.empty()) return false;
    size_t index = 0;
    if (text[0] == '-') {
        if (text.size() == 1) return false;
        index = 1;
    }
    for (; index < text.size(); ++index) {
        if (!isdigit(static_cast<unsigned char>(text[index]))) return false;
    }
    try {
        outValue = stoi(text);
    } catch (...) {
        return false;
    }
    return true;
}

bool isValidPatientId(const string& id) {
    if (id.empty() || id.size() > 32) return false;
    for (char ch : id) {
        unsigned char uc = static_cast<unsigned char>(ch);
        if (!isalnum(uc) && ch != '-' && ch != '_') return false;
    }
    return true;
}

bool isValidName(const string& name) {
    if (name.empty()) return false;
    bool hasLetter = false;
    for (char ch : name) {
        unsigned char uc = static_cast<unsigned char>(ch);
        if (isalpha(uc)) {
            hasLetter = true;
        } else if (ch != ' ' && ch != '.' && ch != '-' && ch != '\'') {
            return false;
        }
    }
    return hasLetter;
}

bool isValidAge(int age) {
    return age >= 0 && age <= 130;
}

bool normalizeGender(const string& rawInput, string& outGender) {
    string code = toUpper(trim(rawInput));
    if (code == "M") {
        outGender = "Male";
        return true;
    }
    if (code == "F") {
        outGender = "Female";
        return true;
    }
    if (code == "O") {
        outGender = "Other";
        return true;
    }
    return false;
}

bool isValidStoredGender(const string& gender) {
    return gender == "Male" || gender == "Female" || gender == "Other";
}

bool isValidPhone(const string& phone) {
    if (phone.size() != 10) return false;
    for (char ch : phone) {
        if (!isdigit(static_cast<unsigned char>(ch))) return false;
    }
    return true;
}

bool isValidPriority(int priority) {
    return priority >= 1 && priority <= 5;
}
