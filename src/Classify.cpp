// Port of the old app's Classify.cpp (prototype/classify.py and the measuring half of measure_presets.py).
#include "Classify.h"

#include "BodyModel.h"

#include <algorithm>
#include <cmath>

const char* const kCategoryNames[9] = {"Petite", "Slim", "Muscular", "Thick", "Buxom", "Pear", "Voluptuous", "Hourglass", "Natural"};

namespace {
// Each weight's girths are rounded to 0.01 and muscle to 0.001 before averaging,
// so knife-edge thresholds give the same answer every run (as the prototype).
double Round(double v, double unit) {
	return std::round(v / unit) * unit;
}
void RoundGirths(Girths& g) {
	for (double* v : {&g.bust, &g.waist, &g.hips, &g.thigh, &g.arm})
		*v = Round(*v, 0.01);
}
} // namespace

BodyFeatures MeasurePreset(const BodyModel& model, const std::map<std::string, float>& small,
						   const std::map<std::string, float>& big) {
	BodyFeatures f;
	f.w0 = MeasureBody(model.Build(small, false), model.Triangles());
	f.w100 = MeasureBody(model.Build(big, true), model.Triangles());
	RoundGirths(f.w0);
	RoundGirths(f.w100);
	f.bust = (f.w0.bust + f.w100.bust) / 2;
	f.waist = (f.w0.waist + f.w100.waist) / 2;
	f.hips = (f.w0.hips + f.w100.hips) / 2;
	f.thigh = (f.w0.thigh + f.w100.thigh) / 2;
	f.arm = (f.w0.arm + f.w100.arm) / 2;
	f.muscle = (Round(model.MuscleScore(small, false), 0.001) + Round(model.MuscleScore(big, true), 0.001)) / 2;
	f.thighsTouch = f.w0.thighsTouch || f.w100.thighsTouch;
	return f;
}

// First match wins.
std::string Categorize(const BodyFeatures& f, const Thresholds& t) {
	const double B = f.bust, W = f.waist, H = f.hips, T = f.thigh;
	if (H > 0 && T > 0 && H <= t.petiteHips && T <= t.petiteThigh &&
		((B > 0 && B <= t.petiteBust) || (W > 0 && W <= t.slimWaist)))
		return "Petite";
	if (B > 0 && H > 0 && W > 0 && B <= t.slimBust && H <= t.slimHips && W <= t.slimWaist)
		return "Slim";
	return ShapeTrait(f, t);
}

std::string ShapeTrait(const BodyFeatures& f, const Thresholds& t) {
	const double B = f.bust, W = f.waist, H = f.hips;
	if (B <= 0 || H <= 0 || W <= 0)
		return "Natural";
	if (f.muscle >= t.muscle)
		return "Muscular";
	if (W / std::max(B, H) >= t.thickWaistRatio)
		return "Thick";
	if (B - H >= t.buxomBustOverHips)
		return "Buxom";
	if (H - B >= t.pearHipsOverBust)
		return "Pear";
	if (B >= t.voluptuousBust && H >= t.voluptuousHips)
		return "Voluptuous";
	if (W / H <= t.hourglassWaistHips)
		return "Hourglass";
	return "Natural";
}
