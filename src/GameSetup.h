#pragma once

#include <string>
#include <vector>

#include <wx/string.h>

// Sets up what BodySlide's renderer reads from its global Config (SPEC.md "5. Preview & delete"):
// the game's Data folder, the target game, texture lookup in .bsa archives, and the folder
// with the built-in shaders. Nothing under the game folder is written.

// Writes the built-in res files to a folder under %TEMP% (once per build) and returns it ("" on failure).
std::string ExtractResources(std::string& error);

// From the game executable: Data folder, target game, archives. Loads the .bsa list.
void SetupGame(const wxString& gameExe, const std::string& resourceDir);

// The Data folder with a trailing separator, as BodySlide keeps GameDataPath.
std::string GameDataPath();

// Messages BodySlide's code logged (e.g. "Texture file '...' not found."), collected instead of popping up.
void InstallLogCollector();
std::vector<wxString> TakeLoggedWarnings();
