#include "Window.h"

#include "Events/ApplicationEvent.h"
#include "Events/KeyEvent.h"
#include "Events/MouseEvent.h"
#include "Events/JoystickEvent.h"

#include "Input/Joysticks.h"
#include "Input/Input.h"

#include "Renderer/Renderer.h"

#include "Platform/OpenGL/OpenGLContext.h"
#include "Platform/WebGPU/WebGPUContext.h"
#include "Core/Application.h"
#include "Core/core.h"
#include "Logging/Instrumentor.h"
#include "Logging/Logger.h"
#include "Renderer/RendererAPI.h"

#include <cstddef>
#include <ios>
#include <iterator>
#ifdef _WINDOWS
#define GLFW_EXPOSE_NATIVE_WIN32
#include "GLFW/glfw3native.h"   // for glfwGetWin32Window
#endif

#include "stb_image.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/html5.h>

EM_JS(void, Window_TrackPointer, (), {
	Module.canvas.addEventListener('pointerdown', (event) => { Module.lastPointerId = event.pointerId; });
});

// macOS browsers send no keyup for a key released while Cmd is held, so it's released straight away
EM_JS(void, Window_ReleaseKeysPressedWithCmd, (), {
	if (!/Mac|iPhone|iPad|iPod/.test(navigator.platform))
		return;
	window.addEventListener('keydown', (event) => {
		if (event.metaKey && event.key !== 'Meta')
			GLFW.onKeyChanged(event.keyCode, 0);
	}, true);
});

EM_JS(void, Window_CaptureMouse, (), {
	const canvas = Module.canvas;
	canvas.style.cursor = 'move';
	try {
		if (Module.lastPointerId !== undefined)
			canvas.setPointerCapture(Module.lastPointerId);
	} catch (err) {
		// The button was already released
	}
});

EM_JS(void, Window_ReleaseMouse, (), {
	const canvas = Module.canvas;
	canvas.style.cursor = "";
	if (Module.lastPointerId !== undefined && canvas.hasPointerCapture(Module.lastPointerId))
		canvas.releasePointerCapture(Module.lastPointerId);
});
#endif

#include "Core/Settings.h"
#include "imgui.h"

#include <algorithm>
#include <fstream>

static uint8_t s_GLFWWindowCount = 0;

static void	GLFWErrorCallback(int error, const char* description)
{
	if (error == 65545) return;
	ENGINE_ERROR("GLFW Error {0} {1}", error, description);
}

Window::Window(const WindowProps& props)
{
	PROFILE_FUNCTION();
	Init(props);
}

Window::~Window()
{
	PROFILE_FUNCTION();
	Shutdown();
}

void Window::OnUpdate()
{
	PROFILE_FUNCTION();
	glfwPollEvents();
	m_Context->SwapBuffers();
}

void Window::SetVSync(bool enabled)
{
	PROFILE_FUNCTION();

#ifdef __EMSCRIPTEN__
	// The browser paces frames to the display, so V-Sync is always on
	if (!enabled)
		ENGINE_INFO("V-Sync can't be turned off in a browser");
	m_Data.vSync = true;
#else
	m_Context->SetSwapInterval(enabled ? 1 : 0);

	Settings::SetBool("Display", "V-Sync", enabled);
	m_Data.vSync = enabled;
#endif
}

bool Window::IsVSync() const
{
	return m_Data.vSync;
}

void Window::SetIcon(const std::filesystem::path& path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		ENGINE_ERROR("Could not open window icon: {0}", path.string());
		return;
	}
	SetIcon(std::vector<uint8_t>((std::istreambuf_iterator<char>(file)), {}));
}

void Window::SetIcon(const std::vector<uint8_t>& imageData)
{
	// macOS and browsers take the icon from the app bundle or the page instead
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	int width, height, channels;
	stbi_set_flip_vertically_on_load(0);
	stbi_uc* pixels = stbi_load_from_memory(imageData.data(), (int)imageData.size(), &width, &height, &channels, 4);
	if (!pixels)
	{
		ENGINE_ERROR("Could not load window icon: {0}", stbi_failure_reason());
		return;
	}

	GLFWimage image;
	image.width = width;
	image.height = height;
	image.pixels = pixels;
	glfwSetWindowIcon(m_Window, 1, &image);
	stbi_image_free(pixels);
#endif
}

void Window::SetCursor(Cursors cursorType)
{
	PROFILE_FUNCTION();

	if (!m_SystemCursors[(int)cursorType])
	{
		switch (cursorType)
		{
		case Cursors::Arrow:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR); break;
		case Cursors::IBeam:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_IBEAM_CURSOR); break;
		case Cursors::CrossHair:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_CROSSHAIR_CURSOR); break;
		case Cursors::PointingHand:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR); break;
		case Cursors::ResizeEW:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_RESIZE_EW_CURSOR); break;
		case Cursors::ResizeNS:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_RESIZE_NS_CURSOR); break;
		case Cursors::ResizeNWSE:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_RESIZE_NWSE_CURSOR); break;
		case Cursors::ResizeNESW:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_RESIZE_NESW_CURSOR); break;
		case Cursors::ResizeAll:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_RESIZE_ALL_CURSOR); break;
		case Cursors::NotAllowed:
			m_SystemCursors[(int)cursorType] = glfwCreateStandardCursor(GLFW_NOT_ALLOWED_CURSOR); break;
		default:
			return;
		}
	}

	glfwSetCursor(m_Window, m_SystemCursors[(int)cursorType]);
}

void Window::SetTitle(const char* title)
{
	glfwSetWindowTitle(m_Window, title);
}

const char* Window::GetTitle()
{
	return m_Data.title.c_str();
}

void Window::SetWindowMode(WindowMode mode, unsigned int width, unsigned int height)
{
	if (!m_Window)
		return;
	if (mode == m_Data.mode)
		return;

	GLFWmonitor* monitor = nullptr;

	if (m_Data.mode == WindowMode::WINDOWED)
	{
		m_OldWindowedParams.width = m_Data.width;
		m_OldWindowedParams.Height = m_Data.height;
		glfwGetWindowPos(m_Window, &(m_OldWindowedParams.xPos), &(m_OldWindowedParams.yPos));
	}

	if (mode == WindowMode::BORDERLESS)
	{
		width = m_BaseVideoMode.width;
		height = m_BaseVideoMode.height;
		monitor = glfwGetPrimaryMonitor();
	}
	else if (mode == WindowMode::WINDOWED && (width == 0 || height == 0))
	{
		width = m_OldWindowedParams.width;
		height = m_OldWindowedParams.Height;
	}
	else if (mode == WindowMode::FULL_SCREEN)
	{
		if (width == 0 || height == 0)
		{
			width = m_Data.width;
			height = m_Data.height;
		}
		monitor = glfwGetPrimaryMonitor();
	}
	else if (mode != WindowMode::WINDOWED)
	{
		ENGINE_ERROR("Invalid window mode, reverting to default");
		if (width == 0 || height == 0)
		{
			width = m_OldWindowedParams.width;
			height = m_OldWindowedParams.Height;
		}
		mode = (WindowMode)Settings::GetDefaultInt(m_Data.title.c_str(), "Window_Mode");
	}

	m_Data.width = width;
	m_Data.height = height;

	if (m_Data.eventCallback)
	{
		WindowResizeEvent event(width, height);
		m_Data.eventCallback(event);
	}

	Settings::SetInt(m_Data.title.c_str(), "Window_Mode", (int)mode);
	m_Data.mode = mode;

	glfwSetWindowMonitor(m_Window, monitor, m_OldWindowedParams.xPos, m_OldWindowedParams.yPos, width, height, m_BaseVideoMode.refreshRate);
}

void Window::MaximizeWindow()
{
	glfwMaximizeWindow(m_Window);
}

void Window::RestoreWindow()
{
	glfwRestoreWindow(m_Window);
}

GLFWwindow* Window::GetNativeWindow() const
{
	return m_Window;
}

Ref<GraphicsContext> Window::GetContext() const
{
	return m_Context;
}

void Window::DisableCursor()
{
	glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NoMouse;

	// Stops ImGui resetting the cursor, which in a browser cancels the pointer lock before it's granted
	if (!(io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange))
	{
		io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
		m_BlockedCursorChange = true;
	}
}

void Window::EnableCursor()
{
	glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;

	if (m_BlockedCursorChange)
	{
		io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
		m_BlockedCursorChange = false;
	}
}

void Window::CaptureMouse()
{
#ifdef __EMSCRIPTEN__
	Window_CaptureMouse();
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
#else
	DisableCursor();
#endif
}

void Window::ReleaseMouse()
{
#ifdef __EMSCRIPTEN__
	Window_ReleaseMouse();
	ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
#else
	EnableCursor();
#endif
}

void Window::SetCursorPosition(double xpos, double ypos)
{
	glfwSetCursorPos(m_Window, xpos, ypos);
}

#ifndef __EMSCRIPTEN__
// Moves a window that wouldn't be visible on any connected monitor, e.g. one that has been unplugged,
// to the middle of the primary monitor, shrinking it to fit
static void KeepOnScreen(const std::string& title, unsigned int& posX, unsigned int& posY, unsigned int& width, unsigned int& height)
{
	int count = 0;
	GLFWmonitor** monitors = glfwGetMonitors(&count);
	if (count == 0)
		return;

	int x = (int)posX, y = (int)posY, w = (int)width, h = (int)height;
	int neededWidth = std::min(w, 100), neededHeight = std::min(h, 50);
	for (int i = 0; i < count; i++)
	{
		int areaX, areaY, areaWidth, areaHeight;
		glfwGetMonitorWorkarea(monitors[i], &areaX, &areaY, &areaWidth, &areaHeight);
		int overlapWidth = std::min(x + w, areaX + areaWidth) - std::max(x, areaX);
		int overlapHeight = std::min(y + h, areaY + areaHeight) - std::max(y, areaY);
		if (overlapWidth >= neededWidth && overlapHeight >= neededHeight)
			return;
	}

	int areaX, areaY, areaWidth, areaHeight;
	glfwGetMonitorWorkarea(glfwGetPrimaryMonitor(), &areaX, &areaY, &areaWidth, &areaHeight);
	w = std::min(w, areaWidth * 9 / 10);
	h = std::min(h, areaHeight * 9 / 10);
	width = (unsigned int)w;
	height = (unsigned int)h;
	posX = (unsigned int)(areaX + (areaWidth - w) / 2);
	posY = (unsigned int)(areaY + (areaHeight - h) / 2);
	ENGINE_INFO("Window {0} was off screen, moved to the primary monitor", title);
}
#endif

/* ------------------------------------------------------------------------------------------------------------------ */

bool Window::Init(const WindowProps& props)
{
	PROFILE_FUNCTION();

	m_Data.title = props.title;
	m_Data.width = Settings::GetInt(props.title.c_str(), "Window_Width");
	m_Data.height = Settings::GetInt(props.title.c_str(), "Window_Height");
	m_Data.posX = Settings::GetInt(props.title.c_str(), "Window_Position_X");
	m_Data.posY = Settings::GetInt(props.title.c_str(), "Window_Position_Y");
	m_Data.mode = WindowMode::WINDOWED;

#ifdef __EMSCRIPTEN__
	// Match the canvas size set by the page's CSS
	double canvasWidth, canvasHeight;
	if (emscripten_get_element_css_size("#canvas", &canvasWidth, &canvasHeight) == EMSCRIPTEN_RESULT_SUCCESS
		&& canvasWidth > 0.0 && canvasHeight > 0.0)
	{
		m_Data.width = (uint32_t)canvasWidth;
		m_Data.height = (uint32_t)canvasHeight;
	}
#endif

	ENGINE_INFO("Creating Window {0} {1} {2}", m_Data.title, m_Data.width, m_Data.height);

	if (s_GLFWWindowCount == 0)
	{
		PROFILE_SCOPE("glfw init");
		ENGINE_INFO("Initializing GLFW");
		[[maybe_unused]] int success = glfwInit();
		CORE_ASSERT(success == GLFW_TRUE, "Could not initialize GLFW!");
		glfwSetErrorCallback(GLFWErrorCallback);
	}

#ifndef __EMSCRIPTEN__
	if (props.visible)
		KeepOnScreen(m_Data.title, m_Data.posX, m_Data.posY, m_Data.width, m_Data.height);
#endif

	// No monitor is reported while no display is online (e.g. the screen is locked), so fall back to the window's size
	const GLFWvidmode* videoMode = nullptr;
	if (GLFWmonitor* primaryMonitor = glfwGetPrimaryMonitor())
		videoMode = glfwGetVideoMode(primaryMonitor);

	if (videoMode)
		m_BaseVideoMode = *videoMode;
	else
	{
		ENGINE_WARN("No display found, using a {0}x{1} video mode", m_Data.width, m_Data.height);
		m_BaseVideoMode = { (int)m_Data.width, (int)m_Data.height, 8, 8, 8, 60 };
	}

	RendererAPI::API api = Renderer::GetAPI();

	{
		PROFILE_SCOPE("glfw create window");
		if (api == RendererAPI::API::OpenGL)
		{
#ifdef DEBUG
			glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif // DEBUG

			//Minimum version that is supported is 4.6
			glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
			glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
			glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
		}
		else if (api == RendererAPI::API::WebGPU)
		{
			glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
		}

		glfwWindowHint(GLFW_VISIBLE, props.visible ? GLFW_TRUE : GLFW_FALSE);
		m_Window = glfwCreateWindow((int)m_Data.width, (int)m_Data.height, m_Data.title.c_str(), nullptr, nullptr);
		if (m_Window)
			++s_GLFWWindowCount;
		else
		{
			ENGINE_CRITICAL("Could not create a window with graphics API {0}", Settings::GetValue("Renderer", "API"));
			return false;
		}
	}

	if (api == RendererAPI::API::OpenGL)
	{
		m_Context = CreateRef<OpenGLContext>(m_Window);
	}
	else if (api == RendererAPI::API::WebGPU)
	{
		m_Context = CreateRef<WebGPUContext>(m_Window);
	}

	if (!m_Context->Init())
	{
		ENGINE_CRITICAL("Could not start graphics API {0}", RendererAPI::GetAPIName());
		m_Context.reset();
		// Shutdown still lowers the window count
		glfwDestroyWindow(m_Window);
		m_Window = nullptr;
		return false;
	}

	m_OldWindowedParams.width = m_Data.width;
	m_OldWindowedParams.Height = m_Data.height;
	glfwSetWindowPos(m_Window, (int)m_Data.posX, (int)m_Data.posY);
	glfwGetWindowPos(m_Window, &(m_OldWindowedParams.xPos), &(m_OldWindowedParams.yPos));

	// The move may have landed on a display with a different scale, before any callbacks exist to report it
	m_Context->ResizeBuffers(m_Data.width, m_Data.height);

	glfwSetWindowUserPointer(m_Window, &m_Data);
	if (glfwRawMouseMotionSupported())
		glfwSetInputMode(m_Window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);

	SetVSync(Settings::GetBool("Display", "V-Sync"));
	SetWindowMode((WindowMode)Settings::GetInt(m_Data.title.c_str(), "Window_Mode"));

	{
		PROFILE_SCOPE("Window callbacks");

		glfwSetWindowSizeCallback(m_Window, [](GLFWwindow* window, int width, int height)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				data.width = width;
				data.height = height;

				WindowResizeEvent event(width, height);
				data.eventCallback(event);
				Application::GetWindow()->GetContext()->ResizeBuffers(width, height);
			});

		// Moving between displays with different scales changes the framebuffer without changing the window size
		glfwSetFramebufferSizeCallback(m_Window, [](GLFWwindow* window, int width, int height)
			{
				Application::GetWindow()->GetContext()->ResizeBuffers(width, height);
			});

		glfwSetWindowMaximizeCallback(m_Window, [](GLFWwindow* window, int maximized)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				data.maximized = maximized;

				WindowMaximizedEvent event(maximized);
				data.eventCallback(event);
			});

		glfwSetWindowPosCallback(m_Window, [](GLFWwindow* window, int posX, int posY)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				data.posX = posX;
				data.posY = posY;

				WindowMoveEvent event(posX, posY);
				data.eventCallback(event);
			});

		glfwSetWindowCloseCallback(m_Window, [](GLFWwindow* window)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);
				WindowCloseEvent event;
				data.eventCallback(event);
			});

		glfwSetWindowFocusCallback(m_Window, [](GLFWwindow* window, int focused)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				if (focused == GLFW_TRUE)
				{
					WindowFocusEvent event;
					data.eventCallback(event);
				}
				else
				{
					WindowFocusLostEvent event;
					data.eventCallback(event);
				}
			});
	}
	{
		PROFILE_SCOPE("Keyboard Callbacks");

		glfwSetKeyCallback(m_Window, [](GLFWwindow* window, int key, int scancode, int action, int mods)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				switch (action)
				{
				case GLFW_PRESS:
				{
					KeyPressedEvent event(key, false);
					data.eventCallback(event);
					break;
				}
				case GLFW_RELEASE:
				{
					KeyReleasedEvent event(key);
					data.eventCallback(event);
					break;
				}
				case GLFW_REPEAT:
				{
					KeyPressedEvent event(key, true);
					data.eventCallback(event);
					break;
				}
				}
			});

		glfwSetCharCallback(m_Window, [](GLFWwindow* window, unsigned int keycode)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				KeyTypedEvent event(keycode);
				data.eventCallback(event);
			});
	}
	{
		PROFILE_SCOPE("Mouse Callbacks");

		glfwSetMouseButtonCallback(m_Window, [](GLFWwindow* window, int button, int action, int mods)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				switch (action)
				{
				case GLFW_PRESS:
				{
					MouseButtonPressedEvent event(button);
					data.eventCallback(event);
					Input::SetMousePressed(button);
					break;
				}
				case GLFW_RELEASE:
				{
					MouseButtonReleasedEvent event(button);
					data.eventCallback(event);
					Input::SetMouseReleased(button);
					break;
				}
				}
			});

		glfwSetScrollCallback(m_Window, [](GLFWwindow* window, double xOffset, double yOffset)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				MouseWheelEvent event((float)xOffset, (float)yOffset);
				data.eventCallback(event);

				Input::SetMouseWheel(xOffset, yOffset);
			});

		glfwSetCursorPosCallback(m_Window, [](GLFWwindow* window, double xPos, double yPos)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				MouseMotionEvent event((float)xPos, (float)yPos);
				data.eventCallback(event);
				Input::AccumulateMouseMotion(xPos, yPos);
			});
	}
#ifdef __EMSCRIPTEN__
	// CaptureMouse needs the pointer that pressed the button
	Window_TrackPointer();
	Window_ReleaseKeysPressedWithCmd();
#endif
	{
		glfwSetDropCallback(m_Window, [](GLFWwindow* window, int numDropped, const char** filenames)
			{
				WindowData& data = *(WindowData*)glfwGetWindowUserPointer(window);

				std::filesystem::path filepath = filenames[0];
				FileDropEvent event(filepath);
				data.eventCallback(event);
			});
	}
	return true;
}

#ifndef __EMSCRIPTEN__
static Joysticks::Joystick DescribeJoystick(int jid)
{
	Joysticks::Joystick joystick;
	joystick.id = jid;
	if (const char* name = glfwGetJoystickName(jid))
		joystick.name = name;
	joystick.isMapped = glfwJoystickIsGamepad(jid);
	glfwGetJoystickAxes(jid, &joystick.axes);
	glfwGetJoystickButtons(jid, &joystick.buttons);
	glfwGetJoystickHats(jid, &joystick.hats);
	return joystick;
}
#endif

void Window::InitJoysticks()
{
#ifndef __EMSCRIPTEN__
	PROFILE_FUNCTION();

	// GLFW's joystick functions must only be called from the main thread
	glfwSetJoystickCallback([](int jid, int e)
		{
			if (e == GLFW_CONNECTED)
			{
				Joysticks::AddJoystick(DescribeJoystick(jid));
				JoystickConnected event(jid);
				Application::CallEvent(event);
			}
			else if (e == GLFW_DISCONNECTED)
			{
				Joysticks::RemoveJoystick(jid);
				JoystickDisconnected event(jid);
				Application::CallEvent(event);
			}
		});

	for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; jid++)
	{
		if (glfwJoystickPresent(jid))
			Joysticks::AddJoystick(DescribeJoystick(jid));
	}
#endif
}

void Window::Shutdown()
{
	PROFILE_FUNCTION();

	for (size_t i = 0; i < (size_t)Cursors::NumCursors; i++)
	{
		if (m_SystemCursors[i])
			glfwDestroyCursor(m_SystemCursors[i]);
	}

	glfwDestroyWindow(m_Window);

	if (--s_GLFWWindowCount == 0)
	{
		ENGINE_INFO("Terminating GLFW");
		glfwTerminate();
	}
}