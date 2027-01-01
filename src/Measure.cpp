// Port of prototype/bodymesh.py (slice_loops, hull_perimeter, torso/leg/arm girth, measure).
#include "Measure.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace {

struct Pt {
	double x, y;
};
using Loop = std::vector<Pt>;

// Edge -> point id for one slice. Open addressing with generation stamps, so it's never cleared
// or reallocated between slices (the old std::unordered_map spent most sort time in malloc).
class EdgeTable {
public:
	void Begin(size_t maxEdges) {
		size_t cap = 1024;
		while (cap < maxEdges * 2)
			cap <<= 1;
		if (cap != keys.size()) {
			keys.assign(cap, 0);
			vals.assign(cap, 0);
			stamps.assign(cap, 0);
			gen = 0;
		}
		if (++gen == 0) { // Wrapped: forget every old stamp
			std::fill(stamps.begin(), stamps.end(), 0u);
			gen = 1;
		}
	}
	// The id stored for `key`, or `newId` (stored) when it's new; `added` says which.
	int Find(uint64_t key, int newId, bool& added) {
		const size_t mask = keys.size() - 1;
		for (size_t i = static_cast<size_t>((key * 0x9E3779B97F4A7C15ull) >> 40) & mask;; i = (i + 1) & mask) {
			if (stamps[i] != gen) {
				stamps[i] = gen;
				keys[i] = key;
				vals[i] = newId;
				added = true;
				return newId;
			}
			if (keys[i] == key) {
				added = false;
				return vals[i];
			}
		}
	}

private:
	std::vector<uint64_t> keys;
	std::vector<int> vals;
	std::vector<uint32_t> stamps;
	uint32_t gen = 0;
};

// Per-thread buffers reused for every slice.
struct SliceScratch {
	EdgeTable edges;
	std::vector<Pt> edgePt;
	std::vector<int> parent;
	std::vector<int> loopOf;
};

// Cross-section at height z: one point per mesh edge crossing z, grouped into
// connected loops (edges joined through the triangles that cross). Loops under 8 points are dropped.
// Points are numbered and placed exactly as before (first triangle to cross an edge decides its
// direction); loops come in order of their first point.
std::vector<Loop> SliceLoops(const std::vector<nifly::Vector3>& v, const std::vector<std::array<uint16_t, 3>>& tris, double z) {
	thread_local SliceScratch scratch;
	auto& edgePt = scratch.edgePt;
	auto& parent = scratch.parent;
	edgePt.clear();
	parent.clear();
	scratch.edges.Begin(tris.size() * 2);

	auto edgeOf = [&](uint16_t a, uint16_t b) -> int {
		const uint64_t key = (uint64_t(std::min(a, b)) << 16) | std::max(a, b);
		bool added;
		const int id = scratch.edges.Find(key, static_cast<int>(edgePt.size()), added);
		if (added) {
			const double za = v[a].z, zb = v[b].z;
			const double f = (z - za) / (zb - za);
			edgePt.push_back({v[a].x + f * (v[b].x - v[a].x), v[a].y + f * (v[b].y - v[a].y)});
			parent.push_back(id);
		}
		return id;
	};
	auto find = [&](int i) {
		while (parent[i] != i) {
			parent[i] = parent[parent[i]];
			i = parent[i];
		}
		return i;
	};

	for (const auto& t : tris) {
		const bool up[3] = {v[t[0]].z > z, v[t[1]].z > z, v[t[2]].z > z};
		const int cnt = up[0] + up[1] + up[2];
		if (cnt != 1 && cnt != 2)
			continue;
		int crossed[2], n = 0;
		for (int e = 0; e < 3 && n < 2; e++) {
			const int a = t[e], b = t[(e + 1) % 3];
			if (up[e] != up[(e + 1) % 3])
				crossed[n++] = edgeOf(static_cast<uint16_t>(a), static_cast<uint16_t>(b));
		}
		if (n == 2) {
			const int ra = find(crossed[0]), rb = find(crossed[1]);
			if (ra != rb)
				parent[ra] = rb;
		}
	}

	auto& loopOf = scratch.loopOf;
	loopOf.assign(edgePt.size(), -1);
	std::vector<Loop> groups;
	for (int i = 0; i < static_cast<int>(edgePt.size()); i++) {
		const int root = find(i);
		if (loopOf[root] < 0) {
			loopOf[root] = static_cast<int>(groups.size());
			groups.emplace_back();
		}
		groups[loopOf[root]].push_back(edgePt[i]);
	}
	std::vector<Loop> loops;
	for (auto& pts : groups)
		if (pts.size() >= 8)
			loops.push_back(std::move(pts));
	return loops;
}

double HullPerimeter(std::vector<Pt> p) {
	std::sort(p.begin(), p.end(), [](const Pt& a, const Pt& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
	p.erase(std::unique(p.begin(), p.end(), [](const Pt& a, const Pt& b) { return a.x == b.x && a.y == b.y; }), p.end());
	if (p.size() < 3)
		return 0.0;
	auto half = [](auto begin, auto end) {
		std::vector<Pt> h;
		for (auto it = begin; it != end; ++it) {
			const Pt& q = *it;
			while (h.size() >= 2) {
				const Pt& a = h[h.size() - 2];
				const Pt& b = h[h.size() - 1];
				if ((b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x) <= 0)
					h.pop_back();
				else
					break;
			}
			h.push_back(q);
		}
		return h;
	};
	auto lo = half(p.begin(), p.end());
	auto hi = half(p.rbegin(), p.rend());
	std::vector<Pt> hull(lo.begin(), lo.end() - 1);
	hull.insert(hull.end(), hi.begin(), hi.end() - 1);
	double per = 0.0;
	for (size_t i = 0; i < hull.size(); i++) {
		const Pt& a = hull[i];
		const Pt& b = hull[(i + 1) % hull.size()];
		per += std::hypot(b.x - a.x, b.y - a.y);
	}
	return per;
}

double MinX(const Loop& l) {
	double m = l[0].x;
	for (const auto& p : l)
		m = std::min(m, p.x);
	return m;
}
double MaxX(const Loop& l) {
	double m = l[0].x;
	for (const auto& p : l)
		m = std::max(m, p.x);
	return m;
}
double MeanX(const Loop& l) {
	double s = 0;
	for (const auto& p : l)
		s += p.x;
	return s / l.size();
}

// Every loop crossing x = 0 (front/back seam, inner loops sit inside the hull).
// Above z 76 the slice is unusable when no separate arm loop exists (arm merged in).
double TorsoGirth(const std::vector<Loop>& loops, double z) {
	Loop all;
	for (const auto& l : loops)
		if (MinX(l) < 0 && 0 < MaxX(l))
			all.insert(all.end(), l.begin(), l.end());
	if (all.empty())
		return 0.0;
	if (z > 76) {
		bool arm = false;
		for (const auto& l : loops)
			if (MinX(l) > 0 && l.size() >= 30 && MeanX(l) > 10)
				arm = true;
		if (!arm)
			return 0.0;
	}
	return HullPerimeter(all);
}

// Right leg loop nearest the centre; negative = estimate when the thighs touch:
// two touching circles of radius r have hull 2*pi*r + 4r, so one girth ~= 0.611 * hull.
double LegGirth(const std::vector<Loop>& loops) {
	const Loop* best = nullptr;
	for (const auto& l : loops)
		if (MinX(l) > 0 && l.size() >= 30 && (!best || MeanX(l) < MeanX(*best)))
			best = &l;
	if (best)
		return HullPerimeter(*best);
	Loop both;
	for (const auto& l : loops)
		if (MinX(l) < 0 && 0 < MaxX(l) && l.size() >= 30)
			both.insert(both.end(), l.begin(), l.end());
	if (both.empty())
		return 0.0;
	const double kPi = 3.14159265358979323846;
	return -(2 * kPi / (2 * kPi + 4)) * HullPerimeter(both);
}

// Right-side loop farthest from the centre line.
double ArmGirth(const std::vector<Loop>& loops) {
	const Loop* best = nullptr;
	for (const auto& l : loops)
		if (MinX(l) > 0 && l.size() >= 30 && (!best || MeanX(l) > MeanX(*best)))
			best = &l;
	return best ? HullPerimeter(*best) : 0.0;
}

enum class Kind { Torso, Leg, Arm };

} // namespace

Girths MeasureBody(const std::vector<nifly::Vector3>& verts, const std::vector<std::array<uint16_t, 3>>& tris) {
	struct Band {
		double* out;
		double z0, z1;
		bool takeMax;
		Kind kind;
	};
	Girths g;
	const Band bands[] = {
		{&g.bust, 88.0, 99.5, true, Kind::Torso},  {&g.waist, 77.0, 90.0, false, Kind::Torso}, {&g.hips, 64.0, 80.0, true, Kind::Torso},
		{&g.thigh, 50.0, 64.5, true, Kind::Leg},   {&g.arm, 89.0, 99.5, true, Kind::Arm},
	};
	for (const auto& band : bands) {
		bool have = false;
		double best = 0.0;
		const int steps = static_cast<int>(std::floor((band.z1 - band.z0) / 0.5 + 1e-9));
		for (int k = 0; k <= steps; k++) {
			const double z = band.z0 + 0.5 * k;
			const auto loops = SliceLoops(verts, tris, z);
			double val = band.kind == Kind::Torso ? TorsoGirth(loops, z) : band.kind == Kind::Leg ? LegGirth(loops) : ArmGirth(loops);
			if (val == 0.0)
				continue;
			if (val < 0) // thigh estimated from the merged loop of both legs
				val = -val;
			if (!have || (band.takeMax ? val > best : val < best))
				best = val;
			have = true;
		}
		*band.out = have ? best : 0.0;
	}
	return g;
}
