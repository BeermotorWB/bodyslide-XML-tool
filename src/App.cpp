#include "MainFrame.h"

#include <wx/app.h>

class App : public wxApp {
public:
	bool OnInit() override {
		if (!wxApp::OnInit())
			return false;
		auto* frame = new MainFrame;
		frame->Show();
		return true;
	}
};

wxIMPLEMENT_APP(App);
