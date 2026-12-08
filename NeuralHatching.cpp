// NeuralHatching.cpp : Defines the entry point for the application.
//
#include <iostream>
#include "Editor.h"
#include <shellapi.h>


// NeuralHatching.exe --autocapture <modelDir> <outputDir> [model files]
static bool ParseAutocaptureJob(AutocaptureJob& job)
{
	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argv)
		return false;

	bool parsed = argc >= 4 && std::wstring(argv[1]) == L"--autocapture";
	if (parsed) {
		job.modelDir = argv[2];
		job.outputDir = argv[3];
		for (int i = 4; i < argc; i++)
			job.models.push_back(argv[i]);
	}

	LocalFree(argv);
	return parsed;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PSTR pScmdline, int iCmdshow)
{
	AutocaptureJob job;
	const bool hasJob = ParseAutocaptureJob(job);

	Editor* editor;
	editor = new Editor;

	if (editor->Initialize(hasJob ? &job : nullptr))
		editor->Run();

	editor->Shutdown();
	delete editor;
	editor = 0;

	return 0;
}
