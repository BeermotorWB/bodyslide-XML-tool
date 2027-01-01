#pragma once

#include "Measure.h"

#include <map>
#include <string>

class BodyModel;

// Categories in the order of the rules (SPEC.md "3. Sort").
extern const char* const kCategoryNames[9];

// Stock thresholds (SPEC.md "3. Sort"), carried over from the old app's classifier.
struct Thresholds {
	double muscle = 0.25;
	double thickWaistRatio = 0.72; // waist / max(bust, hips)
	double petiteBust = 66.0, petiteHips = 65.5, petiteThigh = 44.5;
	double slimBust = 69.0, slimHips = 67.0, slimWaist = 44.5;
	double buxomBustOverHips = 6.0;
	double pearHipsOverBust = 3.0;
	double voluptuousBust = 75.0, voluptuousHips = 72.0;
	double hourglassWaistHips = 0.67;
};

// Weight-50 features: the average of the weight-0 and weight-100 bodies' measurements and muscle scores.
struct BodyFeatures {
	Girths w0, w100;
	double bust = 0, waist = 0, hips = 0, thigh = 0, arm = 0, muscle = 0;
	bool thighsTouch = false;
};

BodyFeatures MeasurePreset(const BodyModel& model, const std::map<std::string, float>& small,
						   const std::map<std::string, float>& big);
std::string ShapeTrait(const BodyFeatures& f, const Thresholds& t);
std::string Categorize(const BodyFeatures& f, const Thresholds& t = Thresholds());
