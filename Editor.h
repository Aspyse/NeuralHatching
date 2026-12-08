#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Camera.h"
//#include "Model.h"
#include "Scene.h"
#include "Input.h"
#include "UI.h"
#include "Viewport.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <windows.h>

struct AutocaptureJob
{
	std::filesystem::path modelDir;
	std::filesystem::path outputDir;
	// empty means every model file in modelDir
	std::vector<std::wstring> models;
};

class Editor
{
public:
	Editor() {};

	bool Initialize(const AutocaptureJob* job = nullptr);
	void Run();
	void Shutdown() const;

private:
	bool Frame();
	void Synthesize(const std::wstring& outputRoot = L"data");
	void RunAutocaptureJob();

private:
	std::unique_ptr<Camera> m_camera;
	//std::unique_ptr<Model> m_model;
	std::unique_ptr<Scene> m_scene;
	std::unique_ptr<Input> m_input;
	std::unique_ptr<UI> m_ui;
	std::unique_ptr<Viewport> m_viewport;

	bool m_isSynthesisScheduled = false;
	std::unique_ptr<AutocaptureJob> m_autocaptureJob;

	// autocapture distances cover this range log uniformly, the object fits the view from about 1.6
	static constexpr float CAPTURE_DISTANCE_MIN = 1.2f;
	static constexpr float CAPTURE_DISTANCE_MAX = 4.0f;

	WNDCLASSEXW m_wc = { 0 };
	HWND m_hwnd = nullptr;
};