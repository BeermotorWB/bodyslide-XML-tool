#version 330

// bodyslide-XML-tool preview lighting "Window": strong sunlight from high on one side, like through a window.
#define FRONTAL_SCALE 0.30
#define TOP_SCALE 0.0
#define AMBIENT_SCALE 0.55
#define WINDOW_LIGHT
#define WINDOW_COLOR (vec3(1.0, 0.95, 0.85) * 1.5)
#define WINDOW_DIR vec3(-0.62, 0.62, 0.48)
#include "bsxt_tweaked.glsl"
