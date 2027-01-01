#pragma once

#include "PresetScan.h"

#include <array>
#include <atomic>
#include <vector>

class BodyModel;

// Duplicate and near-identical presets (SPEC.md "6. Duplicates"): every sorted CBBE preset is built
// on the measured shape. The score uses relative girth differences and mesh displacement,
// taking the larger of the two weight scores. Gaps are percentages.
struct DuplicateData {
	std::vector<size_t> rows;	// Row index of each compared preset
	std::vector<float> dist;	// Condensed pair distances: pair (i < j) at Index(i, j)
	float sliderMax = 1.0f;		// Distance at the far right of the how-close slider

	size_t Index(size_t i, size_t j) const { return i * rows.size() - i * (i + 1) / 2 + (j - i - 1); }
	float Distance(size_t i, size_t j) const {
		if (i == j)
			return 0.0f;
		return i < j ? dist[Index(i, j)] : dist[Index(j, i)];
	}
};

// Compares every pair, on all cores. `done` counts finished presets (out of rows.size()).
DuplicateData FindDuplicates(const BodyModel& model, const std::vector<PresetRow>& rows, std::atomic<size_t>& done,
							 const std::atomic<bool>& cancel, std::array<float, 2>* pairDistances = nullptr);

// Groups of presets that are all within `maxDistance` of each other (closest pairs first; no chaining). Groups of 2 or more, in file order of their first preset; members are indices into
// DuplicateData::rows, in file order.
std::vector<std::vector<size_t>> GroupDuplicates(const DuplicateData& data, float maxDistance);
