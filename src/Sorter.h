#pragma once

#include "Classify.h"
#include "PresetScan.h"

#include <atomic>
#include <string>
#include <vector>

class BodyModel;

// Only OK rows with a CBBE body are sorted (SPEC.md "2. Body type").
bool IsSortable(const PresetRow& row);

struct SortResult {
	bool measured = false;
	BodyFeatures features;
	std::string category;
};

// Measures and categorizes every sortable row, on all cores. One result per row.
// `done` counts finished rows; setting `cancel` stops early (results then incomplete).
std::vector<SortResult> SortRows(const BodyModel& model, const std::vector<PresetRow>& rows, std::atomic<size_t>& done,
								 const std::atomic<bool>& cancel, const Thresholds& thresholds = Thresholds());
