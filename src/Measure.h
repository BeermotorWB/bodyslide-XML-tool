#pragma once

#include <Object3d.hpp>

#include <array>
#include <cstdint>
#include <vector>

// Tape-measure girths of a built body (SPEC.md, Sort). Mesh units; z is up.
struct Girths {
	double bust = 0, waist = 0, hips = 0, thigh = 0, arm = 0;
	bool thighsTouch = false; // thigh estimated from the merged loop of both legs
};

Girths MeasureBody(const std::vector<nifly::Vector3>& verts, const std::vector<std::array<uint16_t, 3>>& tris);
