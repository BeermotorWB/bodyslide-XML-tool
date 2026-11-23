cmake_minimum_required(VERSION 3.21)

project(bodyslide-XML-tool LANGUAGES C CXX)

# C++17 to match BodySlide, whose sources are compiled into this app.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The x64-windows-static-release triplet has release libraries only, so every
# configuration links the release static CRT (build RelWithDebInfo, as BodySlide's CI does).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# BodySlide's libraries, without the optional parts this app does not use.
set(BSOS_ENABLE_FBXSDK OFF CACHE BOOL "" FORCE)
set(BSOS_ENABLE_BULLET OFF CACHE BOOL "" FORCE)
set(BSOS_ENABLE_OPENEXR OFF CACHE BOOL "" FORCE)
set(BSOS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/bodyslide EXCLUDE_FROM_ALL)

add_executable(bodyslide-XML-tool WIN32
	src/App.cpp
	src/BodyModel.cpp
	src/Classify.cpp
	src/MainFrame.cpp
	src/Measure.cpp
	src/PresetFile.cpp
	src/PresetScan.cpp
	src/Rename.cpp
	src/RenameDialog.cpp
	src/SelfTest.cpp
	src/Settings.cpp
	src/SettingsDialog.cpp
	src/Sorter.cpp
	src/app.rc
)
target_include_directories(bodyslide-XML-tool PRIVATE src)
target_link_libraries(bodyslide-XML-tool PRIVATE bsos_core)

if(MSVC)
	target_compile_options(bodyslide-XML-tool PRIVATE /MP)
	# No PDB path in the exe; debug info stays in the .pdb.
	# The manifest comes from app.rc (common controls v6, DPI aware), not the linker.
	target_link_options(bodyslide-XML-tool PRIVATE /PDBALTPATH:%_PDB% /MANIFEST:NO)
endif()
