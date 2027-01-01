#include "GameSetup.h"
#include "MainFrame.h"
#include "SelfTest.h"
#include "Settings.h"
#include "Theme.h"

#include "utils/ConfigurationManager.h"

#include <wx/app.h>
#include <wx/cmdline.h>
#include <wx/image.h>
#include <wx/log.h>

// BodySlide's libraries expect each app to define this (BodySlideApp.cpp does the same).
// This tool keeps its own settings in its ini; nothing is loaded into it.
ConfigurationManager Config;

class App : public wxApp {
public:
	bool OnInit() override {
		if (!wxApp::OnInit())
			return false;
		if (!selfTestDir.empty() || !renameTestDir.empty() || !dupeTestDir.empty() || adjustTest)
			return true; // Headless; runs in OnRun
		Theme::Apply(*this, Settings().Appearance()); // As BodySlide: before any window
		InstallLogCollector(); // BodySlide's code logs warnings (e.g. missing textures); no pop-ups
		wxInitAllImageHandlers();
		auto* frame = new MainFrame;
		frame->Show();
		return true;
	}

	// Headless Set A test: --selftest <presets dir> --expected <csv> --report <file>
	void OnInitCmdLine(wxCmdLineParser& parser) override {
		wxApp::OnInitCmdLine(parser);
		parser.AddOption("", "selftest", "Sort the presets in this folder and compare with --expected, then exit");
		parser.AddOption("", "expected", "Expected results CSV for --selftest");
		parser.AddOption("", "report", "Report file for --selftest / --renametest");
		// Headless rename test on a scratch folder: --renametest <dir> --project <name> --log <csv> --report <file>
		parser.AddOption("", "renametest", "Open, sort and rename the presets in this scratch folder, then exit");
		parser.AddOption("", "project", "Project name for --renametest");
		parser.AddOption("", "log", "Log CSV for --renametest");
		parser.AddOption("", "dupetest", "Compare the presets in this folder for duplicates (read only), then exit");
		parser.AddSwitch("", "dupe-pair-details", "Report measurements and distances by weight for two presets in --dupetest");
		parser.AddOption("", "dupe-group-slider", "List all --dupetest groups at a slider position from 0 to 100", wxCMD_LINE_VAL_NUMBER);
		parser.AddSwitch("", "adjusttest", "Check adjustment arithmetic and preset output, then exit");
	}

	bool OnCmdLineParsed(wxCmdLineParser& parser) override {
		if (!wxApp::OnCmdLineParsed(parser))
			return false;
		parser.Found("selftest", &selfTestDir);
		parser.Found("expected", &expectedCsv);
		parser.Found("report", &reportPath);
		parser.Found("renametest", &renameTestDir);
		parser.Found("project", &project);
		parser.Found("log", &logPath);
		parser.Found("dupetest", &dupeTestDir);
		dupePairDetails = parser.Found("dupe-pair-details");
		long position;
		if (parser.Found("dupe-group-slider", &position)) {
			if (dupeTestDir.empty() || position < 0 || position > 100) {
				wxLogError("--dupe-group-slider requires --dupetest and a position from 0 to 100.");
				return false;
			}
			dupeGroupSlider = static_cast<int>(position);
		}
		adjustTest = parser.Found("adjusttest");
		return true;
	}

	int OnRun() override {
		if (adjustTest)
			return RunAdjustTest(reportPath.ToUTF8().data()) ? 0 : 1;
		if (!dupeTestDir.empty())
			return RunDuplicateTest(dupeTestDir.ToUTF8().data(), reportPath.ToUTF8().data(), dupePairDetails, dupeGroupSlider) ? 0 : 1;
		if (!renameTestDir.empty())
			return RunRenameTest(renameTestDir.ToUTF8().data(), project.ToUTF8().data(), logPath.ToUTF8().data(),
								 reportPath.ToUTF8().data())
					   ? 0
					   : 1;
		if (selfTestDir.empty())
			return wxApp::OnRun();
		return RunSelfTest(selfTestDir.ToUTF8().data(), expectedCsv.ToUTF8().data(), reportPath.ToUTF8().data()) ? 0 : 1;
	}

private:
	wxString selfTestDir, expectedCsv, reportPath;
	wxString renameTestDir, project, logPath, dupeTestDir;
	std::optional<int> dupeGroupSlider;
	bool dupePairDetails = false;
	bool adjustTest = false;
};

wxIMPLEMENT_APP(App);
