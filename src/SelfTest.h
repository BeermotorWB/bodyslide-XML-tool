#pragma once

#include <string>

// Testing Set A (SPEC.md "Testing"): sorts a preset folder on the body from the ini's game
// (CBBE 3BBB Body Amazing) and compares with the expected categories and girths.
// Writes a report starting with PASS or FAIL. Returns true on PASS.
bool RunSelfTest(const std::string& presetsDir, const std::string& expectedCsv, const std::string& reportPath);
