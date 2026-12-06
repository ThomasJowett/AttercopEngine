#include "OpenGLRendererAPI.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Core/Colour.h"

#include <glad/glad.h>
#include <cstddef>
#include <string>

void OpenGLMessageCallback(unsigned source, unsigned type, unsigned id, unsigned severity,
	int length, const char* message, const void* userParam)
{
	if (type == GL_DEBUG_TYPE_ERROR)
	{
		ENGINE_ERROR("GL CALLBACK: type = 0x{0} severity = 0x{1} message = {2}", std::to_string(type), std::to_string(severity), std::string(message));
	}
	else
	{
		ENGINE_WARN("GL CALLBACK: {0}", message);
	}
}

bool OpenGLRendererAPI::Init()
{
	PROFILE_FUNCTION();

#ifdef DEBUG
	glEnable(GL_DEBUG_OUTPUT);
	glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
	glDebugMessageCallback(OpenGLMessageCallback, nullptr);

	glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, NULL, GL_FALSE);
#endif // DEBUG

	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glEnable(GL_MULTISAMPLE);

	SetClearColour(Colours::GREY);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	// One-pixel lines, as on WebGPU
	glLineWidth(1.0f);
	glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);

	return true;
}

void OpenGLRendererAPI::SetClearColour(const Colour& colour)
{
	glClearColor(colour.r, colour.g, colour.b, colour.a);
}

void OpenGLRendererAPI::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
	glViewport(x, y, width, height);
}

Vector2f OpenGLRendererAPI::GetViewportSize()
{
	GLint viewport[4];
	glGetIntegerv(GL_VIEWPORT, viewport);
	return Vector2f((float)viewport[2], (float)viewport[3]);
}

void OpenGLRendererAPI::Clear()
{
	glDepthMask(GL_TRUE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void OpenGLRendererAPI::ClearColour()
{
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glClear(GL_COLOR_BUFFER_BIT);
}

void OpenGLRendererAPI::ClearDepth()
{
	glDepthMask(GL_TRUE);
	glClear(GL_DEPTH_BUFFER_BIT);
}

void OpenGLRendererAPI::StartRenderPass()
{
}

void OpenGLRendererAPI::EndRenderPass()
{
}

void OpenGLRendererAPI::DrawIndexed(uint32_t indexCount, uint32_t indexStart, uint32_t vertexOffset)
{
	// The offset into the bound index buffer is passed as the indices pointer
	const void* firstIndex = reinterpret_cast<const void*>(static_cast<uintptr_t>(indexStart) * sizeof(uint32_t));
	glDrawElementsBaseVertex(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, firstIndex, vertexOffset);
}

void OpenGLRendererAPI::DrawLines(uint32_t vertexCount)
{
	glDrawArrays(GL_LINES, 0, vertexCount);
}