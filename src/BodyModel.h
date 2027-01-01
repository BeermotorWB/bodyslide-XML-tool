#pragma once

#include "components/DiffData.h"
#include "components/SliderManager.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nifly {
class NifFile;
}

// A slider set that builds the female body (SPEC.md "Body").
struct BodyEntry {
	std::string setName;
	std::string setFile; // Full path of the .osp/.xml that defines it (UTF-8)
};

// Slider sets under <bodySlideDir>\SliderSets whose OutputPath + OutputFile is
// meshes\actors\character\character assets\femalebody, in the order BodySlide lists them.
std::vector<BodyEntry> FindBodies(const std::string& bodySlideDir);

// The selected body as BodySlide builds it: the base mesh of every shape of the set plus the slider
// morphs. Sorting measures the biggest shape; the preview shows them all.
// Loaded once; Build() and MuscleScore() are safe to call from many threads at the same time.
class BodyModel {
public:
	struct Shape {
		std::string name;
		std::string target;
		std::vector<nifly::Vector3> base;
		std::vector<std::array<uint16_t, 3>> tris;
	};

	BodyModel();
	~BodyModel();

	bool Load(const std::string& bodySlideDir, const BodyEntry& body, std::string& error);

	// BodySlide's build (BodySlideApp::ApplySliders): toggles applied, verts += diff * value,
	// invert -> 1 - value, then clamps. A slider missing from `values` takes the set default
	// for that weight. Zap and UV sliders don't move the shape.
	std::vector<nifly::Vector3> Build(const std::map<std::string, float>& values, bool big) const {
		return BuildShape(measured, values, big);
	}
	std::vector<nifly::Vector3> BuildShape(size_t shape, const std::map<std::string, float>& values, bool big) const;
	// Calculate the selected body's continuous sliders at a weight, using its defaults for omitted values.
	std::map<std::string, float> ValuesAtWeight(const std::map<std::string, float>& small,
		const std::map<std::string, float>& big, float weight, bool outputBig) const;

	// Weighted Muscle* score using the morph values applied at the selected weight.
	float MuscleScore(const std::map<std::string, float>& values, bool big) const;

	// The measured (biggest) shape
	const std::vector<std::array<uint16_t, 3>>& Triangles() const { return shapes[measured].tris; }
	const std::string& ShapeName() const { return shapes[measured].name; }

	const std::vector<Shape>& Shapes() const { return shapes; }
	nifly::NifFile* Nif() const { return nif.get(); } // The set's source NIF, for the preview
	const std::string& SetName() const { return setName; }

private:
	std::vector<float> ResolveSliderValues(const std::map<std::string, float>& values, bool big) const;

	std::string setName;
	std::unique_ptr<nifly::NifFile> nif;
	std::vector<Shape> shapes;
	size_t measured = 0;
	std::vector<Slider> sliders; // BodySlide's sliders, values at 0
	std::vector<float> defSmall, defBig; // Set defaults per slider, as fractions
	mutable DiffDataSets diffs; // ApplyDiff only reads once every set is materialized in Load
	std::map<size_t, double> muscleStrength; // Slider index to sum of |x|+|y|+|z| over its morph
	double muscleTotal = 0.0;
};
