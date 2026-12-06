#include "OpenGLContext.h"
#include "Logging/Instrumentor.h"
#include "Core/core.h"
#include "Logging/Logger.h"
#include <glad/glad.h>
#include <cstdio>

#ifdef _MSC_VER
#pragma comment(lib, "opengl32.lib")
#endif

int s_Version;

OpenGLContext::OpenGLContext(GLFWwindow* windowHandle)
	:m_windowHandle(windowHandle)
{
	CORE_ASSERT(windowHandle, "Window Handle is null")
}

bool OpenGLContext::Init()
{
	PROFILE_FUNCTION();
	glfwMakeContextCurrent(m_windowHandle);

	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		ENGINE_CRITICAL("Failed to load the OpenGL functions");
		return false;
	}

	const char* version = (const char*)glGetString(GL_VERSION);
	ENGINE_INFO("Graphics Card: {0} {1}", (const char*)glGetString(GL_VENDOR), (const char*)glGetString(GL_RENDERER));
	ENGINE_INFO("OpenGl Version: {0}", version);

	int major, minor;
	sscanf(version, "%d.%d", &major, &minor);
	s_Version = major * 100 + minor * 10;
	return true;
}

void OpenGLContext::SwapBuffers()
{
	PROFILE_FUNCTION();
	glfwSwapBuffers(m_windowHandle);
}

void OpenGLContext::SetSwapInterval(uint32_t interval)
{
	glfwSwapInterval((int)interval);
}

int OpenGLContext::GetVersion()
{
	return s_Version;
}

void OpenGLContext::MakeCurrent()
{
	glfwMakeContextCurrent(m_windowHandle);
}
