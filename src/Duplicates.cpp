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

// Both scores of a pair at one weight, by GapKind. For look-alikes the largest girth gap is capped at
// the next largest so a local change does not dominate.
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
	return {100.0 * total / (count + 1), 100.0 * capped / (count + 1)};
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
							 const std::atomic<bool>& cancel, std::array<float, 2>* pairDistances) {
	DuplicateData data;
	for (size_t i = 0; i < rows.size(); i++)
		if (IsSortable(rows[i]))
			data.rows.push_back(i);
	const size_t n = data.rows.size();
	if (n < 2)
		return data;

	// Sampled vertices of every body, weight 0 then weight 100, as one flat array per preset.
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
	const size_t perBody = samples.size() * 2;

	std::vector<std::vector<float>> bodies(n);
	std::vector<std::array<Girths, 2>> girths(n);
	RunOnAllCores(n, [&](size_t i) {
		if (cancel)
			return;
		const PresetRow& row = rows[data.rows[i]];
		std::vector<float>& out = bodies[i];
		out.reserve(perBody * 3);
		for (int w = 0; w < 2; w++) {
			const auto verts = model.Build(w == 0 ? row.small : row.big, w == 1);
			girths[i][w] = MeasureBody(verts, model.Triangles());
			for (size_t v : samples) {
				out.push_back(verts[v].x);
				out.push_back(verts[v].y);
				out.push_back(verts[v].z);
			}
		}
		++done;
	});
	if (cancel)
		return data;

	// A pair must be similar at both weights, so use the larger endpoint gap.
	for (auto& dist : data.dist)
		dist.assign(n * (n - 1) / 2, 0.0f);
	RunOnAllCores(n, [&](size_t i) {
		if (cancel)
			return;
		const float* a = bodies[i].data();
		for (size_t j = i + 1; j < n; j++) {
			const float* b = bodies[j].data();
			std::array<double, 2> meanVertices{};
			std::array<double, kGapKinds> gaps{};
			for (size_t weight = 0; weight < 2; ++weight) {
				double sum = 0.0;
				const size_t begin = weight * samples.size();
				const size_t end = begin + samples.size();
				for (size_t k = begin; k < end; ++k) {
					const float dx = a[3 * k] - b[3 * k];
					const float dy = a[3 * k + 1] - b[3 * k + 1];
					const float dz = a[3 * k + 2] - b[3 * k + 2];
					sum += std::sqrt(dx * dx + dy * dy + dz * dz);
				}
				meanVertices[weight] = sum / samples.size();
				const auto atWeight = BodyGaps(girths[i][weight], girths[j][weight], meanVertices[weight] / bodyHeight);
				for (size_t kind = 0; kind < kGapKinds; ++kind)
					gaps[kind] = std::max(gaps[kind], atWeight[kind]);
			}
			for (size_t kind = 0; kind < kGapKinds; ++kind)
				data.dist[kind][data.Index(i, j)] = static_cast<float>(gaps[kind]);
			if (pairDistances && n == 2)
				*pairDistances = {static_cast<float>(meanVertices[0]), static_cast<float>(meanVertices[1])};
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
