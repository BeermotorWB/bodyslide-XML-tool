#include "SelfTest.h"

#include "BodyModel.h"
#include "Duplicates.h"
#include "PresetFile.h"
#include "PresetScan.h"
#include "Rename.h"
#include "Settings.h"
#include "Sorter.h"
#include "tinyxml2.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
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

bool RunAdjustTest(const std::string& reportPath) {
	std::ostringstream report;
	bool pass = true;
	auto check = [&](bool ok, const char* label) {
		report << (ok ? "PASS " : "FAIL ") << label << '\n';
		if (!ok) pass = false;
	};
	BodyModel model;
	const std::map<std::string, float> low = {{"paired", 0.2f}, {"low-only", 0.3f}};
	const std::map<std::string, float> high = {{"paired", 0.8f}, {"high-only", 0.9f}};
	const auto at75 = model.ValuesAtWeight(low, high, 75.0f, true);
	const auto atNegative = model.ValuesAtWeight(low, high, -100.0f, false);
	const auto at200 = model.ValuesAtWeight(low, high, 200.0f, true);
	check(std::fabs(at75.at("paired") - 0.65f) < 0.00001f, "interpolate at 75 percent");
	check(std::fabs(atNegative.at("paired") + 0.4f) < 0.00001f && std::fabs(at200.at("paired") - 1.4f) < 0.00001f, "extrapolate beyond endpoints");
	check(atNegative.at("low-only") == 0.3f && !atNegative.count("high-only") && at75.at("high-only") == 0.9f && !at75.count("low-only"), "preserve incomplete unknown sliders");
	const auto reversedLow = model.ValuesAtWeight(low, high, 100.0f, false);
	const auto reversedHigh = model.ValuesAtWeight(low, high, 0.0f, true);
	check(reversedLow.at("paired") == high.at("paired") && reversedHigh.at("paired") == low.at("paired"), "reverse endpoints");
	const std::string data = "\xEF\xBB\xBF<SliderPresets>\r\n<Preset name=\"first\"><SetSlider name=\"paired\" size=\"small\" value=\"20\"/><SetSlider name=\"paired\" size=\"big\" value=\"80\"/></Preset>\r\n<Preset name=\"second\"><SetSlider name=\"other\" size=\"both\" value=\"42\"/></Preset>\r\n</SliderPresets>\r\n";
	std::string output, error;
	check(DataWithSliderValues(data, 0, {{"paired", 0.2f}}, {{"paired", 0.8f}}, output, error) && output == data, "unchanged values preserve bytes");
	error.clear();
	check(DataWithSliderValues(data, 0, {{"paired", 0.2f}}, {{"paired", 0.65f}}, output, error), "write adjusted value");
	check(output.rfind("\xEF\xBB\xBF", 0) == 0 && output.find("<Preset name=\"second\"><SetSlider name=\"other\" size=\"both\" value=\"42\"/></Preset>") != std::string::npos, "preserve BOM and other preset bytes");
	tinyxml2::XMLDocument doc;
	float lastBig = -1.0f;
	if (doc.Parse(output.data(), output.size()) == tinyxml2::XML_SUCCESS) {
		const auto* root = doc.FirstChildElement("SliderPresets");
		const auto* preset = root ? root->FirstChildElement("Preset") : nullptr;
		for (const auto* slider = preset ? preset->FirstChildElement("SetSlider") : nullptr; slider; slider = slider->NextSiblingElement("SetSlider"))
			if (slider->Attribute("name", "paired") && slider->Attribute("size", "big")) lastBig = slider->FloatAttribute("value");
	}
	check(std::fabs(lastBig - 65.0f) < 0.001f, "written value uses BodySlide's last-entry rule");
	std::ofstream out(std::filesystem::u8path(reportPath), std::ios::binary);
	if (!out) return false;
	out << (pass ? "PASS\n" : "FAIL\n") << report.str();
	return pass && static_cast<bool>(out);
}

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

bool RunDuplicateTest(const std::string& presetsDir, const std::string& reportPath, bool pairDetails,
					  std::optional<int> groupSlider) {
	std::ostringstream rep;
	Settings settings;
	const std::string bodySlideDir{settings.BodySlideDir().ToUTF8()};
	const BodyEntry* body = nullptr;
	const auto bodies = FindBodies(bodySlideDir);
	for (const auto& b : bodies)
		if (b.setName == "CBBE 3BBB Body Amazing")
			body = &b;
	if ((pairDetails || groupSlider) && !bodies.empty()) {
		const std::string savedBody{settings.Body().ToUTF8()};
		const auto selected = std::find_if(bodies.begin(), bodies.end(), [&savedBody](const BodyEntry& entry) {
			return entry.setName == savedBody;
		});
		if (selected != bodies.end())
			body = &*selected;
		else if (!body)
			body = &bodies.front();
	}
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
	if (pairDetails && std::count_if(rows.begin(), rows.end(), IsSortable) != 2) {
		std::ofstream(std::filesystem::u8path(reportPath), std::ios::binary)
			<< "FAIL --dupe-pair-details requires exactly two comparable CBBE presets\n";
		return false;
	}
	std::array<float, 2> pairDistances{};
	const DuplicateData data = FindDuplicates(model, rows, done, cancel, pairDetails ? &pairDistances : nullptr);
	const auto t1 = std::chrono::steady_clock::now();
	if (data.Distances(GapKind::Close).empty()) {
		std::ofstream(std::filesystem::u8path(reportPath), std::ios::binary) << "FAIL fewer than two comparable CBBE presets\n";
		return false;
	}
	if (pairDetails) {
		rep << "body: " << body->setName << " shape " << model.ShapeName() << '\n';
		rep << "mean vertex distance (game units): weight 0 " << pairDistances[0]
			<< ", weight 100 " << pairDistances[1] << ", mean of both " << (pairDistances[0] + pairDistances[1]) / 2.0f << '\n';
		rep << "close duplicates gap: " << data.Distances(GapKind::Close).front() << "%, look-alikes gap: "
			<< data.Distances(GapKind::LookAlike).front() << "%\n";
		const Thresholds thresholds = settings.SortThresholds();
		for (size_t index : data.rows) {
			const PresetRow& row = rows[index];
			const BodyFeatures features = MeasurePreset(model, row.small, row.big);
			const std::string category = Categorize(features, thresholds);
			const std::string trait = ShapeTrait(features, thresholds);
			rep << row.presetName.ToUTF8().data() << " (" << row.fileName.ToUTF8().data() << "): " << category;
			if (trait != "Natural" && trait != category)
				rep << ", shape trait " << trait;
			rep << ", average muscle score " << features.muscle << '\n';
			const Girths girths[] = {features.w0, features.w100};
			const double muscle[] = {model.MuscleScore(row.small, false), model.MuscleScore(row.big, true)};
			for (size_t weight = 0; weight < 2; ++weight) {
				const Girths& g = girths[weight];
				rep << "  weight " << weight * 100 << ": bust " << g.bust << ", waist " << g.waist
					<< ", hips " << g.hips << ", thigh " << g.thigh << ", arm " << g.arm
					<< ", muscle score " << muscle[weight] << '\n';
			}
		}
	}
	rep << "compared " << data.rows.size() << " presets, " << data.Distances(GapKind::Close).size() << " pairs in "
		<< std::chrono::duration<double>(t1 - t0).count() << " s\n";
	for (const GapKind kind : {GapKind::Close, GapKind::LookAlike}) {
		rep << "== " << (kind == GapKind::Close ? "Close duplicates" : "Look-alikes") << ", slider max " << data.SliderMax(kind) << "%\n";
		std::vector<float> sorted = data.Distances(kind);
		std::sort(sorted.begin(), sorted.end());
		for (double q : {0.0, 0.001, 0.01, 0.02, 0.1, 0.5, 1.0})
			rep << "  pair gap percentile " << q * 100 << "%: " << sorted[std::min(sorted.size() - 1, size_t(q * sorted.size()))] << "%\n";
		for (int pct : {0, 5, 10, 25, 50, 100}) {
			const auto groups = GroupDuplicates(data, kind, data.SliderMax(kind) * pct / 100.0f);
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
		if (groupSlider) {
			const float threshold = data.SliderMax(kind) * *groupSlider / 100.0f;
			const auto groups = GroupDuplicates(data, kind, threshold);
			rep << "Groups at slider " << *groupSlider << "% (gap up to " << threshold << "%): " << groups.size() << '\n';
			for (size_t g = 0; g < groups.size(); ++g) {
				rep << "  Group " << g + 1 << '\n';
				for (size_t member : groups[g]) {
					const PresetRow& row = rows[data.rows[member]];
					rep << "    " << std::quoted(std::string{row.presetName.ToUTF8()}) << " in "
						<< std::quoted(std::string{row.fileName.ToUTF8()}) << '\n';
				}
			}
		}
	}
	std::ofstream out(std::filesystem::u8path(reportPath), std::ios::binary);
	out << "DONE\n" << rep.str();
	return static_cast<bool>(out);
}
