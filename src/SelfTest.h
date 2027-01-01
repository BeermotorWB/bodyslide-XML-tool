#pragma once

#include <optional>
#include <string>

// Testing Set A (SPEC.md "Testing"): sorts a preset folder on the body from the ini's game
// (CBBE 3BBB Body Amazing) and compares with the expected categories and girths.
// Writes a report starting with PASS or FAIL. Returns true on PASS.
bool RunSelfTest(const std::string& presetsDir, const std::string& expectedCsv, const std::string& reportPath);

// Headless Open + Sort + Rename on a scratch folder (writes there: names, renames, splits,
// split originals to the Recycle Bin). Report lists the plan, the outcome and the rescan.
bool RunRenameTest(const std::string& presetsDir, const std::string& project, const std::string& logPath,
				   const std::string& reportPath);

// Headless duplicate comparison on a folder (read only): distances, group counts per slider position.
bool RunDuplicateTest(const std::string& presetsDir, const std::string& reportPath, bool pairDetails,
					  std::optional<int> groupSlider);

// Checks adjustment arithmetic and preset output using in-memory fixtures.
bool RunAdjustTest(const std::string& reportPath);
