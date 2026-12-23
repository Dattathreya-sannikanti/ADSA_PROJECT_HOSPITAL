#ifndef VALIDATION_HPP
#define VALIDATION_HPP

// Shared input-cleaning and validation rules used by both CLI and HTTP server.
#include <string>

std::string trim(const std::string& text);
std::string toUpper(std::string text);
std::string normalizePatientId(const std::string& rawId);

bool parseIntStrict(const std::string& text, int& outValue);
bool isValidPatientId(const std::string& id);
bool isValidName(const std::string& name);
bool isValidAge(int age);
bool normalizeGender(const std::string& rawInput, std::string& outGender);
bool isValidStoredGender(const std::string& gender);
bool isValidPhone(const std::string& phone);
bool isValidPriority(int priority);

#endif
