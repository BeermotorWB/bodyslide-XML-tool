#include "Duplicates.h"

#include "BodyModel.h"
#include "Sorter.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <thread>

namespace {

// About this many vertices per body are compared; enough to tell bodies apart, cheap enough for every pair.
const size_t kSampleVerts = 3000;

// Both scores of a pair, by GapKind. Close: the largest single difference. Look-alikes: the average, with
// the largest girth gap capped at the next largest so a local change does not dominate.
std::array<double, kGapKinds> BodyGaps(const Girths& a, const Girths& b, double meshGap) {
	const std::array left = {a.bust, a.waist, a.hips, a.thigh, a.arm};
	const std::array right = {b.bust, b.waist, b.hips, b.thigh, b.arm};
	double total = meshGap, largest = 0.0, second = 0.0;
	size_t count = 0;
	for (size_t i = 0; i < left.size(); ++i) {
		if (left[i] <= 0.0 || right[i] <= 0.0)
			continue;
		const double gap = std::abs(left[i] - right[i]) / std::max(left[i], right[i]);
		if (gap > largest) {
			second = largest;
			largest = gap;
		}
		else
			second = std::max(second, gap);
		total += gap;
		++count;
	}
	const double capped = count >= 2 ? total - (largest - second) : total;
	return {100.0 * std::max(largest, meshGap), 100.0 * capped / (count + 1)};
}

template<typename Work>
void RunOnAllCores(size_t count, Work work) {
	std::atomic<size_t> next{0};
	auto run = [&]() {
		for (size_t i = next++; i < count; i = next++)
			work(i);
	};
	const unsigned n = std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), static_cast<unsigned>(count)));
	std::vector<std::thread> pool;
	for (unsigned k = 1; k < n; k++)
		pool.emplace_back(run);
	run();
	for (auto& t : pool)
		t.join();
}

} // namespace

DuplicateData FindDuplicates(const BodyModel& model, const std::vector<PresetRow>& rows, std::atomic<size_t>& done,
							 const std::atomic<bool>& cancel, float* pairDistance) {
	DuplicateData data;
	for (size_t i = 0; i < rows.size(); i++)
		if (IsSortable(rows[i]))
			data.rows.push_back(i);
	const size_t n = data.rows.size();
	if (n < 2)
		return data;

	// Sampled vertices of every weight 100 body, as one flat array per preset.
	if (model.Shapes().empty())
		return {};
	const auto reference = model.Build({}, false);
	if (reference.empty())
		return {};
	const auto [bottom, top] = std::minmax_element(reference.begin(), reference.end(),
		[](const auto& a, const auto& b) { return a.z < b.z; });
	const double bodyHeight = top->z - bottom->z;
	if (bodyHeight <= 0.0)
		return {};
	const size_t vertCount = reference.size();
	const size_t stride = std::max<size_t>(1, vertCount / kSampleVerts);
	std::vector<size_t> samples;
	for (size_t v = 0; v < vertCount; v += stride)
		samples.push_back(v);

	std::vector<std::vector<float>> bodies(n);
	std::vector<Girths> girths(n);
	RunOnAllCores(n, [&](size_t i) {
		if (cancel)
			return;
		const PresetRow& row = rows[data.rows[i]];
		std::vector<float>& out = bodies[i];
		out.reserve(samples.size() * 3);
		const auto verts = model.Build(row.big, true);
		girths[i] = MeasureBody(verts, model.Triangles());
		for (size_t v : samples) {
			out.push_back(verts[v].x);
			out.push_back(verts[v].y);
			out.push_back(verts[v].z);
		}
		++done;
	});
	if (cancel)
		return data;

	// Weight 100 only: many authors leave weight 0 at zeroed sliders, so it says little about a preset.
	for (auto& dist : data.dist)
		dist.assign(n * (n - 1) / 2, 0.0f);
	RunOnAllCores(n, [&](size_t i) {
		if (cancel)
			return;
		const float* a = bodies[i].data();
		for (size_t j = i + 1; j < n; j++) {
			const float* b = bodies[j].data();
			double sum = 0.0;
			for (size_t k = 0; k < samples.size(); ++k) {
				const float dx = a[3 * k] - b[3 * k];
				const float dy = a[3 * k + 1] - b[3 * k + 1];
				const float dz = a[3 * k + 2] - b[3 * k + 2];
				sum += std::sqrt(dx * dx + dy * dy + dz * dz);
			}
			const double meanDistance = sum / samples.size();
			const auto gaps = BodyGaps(girths[i], girths[j], meanDistance / bodyHeight);
			for (size_t kind = 0; kind < kGapKinds; ++kind)
				data.dist[kind][data.Index(i, j)] = static_cast<float>(gaps[kind]);
			if (pairDistance && n == 2)
				*pairDistance = static_cast<float>(meanDistance);
		}
	});

	// The slider spans the closest 2% of all pairs: near-identical at the left, loosest at the right.
	for (size_t kind = 0; kind < kGapKinds; ++kind) {
		std::vector<float> sorted = data.dist[kind];
		const size_t at = std::min(sorted.size() - 1, sorted.size() / 50);
		std::nth_element(sorted.begin(), sorted.begin() + at, sorted.end());
		data.sliderMax[kind] = std::max(sorted[at], 0.01f);
	}
	return data;
}

// Closest pairs first; two groups join only when every member of one is within `maxDistance` of
// every member of the other, so a group never drifts through a chain of look-alikes.
std::vector<std::vector<size_t>> GroupDuplicates(const DuplicateData& data, GapKind kind, float maxDistance) {
	const size_t n = data.rows.size();
	struct Pair {
		float d;
		size_t i, j;
	};
	std::vector<Pair> pairs;
	for (size_t i = 0; i < n; i++)
		for (size_t j = i + 1; j < n; j++) {
			const float d = data.Distance(kind, i, j);
			if (d <= maxDistance)
				pairs.push_back({d, i, j});
		}
	std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.d < b.d || (a.d == b.d && (a.i < b.i || (a.i == b.i && a.j < b.j))); });

	std::vector<size_t> groupOf(n);
	std::iota(groupOf.begin(), groupOf.end(), size_t(0));
	std::vector<std::vector<size_t>> members(n);
	for (size_t i = 0; i < n; i++)
		members[i] = {i};

	for (const Pair& p : pairs) {
		const size_t a = groupOf[p.i], b = groupOf[p.j];
		if (a == b)
			continue;
		bool allClose = true;
		for (size_t x : members[a]) {
			for (size_t y : members[b])
				if (data.Distance(kind, x, y) > maxDistance) {
					allClose = false;
					break;
				}
			if (!allClose)
				break;
		}
		if (!allClose)
			continue;
		const size_t keep = std::min(a, b), gone = std::max(a, b);
		for (size_t y : members[gone])
			groupOf[y] = keep;
		members[keep].insert(members[keep].end(), members[gone].begin(), members[gone].end());
		members[gone].clear();
	}

	std::vector<std::vector<size_t>> groups;
	for (auto& m : members)
		if (m.size() >= 2) {
			std::sort(m.begin(), m.end()); // File order
			groups.push_back(std::move(m));
		}
	// In file order of each group's first preset, so a group keeps its place when it shrinks.
	std::sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a[0] < b[0]; });
	return groups;
}
