#include "Editor.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include "Logging.h"


bool Editor::Initialize(const AutocaptureJob* job)
{
	if (job)
		m_autocaptureJob = std::make_unique<AutocaptureJob>(*job);

	// Window init
	// fits a 1024x1024 (2x2 of 512) grid plus side panels and menu bar
	const int SCREEN_WIDTH = 1920,
		SCREEN_HEIGHT = 1064;
	const float NEAR_PLANE = 0.1f,
		FAR_PLANE = 6.0f;
	const int GBUFFER_WIDTH = 512,
		GBUFFER_HEIGHT = 512;
	WNDCLASSEXW m_wc = { sizeof(m_wc), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"Neural Hatching", nullptr };
	::RegisterClassExW(&m_wc);

	// Compute window size that will give the requested *client* area
	RECT rc = { 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT };
	DWORD style = WS_OVERLAPPEDWINDOW;
	DWORD exStyle = 0; // or WS_EX_APPWINDOW, etc.
	BOOL hasMenu = FALSE; // change if you create a menu

	if (!AdjustWindowRectEx(&rc, style, hasMenu, exStyle)) {
		// handle error (GetLastError())
	}

	int winWidth = rc.right - rc.left;
	int winHeight = rc.bottom - rc.top;

	HWND m_hwnd = ::CreateWindowW(m_wc.lpszClassName, L"Neural Hatching", WS_OVERLAPPEDWINDOW, 100, 100, winWidth, winHeight, nullptr, nullptr, m_wc.hInstance, nullptr);

	::ShowWindow(m_hwnd, SW_SHOWDEFAULT);
	::UpdateWindow(m_hwnd);

	// System inits
	m_ui = std::make_unique<UI>();
	m_viewport = std::make_unique<Viewport>();
	m_ui->Initialize(m_hwnd);

	m_input = std::make_unique<Input>();
	m_input->Initialize();

	SetWindowLongPtr(m_hwnd, GWLP_USERDATA, (LONG_PTR)m_input.get());

	m_camera = std::make_unique<Camera>();
	m_camera->SetAspect(80, GBUFFER_WIDTH, GBUFFER_HEIGHT);
	m_camera->SetPosition(0.0f, 0.0f, -1.6f);
	m_camera->SetPlanes(NEAR_PLANE, FAR_PLANE);
	m_camera->Initialize();
	
	m_viewport->Initialize(m_hwnd, m_wc, NEAR_PLANE, FAR_PLANE, GBUFFER_WIDTH, GBUFFER_HEIGHT);

	//m_model = std::make_unique<Model>();
	//m_model->Load(m_viewport->GetDevice(), "bun_zipper.ply");
	m_scene = std::make_unique<Scene>();
	if (!m_autocaptureJob)
		m_scene->LoadModel(m_viewport->GetDevice(), m_viewport->GetContext(), "bun_zipper.ply");

	std::function<void()> synthesizeCallback;
	synthesizeCallback = [this]() { this->m_isSynthesisScheduled = true; };
	m_ui->BindControls(m_viewport.get(), m_scene.get(), synthesizeCallback);

	return true;
}

void Editor::Synthesize(const std::wstring& outputRoot)
{
	float pitchMin = -75;
	float pitchMax = 75;
	int pitchSteps = 5;
	int pitchInc = (pitchMax - pitchMin) / pitchSteps;
	
	int yawSteps = 120;

	// golden ratio sequence spreads distances evenly over views and stays reproducible
	const float goldenRatioFraction = 0.6180339887f;
	const float logDistanceMin = std::log(CAPTURE_DISTANCE_MIN);
	const float logDistanceMax = std::log(CAPTURE_DISTANCE_MAX);

	Logging::DEBUG_LOG(L"AUTOCAPTURING DATA...");

	Logging::DEBUG_START();
	for (int i = 0; i < pitchSteps; i++)
	{
		float p = pitchMin + pitchInc * i;
		for (int j = 0; j < yawSteps; j++)
		{
			int view = i * yawSteps + j;
			Logging::DEBUG_BAR(view, yawSteps * pitchSteps);

			float y = (360.0f / yawSteps) * j - 180.0f;
			float sequence = std::fmod(0.5f + view * goldenRatioFraction, 1.0f);
			float distance = std::exp(logDistanceMin + sequence * (logDistanceMax - logDistanceMin));

			m_camera->SetPosition(0.0f, 0.0f, -distance);
			m_camera->SetRotation(p, y, 0);
			m_camera->Orbit(0, 0);
			Frame();
			m_viewport->CaptureDatapoint(m_scene->GetModels().begin()->second->GetName(), outputRoot);
		}
	}
}

void Editor::RunAutocaptureJob()
{
	std::vector<std::filesystem::path> modelPaths;
	if (m_autocaptureJob->models.empty()) {
		for (const auto& entry : std::filesystem::directory_iterator(m_autocaptureJob->modelDir)) {
			std::wstring ext = entry.path().extension().wstring();
			std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
			if (entry.is_regular_file() && (ext == L".obj" || ext == L".ply" || ext == L".glb"))
				modelPaths.push_back(entry.path());
		}
		std::sort(modelPaths.begin(), modelPaths.end());
	}
	else {
		for (const auto& name : m_autocaptureJob->models)
			modelPaths.push_back(m_autocaptureJob->modelDir / name);
	}

	for (const auto& modelPath : modelPaths)
	{
		std::vector<uint64_t> loaded;
		for (const auto& [uid, model] : m_scene->GetModels())
			loaded.push_back(uid);
		for (uint64_t uid : loaded)
			m_scene->DeleteModel(uid);

		std::filesystem::path absolutePath = std::filesystem::absolute(modelPath);
		if (!std::filesystem::exists(absolutePath)) {
			Logging::DEBUG_LOG(L"MISSING MODEL ", absolutePath.wstring());
			continue;
		}

		if (!m_scene->LoadModel(m_viewport->GetDevice(), m_viewport->GetContext(), absolutePath.string().c_str())) {
			Logging::DEBUG_LOG(L"FAILED TO LOAD MODEL ", absolutePath.wstring());
			continue;
		}
		Synthesize(m_autocaptureJob->outputDir.wstring());

		MSG msg;
		while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
		{
			::TranslateMessage(&msg);
			::DispatchMessage(&msg);
		}
	}
}

void Editor::Shutdown() const
{
	::DestroyWindow(m_hwnd);
	::UnregisterClassW(m_wc.lpszClassName, m_wc.hInstance);
}

void Editor::Run()
{
	bool done = false, result;

	if (m_autocaptureJob)
	{
		RunAutocaptureJob();
		return;
	}

	while (!done)
	{
		if (m_isSynthesisScheduled)
		{
			Synthesize();
			m_isSynthesisScheduled = false;
			continue;
		}
		
		MSG msg;
		while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
		{
			::TranslateMessage(&msg);
			::DispatchMessage(&msg);
			if (msg.message == WM_QUIT)
				done = true;
		}
		if (done)
			break;

		// Loop
		result = Frame();

		if (!result)
			done = true;
	}
}

bool Editor::Frame()
{
	bool result;
	
	if (m_input->IsKeyDown(VK_ESCAPE))
		return false;

	result = m_ui->Frame();
	if (!result)
		return false;

	POINT delta = m_input->GetMouseDelta();

	m_camera->Frame(static_cast<float>(-delta.x), static_cast<float>(-delta.y), m_input->GetScrollDelta(), m_input->IsMiddleMouseDown(), m_input->IsKeyDown(VK_SHIFT));

	result = m_viewport->Render(m_camera->GetViewMatrix(), m_camera->GetProjectionMatrix(), m_scene.get());

	if (!result)
		return false;

	return true;
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Read io.WantCaptureMouse, io.WantCaptureKeyboard flags to tell if dear imgui wants to use your inputs.
LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	Input* inputHandle = (Input*)GetWindowLongPtr(hWnd, GWLP_USERDATA);

	if (inputHandle && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
		return true;

	if (inputHandle)
		return inputHandle->MessageHandler(hWnd, msg, wParam, lParam);

	return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}
