#include "RenderCommand.h"
#include "Core/Settings.h"
#include "Core/Application.h"
#include "Logging/Instrumentor.h"

#include "Platform/OpenGL/OpenGLRendererAPI.h"
#include "Platform/WebGPU/WebGPURendererAPI.h"
#include "Platform/Null/NullRendererAPI.h"
#include "Logging/Logger.h"
#include "Renderer/RendererAPI.h"

#include <string>

#ifdef ATTERCOP_WEBGPU_DLL
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

Scope<RendererAPI> RenderCommand::s_RendererAPI = nullptr;

int RenderCommand::CreateRendererAPI()
{
	PROFILE_FUNCTION();
#if defined(__APPLE__) || defined(__EMSCRIPTEN__)
	Settings::SetDefaultValue("Renderer", "API", "WebGPU");
#else
	Settings::SetDefaultValue("Renderer", "API", "OpenGL");
#endif

	std::string api = Settings::GetValue("Renderer", "API");

#ifdef __EMSCRIPTEN__
	api = "WebGPU";
#endif

	const std::string& apiOverride = Application::GetAPIOverride();
	if (!apiOverride.empty())
		api = apiOverride;

	if (Application::IsHeadless())
		api = "None";

#ifdef ATTERCOP_WEBGPU_DLL
	// Delay-loaded: fall back to OpenGL when the DLL is missing
	if (api == "WebGPU" && !LoadLibraryA(ATTERCOP_WEBGPU_DLL))
	{
		ENGINE_WARN("{0} not found, using OpenGL instead of WebGPU", ATTERCOP_WEBGPU_DLL);
		api = "OpenGL";
	}
#endif

	if (api == "OpenGL")
	{
		RendererAPI::s_API = RendererAPI::API::OpenGL;
		s_RendererAPI = CreateScope<OpenGLRendererAPI>();
		return 0;
	}
	else if (api == "WebGPU")
	{
		RendererAPI::s_API = RendererAPI::API::WebGPU;
		s_RendererAPI = CreateScope<WebGPURendererAPI>();
		return 0;
	}
	else if (api == "None")
	{
		RendererAPI::s_API = RendererAPI::API::None;
		s_RendererAPI = CreateScope<NullRendererAPI>();
		return 0;
	}

	ENGINE_ERROR("API: {0} is not recognised!", api);
	return 1;
}
