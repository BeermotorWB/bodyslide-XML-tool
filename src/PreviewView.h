#pragma once

#include "render/GLSurface.h"

#include <wx/glcanvas.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

class BodyModel;

// Preview lighting (SPEC.md "Lighting"): BodySlide's own shader, a lightly tweaked copy of it, or that
// copy lit by sunlight through a window.
enum class Lighting { BodySlide, Tweaked, Window };
Lighting LightingFromName(const wxString& name);
const char* LightingName(Lighting lighting);

// One 3D view of the body (SPEC.md "5. Preview & delete"), made from BodySlide's preview
// (PreviewPanel / PreviewCanvas): BodySlide's GLSurface, lights, shaders, textures and mouse controls.
class PreviewView : public wxGLCanvas {
public:
	explicit PreviewView(wxWindow* parent);
	~PreviewView() override;

	// The body's shapes, textured from the game's Data folder; drawn at the base shape until ShowShapes.
	void SetBody(std::shared_ptr<const BodyModel> model);
	// Vertices per shape, in BodyModel::Shapes() order.
	void ShowShapes(const std::vector<std::vector<nifly::Vector3>>& verts);
	void ClearBody();

	GLSurface::CameraState GetCamera() const { return gls.GetCamera(); }
	void SetCamera(const GLSurface::CameraState& camera);
	void SetLighting(Lighting lighting);

	// Called after the user moved this view's camera, to move the other view along.
	std::function<void(const GLSurface::CameraState&)> onCameraChanged;
	// Called after the body's meshes and textures were loaded (textures only load once GL is up).
	std::function<void()> onMeshesLoaded;

private:
	bool InitGL();
	void LoadBodyMeshes();
	void AddShapeTextures(const std::string& shapeName);
	void Render();
	void CameraMoved();

	void OnPaint(wxPaintEvent& event);
	void OnSize(wxSizeEvent& event);
	void OnMotion(wxMouseEvent& event);
	void OnMouseWheel(wxMouseEvent& event);

	std::unique_ptr<wxGLContext> context;
	GLSurface gls;
	bool glReady = false;
	bool glFailed = false;
	bool sizeChanged = false; // Applied at the next draw, so hidden views skip resize work
	std::shared_ptr<const BodyModel> model;
	bool meshesLoaded = false;
	std::vector<std::vector<nifly::Vector3>> pendingVerts;
	Lighting lighting = Lighting::BodySlide;
	wxPoint lastMouse;
};
