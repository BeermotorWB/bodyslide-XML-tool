#pragma once

#include "PresetScan.h"

#include <array>
#include <atomic>
#include <vector>

class BodyModel;

// Duplicate and near-identical presets (SPEC.md "6. Duplicates"): every sorted CBBE preset is built
// at weight 100 on the measured shape. The score uses relative girth differences and mesh displacement.
// Gaps are percentages.

// How the differences of a pair make one score. Values index the arrays in DuplicateData.
enum class GapKind {
	Close,	   // The largest single difference: one in one place keeps presets apart
	LookAlike, // The average, largest girth capped at the second largest: one local difference doesn't matter
};
constexpr size_t kGapKinds = 2;

struct DuplicateData {
	std::vector<size_t> rows; // Row index of each compared preset
	std::array<std::vector<float>, kGapKinds> dist; // By GapKind; condensed pair distances: pair (i < j) at Index(i, j)
	std::array<float, kGapKinds> sliderMax = {1.0f, 1.0f}; // By GapKind; distance at the far right of the how-close slider

	size_t Index(size_t i, size_t j) const { return i * rows.size() - i * (i + 1) / 2 + (j - i - 1); }
	const std::vector<float>& Distances(GapKind kind) const { return dist[static_cast<size_t>(kind)]; }
	float SliderMax(GapKind kind) const { return sliderMax[static_cast<size_t>(kind)]; }
	float Distance(GapKind kind, size_t i, size_t j) const {
		if (i == j)
			return 0.0f;
		return Distances(kind)[i < j ? Index(i, j) : Index(j, i)];
	}
};

// Compares every pair, on all cores. `done` counts finished presets (out of rows.size()).
DuplicateData FindDuplicates(const BodyModel& model, const std::vector<PresetRow>& rows, std::atomic<size_t>& done,
							 const std::atomic<bool>& cancel, float* pairDistance = nullptr);

// Groups of presets that are all within `maxDistance` of each other (closest pairs first; no chaining). Groups of 2 or more, in file order of their first preset; members are indices into
// DuplicateData::rows, in file order.
std::vector<std::vector<size_t>> GroupDuplicates(const DuplicateData& data, GapKind kind, float maxDistance);
