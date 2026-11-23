#include "SelfTest.h"

#include "BodyModel.h"
#include "Duplicates.h"
#include "PresetScan.h"
#include "Rename.h"
#include "Settings.h"
#include "Sorter.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace {

// RFC 4180 CSV row (quoted fields, doubled quotes).
std::vector<std::string> SplitCsv(const std::string& line) {
	std::vector<std::string> out;
	std::string cur;
	bool quoted = false;
	for (size_t i = 0; i < line.size(); i++) {
		const char c = line[i];
		if (quoted) {
			if (c == '"' && i + 1 < line.size() && line[i + 1] == '"')
				cur += '"', i++;
			else if (c == '"')
				quoted = false;
			else
				cur += c;
		}
		else if (c == '"')
			quoted = true;
		else if (c == ',')
			out.push_back(cur), cur.clear();
		else if (c != '\r')
			cur += c;
	}
	out.push_back(cur);
	return out;
}

struct Expected {
	std::string category;
	double girth[5];
};

// Keyed by original file name; the old app sorted the first preset of each file.
std::map<std::string, Expected> ReadExpected(const std::string& path, std::string& error) {
	std::map<std::string, Expected> out;
	std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
	if (!in) {
		error = "cannot open " + path;
		return out;
	}
	std::string line;
	std::getline(in, line);
	if (line.rfind("\xEF\xBB\xBF", 0) == 0)
		line.erase(0, 3);
	const auto header = SplitCsv(line);
	std::map<std::string, size_t> col;
	for (size_t i = 0; i < header.size(); i++)
		col[header[i]] = i;
	for (const char* need : {"original_file", "category", "bust", "waist", "hips", "thigh", "arm"})
		if (!col.count(need)) {
			error = std::string("expected CSV has no column ") + need;
			return out;
		}
	while (std::getline(in, line)) {
		if (line.empty() || line == "\r")
			continue;
		const auto f = SplitCsv(line);
		Expected e{f[col["category"]],
				   {std::stod(f[col["bust"]]), std::stod(f[col["waist"]]), std::stod(f[col["hips"]]),
					std::stod(f[col["thigh"]]), std::stod(f[col["arm"]])}};
		out[f[col["original_file"]]] = e;
	}
	return out;
}

} // namespace

bool RunSelfTest(const std::string& presetsDir, const std::string& expectedCsv, const std::string& reportPath) {
	std::ostringstream rep;
	bool pass = true;
	auto finish = [&]() {
		std::ofstream out(std::filesystem::u8path(reportPath), std::ios::binary);
		out << (pass ? "PASS\n" : "FAIL\n") << rep.str();
		return pass;
	};

	Settings settings;
	const std::string bodySlideDir{settings.BodySlideDir().ToUTF8()};
	const BodyEntry* body = nullptr;
	const auto bodies = FindBodies(bodySlideDir);
	for (const auto& b : bodies)
		if (b.setName == "CBBE 3BBB Body Amazing")
			body = &b;
	if (!body) {
		pass = false;
		rep << "body: CBBE 3BBB Body Amazing not found under " << bodySlideDir << "\n";
		return finish();
	}

	std::string error;
	BodyModel model;
	const auto t0 = std::chrono::steady_clock::now();
	if (!model.Load(bodySlideDir, *body, error)) {
		pass = false;
		rep << "model: " << error << "\n";
		return finish();
	}
	const auto expected = ReadExpected(expectedCsv, error);
	if (!error.empty()) {
		pass = false;
		rep << "expected: " << error << "\n";
		return finish();
	}

	const auto rows = ScanFolder(wxString::FromUTF8(presetsDir));
	const auto t1 = std::chrono::steady_clock::now();
	std::atomic<size_t> done{0};
	std::atomic<bool> cancel{false};
	const auto results = SortRows(model, rows, done, cancel);
	const auto t2 = std::chrono::steady_clock::now();

	const double tol = 0.11; // expected girths are rounded to 0.1
	const char* names[5] = {"bust", "waist", "hips", "thigh", "arm"};
	int matched = 0, catMismatch = 0, girthMismatch = 0, notSorted = 0, skipped = 0;
	double maxDiff[5] = {0, 0, 0, 0, 0};
	std::map<std::string, bool> firstOfFile;
	for (size_t i = 0; i < rows.size(); i++) {
		const std::string file{rows[i].fileName.ToUTF8()};
		if (firstOfFile.count(file))
			continue; // Only the first preset of a file is in the expected list
		firstOfFile[file] = true;

		auto it = expected.find(file);
		if (it == expected.end())
			continue;
		const auto& r = results[i];
		if (rows[i].status == PresetStatus::OK && rows[i].bodyType != BodyType::CBBE) {
			skipped++; // Not CBBE: left unsorted by design (SPEC.md "2. Body type")
			rep << "SKIPPED   " << file << "  (body " << BodyTypeLabel(rows[i].bodyType) << ", set \""
				<< rows[i].setName.ToUTF8().data() << "\")\n";
			continue;
		}
		if (!r.measured) {
			notSorted++;
			rep << "NOT SORTED  " << file << "  (status " << StatusLabel(rows[i].status) << ", body "
				<< BodyTypeLabel(rows[i].bodyType) << ")\n";
			continue;
		}
		const double got[5] = {r.features.bust, r.features.waist, r.features.hips, r.features.thigh, r.features.arm};
		bool girthOk = true;
		for (int k = 0; k < 5; k++) {
			const double d = std::fabs(got[k] - it->second.girth[k]);
			maxDiff[k] = std::max(maxDiff[k], d);
			if (d > tol)
				girthOk = false;
		}
		if (r.category != it->second.category) {
			catMismatch++;
			rep << "CATEGORY  " << file << "  expected " << it->second.category << ", got " << r.category << "\n";
		}
		if (!girthOk) {
			girthMismatch++;
			rep << "GIRTH     " << file;
			for (int k = 0; k < 5; k++)
				rep << "  " << names[k] << " " << it->second.girth[k] << "/" << got[k];
			rep << "\n";
		}
		if (r.category == it->second.category && girthOk)
			matched++;
	}
	int missing = 0;
	for (const auto& [file, e] : expected)
		if (!firstOfFile.count(file)) {
			missing++;
			rep << "MISSING   " << file << "\n";
		}

	pass = catMismatch == 0 && girthMismatch == 0 && notSorted == 0 && missing == 0 &&
		   matched + skipped == static_cast<int>(expected.size());
	std::ostringstream head;
	head << "body: " << body->setName << " shape " << model.ShapeName() << "\n";
	head << "expected " << expected.size() << ", matched " << matched << ", skipped (not CBBE) " << skipped
		 << ", category mismatches " << catMismatch << ", girth mismatches " << girthMismatch << ", not sorted "
		 << notSorted << "\n";
	if (missing > 0)
		head << "expected files not found in folder: " << missing << "\n";
	head << "max girth diff:";
	for (int k = 0; k < 5; k++)
		head << " " << names[k] << " " << maxDiff[k];
	head << "\n";
	head << "load " << std::chrono::duration<double>(t1 - t0).count() << " s, sort "
		 << std::chrono::duration<double>(t2 - t1).count() << " s\n";
	const std::string details = rep.str();
	rep.str("");
	rep << head.str() << details;
	return finish();
}

bool RunRenameTest(const std::string& presetsDir, const std::string& project, const std::string& logPath,
				   const std::string& reportPath) {
	std::ostringstream rep;
	auto finish = [&](bool ok) {
		std::ofstream out(std::filesystem::u8path(reportPath), std::ios::binary);
		out << (ok ? "DONE\n" : "FAIL\n") << rep.str();
		return ok;
	};

	Settings settings;
	const std::string bodySlideDir{settings.BodySlideDir().ToUTF8()};
	const BodyEntry* body = nullptr;
	const auto bodies = FindBodies(bodySlideDir);
	for (const auto& b : bodies)
		if (b.setName == "CBBE 3BBB Body Amazing")
			body = &b;
	std::string error;
	BodyModel model;
	if (!body || !model.Load(bodySlideDir, *body, error)) {
		rep << "body: " << error << "\n";
		return finish(false);
	}

	const wxString folder = wxString::FromUTF8(presetsDir);
	auto rows = ScanFolder(folder, std::filesystem::u8path(logPath).wstring());
	std::atomic<size_t> done{0};
	std::atomic<bool> cancel{false};
	const auto results = SortRows(model, rows, done, cancel);
	for (size_t i = 0; i < rows.size(); i++)
		if (results[i].measured)
			rows[i].category = rows[i].sorterCategory = results[i].category;

	rep << "== scan\n";
	for (const auto& r : rows)
		rep << StatusLabel(r.status) << " | " << r.fileName.ToUTF8().data() << " | " << r.presetName.ToUTF8().data() << " | "
			<< BodyTypeLabel(r.bodyType) << " | " << r.category.ToUTF8().data() << " | " << r.details.ToUTF8().data() << "\n";

	const RenamePlan plan = PlanRename(folder, rows, wxString::FromUTF8(project));
	rep << "== plan: " << plan.filesToChange << " files, " << plan.items.size() << " items\n";
	for (const auto& p : plan.problems)
		rep << "PROBLEM " << p.ToUTF8().data() << "\n";
	for (const auto& it : plan.items)
		rep << RenameActionLabel(it.action) << " | " << it.oldFile.ToUTF8().data() << " | " << it.presetName.ToUTF8().data()
			<< " | " << it.newFile.ToUTF8().data() << "\n";
	if (!plan.problems.empty())
		return finish(false);

	const RenameOutcome outcome = ApplyRename(folder, plan, rows, std::filesystem::u8path(logPath).wstring());
	rep << "== outcome: written " << outcome.filesWritten << ", recycled " << outcome.filesRecycled << ", errors "
		<< outcome.errors.size() << "\n";
	for (const auto& e : outcome.errors)
		rep << "ERROR " << e.ToUTF8().data() << "\n";

	rep << "== rescan\n";
	for (const auto& r : ScanFolder(folder))
		rep << StatusLabel(r.status) << " | " << r.fileName.ToUTF8().data() << " | " << r.presetName.ToUTF8().data() << "\n";
	return finish(outcome.errors.empty());
}

bool RunDuplicateTest(const std::string& presetsDir, const std::string& reportPath) {
	std::ostringstream rep;
	Settings settings;
	const std::string bodySlideDir{settings.BodySlideDir().ToUTF8()};
	const BodyEntry* body = nullptr;
	const auto bodies = FindBodies(bodySlideDir);
	for (const auto& b : bodies)
		if (b.setName == "CBBE 3BBB Body Amazing")
			body = &b;
	std::string error;
	BodyModel model;
	if (!body || !model.Load(bodySlideDir, *body, error)) {
		std::ofstream(std::filesystem::u8path(reportPath), std::ios::binary) << "FAIL body: " << error << "\n";
		return false;
	}
	const auto rows = ScanFolder(wxString::FromUTF8(presetsDir));
	std::atomic<size_t> done{0};
	std::atomic<bool> cancel{false};
	const auto t0 = std::chrono::steady_clock::now();
	const DuplicateData data = FindDuplicates(model, rows, done, cancel);
	const auto t1 = std::chrono::steady_clock::now();
	rep << "compared " << data.rows.size() << " presets, " << data.dist.size() << " pairs in "
		<< std::chrono::duration<double>(t1 - t0).count() << " s, slider max " << data.sliderMax << "\n";
	std::vector<float> sorted = data.dist;
	std::sort(sorted.begin(), sorted.end());
	for (double q : {0.0, 0.001, 0.01, 0.02, 0.1, 0.5, 1.0})
		rep << "  pair distance at " << q * 100 << "%: " << sorted[std::min(sorted.size() - 1, size_t(q * sorted.size()))] << "\n";
	for (int pct : {0, 5, 10, 25, 50, 100}) {
		const auto groups = GroupDuplicates(data, data.sliderMax * pct / 100.0f);
		size_t members = 0, biggest = 0;
		for (const auto& g : groups)
			members += g.size(), biggest = std::max(biggest, g.size());
		rep << "slider " << pct << "%: " << groups.size() << " groups, " << members << " presets, biggest " << biggest << "\n";
		if (pct == 10)
			for (size_t g = 0; g < std::min<size_t>(groups.size(), 8); g++) {
				rep << "    group " << g + 1 << ":";
				for (size_t m : groups[g])
					rep << " [" << rows[data.rows[m]].presetName.ToUTF8().data() << "]";
				rep << "\n";
			}
	}
	std::ofstream(std::filesystem::u8path(reportPath), std::ios::binary) << "DONE\n" << rep.str();
	return true;
}
