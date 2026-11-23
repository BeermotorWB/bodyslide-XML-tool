#include "PreviewView.h"

#include "BodyModel.h"
#include "Theme.h"

#include "files/GameDataStream.h"
#include "utils/ConfigurationManager.h"

#include <NifFile.hpp>

#include <wx/dcclient.h>

#include <regex>
#include <unordered_set>

using namespace nifly;

namespace {
struct LightingInfo {
	Lighting lighting;
	const char* name;
	const char* frag; // Fragment shader in res/shaders
};
const LightingInfo kLightings[] = {
	{Lighting::BodySlide, "BodySlide", "default.frag"},
	{Lighting::Tweaked, "Tweaked", "bsxt_tweaked.frag"},
	{Lighting::Window, "Window", "bsxt_window.frag"},
};
} // namespace

Lighting LightingFromName(const wxString& name) {
	for (const LightingInfo& l : kLightings)
		if (name.IsSameAs(l.name, false))
			return l.lighting;
	return Lighting::BodySlide;
}

const char* LightingName(Lighting lighting) {
	for (const LightingInfo& l : kLightings)
		if (l.lighting == lighting)
			return l.name;
	return "BodySlide";
}

PreviewView::PreviewView(wxWindow* parent)
	: wxGLCanvas(parent, GLSurface::GetGLAttribs(), wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE) {
	context = std::make_unique<wxGLContext>(this, nullptr, &GLSurface::GetGLContextAttribs());
	Bind(wxEVT_PAINT, &PreviewView::OnPaint, this);
	Bind(wxEVT_SIZE, &PreviewView::OnSize, this);
	Bind(wxEVT_MOTION, &PreviewView::OnMotion, this);
	Bind(wxEVT_MOUSEWHEEL, &PreviewView::OnMouseWheel, this);
	// Clicking into the view shouldn't take the keys away from the preset list for long.
	Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) { lastMouse = e.GetPosition(); e.Skip(); });
	Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent& e) { lastMouse = e.GetPosition(); e.Skip(); });
	Bind(wxEVT_MIDDLE_DOWN, [this](wxMouseEvent& e) { lastMouse = e.GetPosition(); e.Skip(); });
	Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});
}

PreviewView::~PreviewView() {
	if (glReady && gls.SetContext())
		gls.Cleanup();
}

// As PreviewPanel::OnShown, with BodySlide's stock Config.xml lights and colors.
bool PreviewView::InitGL() {
	if (glReady)
		return true;
	if (glFailed || !context->IsOK()) {
		glFailed = true;
		return false;
	}
	gls.Initialize(this, context.get());
	const wxSize size = GetClientSize();
	const int w = size.GetWidth() > 0 ? size.GetWidth() : 800;
	const int h = size.GetHeight() > 0 ? size.GetHeight() : 600;
	gls.SetStartingView(Vector3(0.0f, -5.0f, -15.0f), Vector3(15.0f, 0.0f, 0.0f), w, h, 65.0);
	gls.SetVertexColors(true);
	gls.UpdateLights(15, 100, 0, 0, 0, Vector3(-1.0f, 0.1f, 1.0f), Vector3(1.0f, 0.1f, 1.0f), Vector3(0.0f, 0.2f, -1.0f));
	const wxColour bg = Theme::PreviewBackground(); // BodySlide's light grey, or dark grey in dark mode
	gls.SetBackgroundColor(Vector3(bg.Red() / 255.0f, bg.Green() / 255.0f, bg.Blue() / 255.0f));
	gls.SetPerspective(true);
	gls.SetComplexMaterialEnabled(true);
	gls.SetPBREnabled(true);

	// No waiting for the screen refresh on each SwapBuffers: with two views, two waits per frame
	// made turning choppy. In a window the Windows compositor syncs to the screen anyway (no tearing).
	using SwapIntervalFn = BOOL(WINAPI*)(int);
	if (auto swapInterval = reinterpret_cast<SwapIntervalFn>(wglGetProcAddress("wglSwapIntervalEXT")))
		swapInterval(0);

	glReady = true;
	return true;
}

void PreviewView::SetBody(std::shared_ptr<const BodyModel> newModel) {
	model = std::move(newModel);
	meshesLoaded = false;
	pendingVerts.clear();
	if (glReady)
		LoadBodyMeshes();
	Refresh(false);
}

void PreviewView::ClearBody() {
	model.reset();
	meshesLoaded = false;
	pendingVerts.clear();
	if (glReady && gls.SetContext())
		gls.ClearMeshes();
	Refresh(false);
}

void PreviewView::LoadBodyMeshes() {
	if (!glReady || !gls.SetContext())
		return;
	gls.ClearMeshes();
	meshesLoaded = false;
	if (!model || !model->Nif())
		return;
	// As PreviewPanel::AddMeshFromNif: vertex colors, adjacency (for smoothing normals) and GL buffers.
	NifFile* nif = model->Nif();
	for (const BodyModel::Shape& shape : model->Shapes()) {
		Mesh* m = gls.AddMeshFromNif(nif, shape.name);
		if (!m)
			continue;
		if (const std::vector<Color4>* vcolors = nif->GetColorsForShape(shape.name))
			for (size_t v = 0; v < vcolors->size(); v++) {
				m->vcolors[v].x = vcolors->at(v).r;
				m->vcolors[v].y = vcolors->at(v).g;
				m->vcolors[v].z = vcolors->at(v).b;
				m->valpha[v] = vcolors->at(v).a;
			}
		m->BuildVertexAdjacency();
		m->CreateBuffers();
		AddShapeTextures(shape.name);
	}
	meshesLoaded = true;
	if (!pendingVerts.empty()) {
		auto verts = std::move(pendingVerts);
		pendingVerts.clear();
		ShowShapes(verts);
	}
	if (onMeshesLoaded)
		onMeshesLoaded();
}

// PreviewPanel::AddNifShapeTextures, Skyrim branch: the NIF's texture slots, under the game's Data
// folder (loose first, then the .bsa archives through BodySlide's ResourceLoader).
void PreviewView::AddShapeTextures(const std::string& shapeName) {
	NifFile* nif = model->Nif();
	const uint8_t kMaxTexturePaths = 10;
	std::vector<std::string> texFiles(kMaxTexturePaths);
	auto* shape = nif->FindBlockByName<NiShape>(shapeName);
	if (shape && nif->GetShader(shape))
		for (int i = 0; i < kMaxTexturePaths; i++)
			nif->GetTextureSlot(shape, texFiles[i], i);

	const std::string dataPath = Config["GameDataPath"];
	for (auto& tex : texFiles) {
		if (tex.empty())
			continue;
		tex = std::regex_replace(tex, std::regex("\\\\+"), "/");
		tex = std::regex_replace(tex, std::regex("^(.*?)/textures/", std::regex_constants::icase), "");
		tex = std::regex_replace(tex, std::regex("^/+"), "");
		tex = std::regex_replace(tex, std::regex("^(?!^textures/)", std::regex_constants::icase), "textures/");
		tex = GameDataStream::FindAssetPath(tex, dataPath);
	}

	Mesh* m = gls.GetMesh(shapeName);
	if (!m)
		return;
	const std::string shaders = Config["AppDir"] + "/res/shaders/";
	const bool pbr = m->pbr && gls.IsPBREnabled();
	// Our lightings: copies of BodySlide's default.frag with its default.vert (True PBR shapes keep theirs)
	std::string frag = pbr ? "sk_truepbr.frag" : "default.frag";
	if (!pbr)
		for (const LightingInfo& l : kLightings)
			if (l.lighting == lighting)
				frag = l.frag;
	GLMaterial* mat = gls.AddMaterial(texFiles, shaders + (pbr ? "sk_truepbr.vert" : "default.vert"), shaders + frag, false,
									  m->hasShader, pbr);
	if (mat) {
		m->material = mat;
		gls.UpdateShaders(m);
	}
}

// PreviewPanel::UpdateMeshes
void PreviewView::ShowShapes(const std::vector<std::vector<Vector3>>& verts) {
	if (!glReady || !meshesLoaded) {
		pendingVerts = verts;
		return;
	}
	if (!model || !gls.SetContext())
		return;
	const auto& shapes = model->Shapes();
	for (size_t i = 0; i < shapes.size() && i < verts.size(); i++) {
		Mesh* m = gls.GetMesh(shapes[i].name);
		if (!m)
			continue;
		std::vector<Vector3> v = verts[i];
		std::unordered_set<int> changed;
		gls.Update(m, &v, nullptr, &changed);
		m->SmoothNormals(changed);
	}
	Refresh(false);
}

void PreviewView::SetLighting(Lighting newLighting) {
	if (newLighting == lighting)
		return;
	lighting = newLighting;
	if (!glReady || !meshesLoaded || !model || !gls.SetContext())
		return;
	for (const BodyModel::Shape& shape : model->Shapes())
		AddShapeTextures(shape.name);
	Render();
}

void PreviewView::SetCamera(const GLSurface::CameraState& camera) {
	if (!glReady)
		return;
	gls.SetCamera(camera);
	Render();
}

void PreviewView::Render() {
	if (!glReady)
		return;
	if (sizeChanged) {
		sizeChanged = false;
		const wxSize size = GetClientSize();
		gls.SetSize(size.GetWidth(), size.GetHeight());
	}
	gls.RenderOneFrame();
}

// Both views draw right away, one after the other, on every camera move; neither waits for the
// screen refresh (swap interval 0), so they stay in step.
void PreviewView::CameraMoved() {
	Render();
	if (onCameraChanged)
		onCameraChanged(gls.GetCamera());
}

void PreviewView::OnPaint(wxPaintEvent&) {
	wxPaintDC dc(this);
	if (!glReady) {
		if (!InitGL())
			return;
		const wxSize size = GetClientSize();
		gls.SetSize(size.GetWidth(), size.GetHeight());
		LoadBodyMeshes();
	}
	Render();
}

// Only noted here: switching to this view's GL context on every resize step is slow (four views,
// two on hidden tabs). The next draw applies it.
void PreviewView::OnSize(wxSizeEvent& event) {
	sizeChanged = true;
	if (IsShownOnScreen())
		Refresh(false);
	event.Skip();
}

// PreviewCanvas::OnMotion: left drag pans, right drag turns, middle drag pans (Shift: zooms),
// Shift + right drag pans.
void PreviewView::OnMotion(wxMouseEvent& event) {
	if (!glReady)
		return;
	const wxPoint delta = event.GetPosition() - lastMouse;
	lastMouse = event.GetPosition();

	if (event.LeftIsDown())
		gls.PanCamera(delta.x, delta.y);
	else if (event.MiddleIsDown()) {
		if (wxGetKeyState(WXK_SHIFT))
			gls.DollyCamera(delta.y);
		else
			gls.PanCamera(delta.x, delta.y);
	}
	else if (event.RightIsDown()) {
		if (wxGetKeyState(WXK_SHIFT))
			gls.PanCamera(delta.x, delta.y);
		else {
			gls.TurnTableCamera(delta.x);
			gls.PitchCamera(delta.y);
		}
	}
	else
		return;
	CameraMoved();
}

void PreviewView::OnMouseWheel(wxMouseEvent& event) {
	if (!glReady)
		return;
	gls.DollyCamera(event.GetWheelRotation());
	CameraMoved();
}
