#include "BodyModel.h"

#include "components/SliderSet.h"
#include "utils/PlatformUtil.h"
#include "utils/StringStuff.h"

#include <NifFile.hpp>

#include <wx/dir.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>

namespace {

const char* const kMuscleSliders[] = {"MuscleAbs",	   "MuscleArms",	   "MuscleButt",		"MuscleLegs",		 "MusclePecs",
									  "MuscleBack_v2", "MuscleMoreAbs_v2", "MuscleMoreArms_v2", "MuscleMoreLegs_v2"};

const char* const kFemaleBody = "meshes\\actors\\character\\character assets\\femalebody";

std::string Lower(std::string s) {
	for (char& c : s)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

float MorphValue(const Slider& slider, float resolvedValue) {
	return slider.invert ? 1.0f - resolvedValue : resolvedValue;
}

} // namespace

std::vector<BodyEntry> FindBodies(const std::string& bodySlideDir) {
	// Same files and order as BodySlide's outfit list (BodySlideAppOutfits.cpp); the first set with a name wins.
	wxArrayString files;
	const wxString setsDir = wxString::FromUTF8(bodySlideDir) + "/SliderSets";
	if (wxDir::Exists(setsDir)) {
		wxDir::GetAllFiles(setsDir, &files, "*.osp");
		wxDir::GetAllFiles(setsDir, &files, "*.xml");
	}

	std::vector<BodyEntry> bodies;
	std::set<std::string> seen;
	for (const wxString& file : files) {
		const std::string fileName{file.ToUTF8()};
		SliderSetFile doc;
		doc.Open(fileName);
		if (doc.fail())
			continue;

		std::vector<std::string> names;
		doc.GetSetNamesUnsorted(names, false);
		for (const std::string& name : names) {
			if (!seen.insert(name).second)
				continue;
			if (doc.IsAddOn(name))
				continue;
			std::string outPath;
			doc.GetSetOutputFilePath(name, outPath);
			std::replace(outPath.begin(), outPath.end(), '/', '\\');
			if (Lower(outPath) == kFemaleBody)
				bodies.push_back({name, fileName});
		}
	}
	return bodies;
}

BodyModel::BodyModel() = default;
BodyModel::~BodyModel() = default;

bool BodyModel::Load(const std::string& bodySlideDir, const BodyEntry& body, std::string& error) {
	SliderSetFile doc(body.setFile);
	if (doc.fail()) {
		error = "Cannot read " + body.setFile;
		return false;
	}
	SliderSet set;
	if (doc.GetSet(body.setName, set) != 0) {
		error = "Cannot read slider set '" + body.setName + "' from " + body.setFile;
		return false;
	}
	set.SetBaseDataPath(bodySlideDir + PathSepStr + "ShapeData");
	setName = body.setName;

	const std::string nifPath = set.GetInputFileName();
	std::fstream file;
	PlatformUtil::OpenFileStream(file, nifPath, std::ios::in | std::ios::binary);
	nif = std::make_unique<nifly::NifFile>();
	if (!file || nif->Load(file) != 0) {
		error = "Cannot load " + nifPath;
		return false;
	}

	// Every shape of the set; the biggest (e.g. 3BA, not 3BA_Anus) is the one measured.
	std::vector<std::string> shapeNames;
	doc.SetShapes(body.setName, shapeNames);
	for (const std::string& name : shapeNames) {
		auto* niShape = nif->FindBlockByName<nifly::NiShape>(name);
		Shape shape;
		if (!niShape || !nif->GetVertsForShape(niShape, shape.base) || shape.base.empty())
			continue;
		shape.name = name;
		shape.target = set.ShapeToTarget(name);
		std::vector<nifly::Triangle> nifTris;
		niShape->GetTriangles(nifTris);
		shape.tris.reserve(nifTris.size());
		for (const auto& t : nifTris)
			shape.tris.push_back({t.p1, t.p2, t.p3});
		if (shapes.empty() || shape.base.size() > shapes[measured].base.size())
			measured = shapes.size();
		shapes.push_back(std::move(shape));
	}
	if (shapes.empty()) {
		error = "None of the shapes of '" + body.setName + "' were found in " + nifPath;
		return false;
	}

	set.LoadSetDiffData(diffs);

	for (size_t i = 0; i < set.size(); i++) {
		const SliderData& data = set[i];
		sliders.push_back(Slider::FromData(data));
		defSmall.push_back(data.defSmallValue / 100.0f);
		defBig.push_back(data.defBigValue / 100.0f);
		// Materialize now, single-threaded, so later ApplyDiff calls only read.
		for (const std::string& dataName : sliders.back().linkedDataSets)
			diffs.GetDiffSet(dataName);
	}

	const Shape& body0 = shapes[measured];
	for (const char* m : kMuscleSliders) {
		for (size_t i = 0; i < set.size(); i++) {
			if (sliders[i].name != m || sliders[i].zap || sliders[i].uv)
				continue;
			const std::string dataName = set[i].TargetDataName(body0.target);
			if (dataName.empty())
				continue;
			double strength = 0.0;
			if (auto* d = diffs.GetDiffSet(dataName))
				for (const auto& [idx, v] : *d)
					if (idx < body0.base.size())
						strength += std::fabs(v.x) + std::fabs(v.y) + std::fabs(v.z);
			if (strength > 0.0) {
				muscleStrength.emplace(i, strength);
				muscleTotal += strength;
			}
		}
	}
	return true;
}

std::map<std::string, float> BodyModel::ValuesAtWeight(const std::map<std::string, float>& small,
	const std::map<std::string, float>& big, float weight, bool outputBig) const {
	std::map<std::string, float> result = outputBig ? big : small;
	std::set<std::string> known;
	for (size_t i = 0; i < sliders.size(); ++i) {
		const Slider& slider = sliders[i];
		known.insert(slider.name);
		if (slider.zap || slider.clamp || slider.toggle)
			continue;
		const auto lo = small.find(slider.name);
		const auto hi = big.find(slider.name);
		const float low = lo == small.end() ? defSmall[i] : lo->second;
		const float high = hi == big.end() ? defBig[i] : hi->second;
		result[slider.name] = (high * weight + low * (100.0f - weight)) / 100.0f;
	}
	for (const auto& [name, low] : small) {
		const auto high = big.find(name);
		if (!known.count(name) && high != big.end())
			result[name] = (high->second * weight + low * (100.0f - weight)) / 100.0f;
	}
	return result;
}

std::vector<nifly::Vector3> BodyModel::BuildShape(size_t shapeIndex, const std::map<std::string, float>& values, bool big) const {
	const Shape& shape = shapes[shapeIndex];
	const std::vector<float> resolved = ResolveSliderValues(values, big);

	std::vector<nifly::Vector3> verts = shape.base;
	for (size_t i = 0; i < sliders.size(); i++) {
		const Slider& slider = sliders[i];
		if (slider.zap || slider.uv)
			continue;
		const float val = MorphValue(slider, resolved[i]);
		for (const std::string& dataName : slider.linkedDataSets)
			diffs.ApplyDiff(dataName, shape.target, val, &verts);
	}
	for (size_t i = 0; i < sliders.size(); i++)
		if (sliders[i].clamp && resolved[i] > 0)
			for (const std::string& dataName : sliders[i].linkedDataSets)
				diffs.ApplyClamp(dataName, shape.target, &verts);
	return verts;
}

std::vector<float> BodyModel::ResolveSliderValues(const std::map<std::string, float>& values, bool big) const {
	const auto& defaults = big ? defBig : defSmall;
	std::vector<Slider> set = sliders;
	for (size_t i = 0; i < set.size(); ++i) {
		const auto value = values.find(set[i].name);
		set[i].value = value != values.end() ? value->second : defaults[i];
	}
	return ToggledSliderValues(set);
}

float BodyModel::MuscleScore(const std::map<std::string, float>& values, bool big) const {
	if (muscleTotal <= 0.0)
		return 0.0f;
	const std::vector<float> resolved = ResolveSliderValues(values, big);
	double sum = 0.0;
	for (const auto& [i, strength] : muscleStrength) {
		const double value = MorphValue(sliders[i], resolved[i]);
		sum += std::max(value, 0.0) * strength;
	}
	return static_cast<float>(sum / muscleTotal);
}
