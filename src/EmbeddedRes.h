#pragma once

#include <cstddef>

// Files built into the exe (BodySlide's res\shaders and res\images\NoImg.png), see cmake/EmbedFiles.cmake.
struct EmbeddedFile {
	const char* path; // e.g. "res/shaders/default.vert"
	const unsigned char* data;
	size_t size;
};

extern const EmbeddedFile kEmbeddedFiles[];
extern const size_t kEmbeddedFileCount;
