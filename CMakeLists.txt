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

# BodySlide's preview shaders and its "no texture" image, built into the exe (single exe).
include(cmake/EmbedFiles.cmake)
set(BSXT_RES_BASE "${CMAKE_CURRENT_SOURCE_DIR}/external/bodyslide")
file(GLOB BSXT_RES_FILES CONFIGURE_DEPENDS "${BSXT_RES_BASE}/res/shaders/*")
list(APPEND BSXT_RES_FILES "${BSXT_RES_BASE}/res/images/NoImg.png")
# Our own preview shader ("Tweaked" lighting)
file(GLOB BSXT_OWN_SHADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/shaders/*.frag"
	"${CMAKE_CURRENT_SOURCE_DIR}/res/shaders/*.vert" "${CMAKE_CURRENT_SOURCE_DIR}/res/shaders/*.glsl")
list(APPEND BSXT_RES_FILES ${BSXT_OWN_SHADERS})
list(SORT BSXT_RES_FILES)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${BSXT_RES_FILES})
bsxt_embed_files("${CMAKE_CURRENT_BINARY_DIR}/EmbeddedRes.cpp" "${BSXT_RES_BASE}" ${BSXT_RES_FILES})

add_executable(bodyslide-XML-tool WIN32
	src/AdjustTab.cpp
	src/App.cpp
	src/BodyModel.cpp
	src/Classify.cpp
	src/Duplicates.cpp
	src/DuplicatesTab.cpp
	src/GameSetup.cpp
	src/MainFrame.cpp
	src/Measure.cpp
	src/PresetFile.cpp
	src/PresetScan.cpp
	src/PreviewTab.cpp
	src/PreviewView.cpp
	src/CleanNames.cpp
	src/Rename.cpp
	src/RenameDialog.cpp
	src/SelfTest.cpp
	src/Undo.cpp
	src/Version.h
	src/Settings.cpp
	src/SettingsDialog.cpp
	src/SortRulesDialog.cpp
	src/Sorter.cpp
	src/Theme.cpp
	src/app.rc
	"${CMAKE_CURRENT_BINARY_DIR}/EmbeddedRes.cpp"
)
target_include_directories(bodyslide-XML-tool PRIVATE src)
target_link_libraries(bodyslide-XML-tool PRIVATE bsos_core bsos_render Normaliz)

if(MSVC)
	target_compile_options(bodyslide-XML-tool PRIVATE /MP)
	# No PDB path in the exe; debug info stays in the .pdb.
	# The manifest comes from app.rc (common controls v6, DPI aware), not the linker.
	target_link_options(bodyslide-XML-tool PRIVATE /PDBALTPATH:%_PDB% /MANIFEST:NO)
endif()
