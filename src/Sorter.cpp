#include "Sorter.h"

#include <algorithm>
#include <thread>

bool IsSortable(const PresetRow& row) {
	return row.status == PresetStatus::OK && row.bodyType == BodyType::CBBE;
}

std::vector<SortResult> SortRows(const BodyModel& model, const std::vector<PresetRow>& rows, std::atomic<size_t>& done,
								 const std::atomic<bool>& cancel, const Thresholds& thresholds) {
	std::vector<size_t> which;
	for (size_t i = 0; i < rows.size(); i++)
		if (IsSortable(rows[i]))
			which.push_back(i);

	std::vector<SortResult> results(rows.size());
	std::atomic<size_t> next{0};
	auto work = [&]() {
		for (size_t i = next++; i < which.size() && !cancel; i = next++) {
			const PresetRow& row = rows[which[i]];
			SortResult& r = results[which[i]];
			r.features = MeasurePreset(model, row.small, row.big);
			r.category = Categorize(r.features, thresholds);
			r.measured = true;
			++done;
		}
	};
	const unsigned n = std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), static_cast<unsigned>(which.size())));
	std::vector<std::thread> pool;
	for (unsigned k = 1; k < n; k++)
		pool.emplace_back(work);
	work();
	for (auto& th : pool)
		th.join();
	return results;
}
