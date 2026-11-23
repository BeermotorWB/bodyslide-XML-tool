#include "MainFrame.h"
#include "SelfTest.h"

#include "utils/ConfigurationManager.h"

#include <wx/app.h>
#include <wx/cmdline.h>

// BodySlide's libraries expect each app to define this (BodySlideApp.cpp does the same).
// This tool keeps its own settings in its ini; nothing is loaded into it.
ConfigurationManager Config;

class App : public wxApp {
public:
	bool OnInit() override {
		if (!wxApp::OnInit())
			return false;
		if (!selfTestDir.empty())
			return true; // Headless; runs in OnRun
		auto* frame = new MainFrame;
		frame->Show();
		return true;
	}

	// Headless Set A test: --selftest <presets dir> --expected <csv> --report <file>
	void OnInitCmdLine(wxCmdLineParser& parser) override {
		wxApp::OnInitCmdLine(parser);
		parser.AddOption("", "selftest", "Sort the presets in this folder and compare with --expected, then exit");
		parser.AddOption("", "expected", "Expected results CSV for --selftest");
		parser.AddOption("", "report", "Report file for --selftest");
	}

	bool OnCmdLineParsed(wxCmdLineParser& parser) override {
		if (!wxApp::OnCmdLineParsed(parser))
			return false;
		parser.Found("selftest", &selfTestDir);
		parser.Found("expected", &expectedCsv);
		parser.Found("report", &reportPath);
		return true;
	}

	int OnRun() override {
		if (selfTestDir.empty())
			return wxApp::OnRun();
		return RunSelfTest(selfTestDir.ToUTF8().data(), expectedCsv.ToUTF8().data(), reportPath.ToUTF8().data()) ? 0 : 1;
	}

private:
	wxString selfTestDir, expectedCsv, reportPath;
};

wxIMPLEMENT_APP(App);
