
#include "Core/Application.h"
#include "Renderer/RenderCommand.h"

#include "ProjectsStartScreen.h"
#include "MainDockSpace.h"
#include "FileSystem/AssetPacker.h"
#ifdef ATTERCOP_DOC_GENERATOR
#include "FileSystem/DocGenerator.h"
#endif
#include "Core/InputParser.h"
#include "Core/Version.h"
#include "Core/Colour.h"
#include "Core/Window.h"
#include "Core/core.h"
#include "Logging/Logger.h"
#include "Renderer/RendererAPI.h"
#include "Scene/SceneLayer.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <ostream>
#include <string>

int main(int argc, char* argv[])
{
	InputParser inputParser(argc, argv);
	inputParser.SetAbout(std::string("Attercop ") + std::to_string(VERSION_MAJOR) + "." + std::to_string(VERSION_MINOR) + "." + std::to_string(VERSION_PATCH)
		+ " -- a 2D and 3D game engine, scripted in Lua\n"
		"\n"
		"Docs:      https://thomasjowett.github.io/AttercopEngine/\n"
		"Lua API:   https://thomasjowett.github.io/AttercopEngine/LuaAPI/\n"
		"Examples:  https://github.com/ThomasJowett/ExampleGameProjects\n"
		"\n"
		"Projects, scenes and other assets are XML files that can be written by hand,\n"
		"see https://thomasjowett.github.io/AttercopEngine/scene-files/");
	inputParser.SetUsage("[project.proj] [options]");
	inputParser.AddOption("--scene", "<path>", "Open this scene instead of the project's default; relative to here or the project");
	inputParser.AddOption("--export-game", "<folder>", "Export the project as a standalone game into this folder, then quit");
#ifdef ATTERCOP_DOC_GENERATOR
	inputParser.AddOption("--generate-docs", "<folder>", "Write the Lua API reference as Markdown into this folder, then quit");
#endif

	Ref<Application> app = CreateRef<Application>();

	if (app == nullptr)
	{
		ENGINE_CRITICAL("Failed to create application\r\n");
		return EXIT_FAILURE;
	}

	// Resolved before Application::Init changes the working directory
	std::filesystem::path exportGamePath;
	if (!inputParser.GetCmdOption("--export-game").empty())
		exportGamePath = std::filesystem::absolute(inputParser.GetCmdOption("--export-game"));
	app->m_SceneOverride = inputParser.GetCmdOption("--scene");
	if (!app->m_SceneOverride.empty() && std::filesystem::exists(app->m_SceneOverride))
		app->m_SceneOverride = std::filesystem::absolute(app->m_SceneOverride).string();
#ifdef ATTERCOP_DOC_GENERATOR
	std::filesystem::path generateDocsPath;
	if (!inputParser.GetCmdOption("--generate-docs").empty())
		generateDocsPath = std::filesystem::absolute(inputParser.GetCmdOption("--generate-docs"));
#endif

	int rCode = app->Init(inputParser, "Attercop");
	if (rCode != -1)
		return rCode;

	if (!exportGamePath.empty())
	{
		bool show = true;
		AssetPacker packer(&show, Application::GetOpenDocumentDirectory(), exportGamePath);
		packer.RunHeadlessExport();
		std::cout << "OK" << std::endl;
		return EXIT_SUCCESS;
	}

#ifdef ATTERCOP_DOC_GENERATOR
	if (!generateDocsPath.empty())
	{
		DocGenerator::Generate(generateDocsPath);
		std::cout << "OK" << std::endl;
		return EXIT_SUCCESS;
	}
#endif

	std::string windowTitle = std::string("Attercop Editor - ") + RendererAPI::GetAPIName();
	Window* window = app->CreateDesktopWindow(WindowProps(windowTitle, 1920, 1080, 100, 100));

	if (!window)
		return EXIT_FAILURE;

	RenderCommand::SetClearColour(Colours::GREY);

	// The viewports draw the scene
	app->GetLayerStack().PushLayer(CreateRef<SceneLayer>());

	if (Application::GetOpenDocument().empty())
	{
		app->GetLayerStack().PushOverlay(CreateRef<ProjectsStartScreen>());
		CLIENT_INFO("No project has been opened");
	}

	app->GetLayerStack().PushOverlay(CreateRef<MainDockSpace>());

	window->SetIcon(app->GetWorkingDirectory() / "data" / "Icons" / "Logo.png");

	app->Run();

	return EXIT_SUCCESS;
}
