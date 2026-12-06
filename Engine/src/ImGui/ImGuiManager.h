#pragma once

#include "Events/MouseEvent.h"
#include "Events/KeyEvent.h"
#include "Events/ApplicationEvent.h"
#include "Events/Event.h"

#include <string>

class ImGuiManager
{
public:
	ImGuiManager();
	virtual ~ImGuiManager() = default;

	virtual void Init();
	virtual void Shutdown();
	virtual void OnEvent(Event& event);

	void Begin();

	// Gamepad navigation starts GLFW's joystick scan, so it's enabled after Window::InitJoysticks
	void EnableGamepadNavigation();
	void End();

	bool IsUsing() { return m_UsingImGui; }
	void SetIsUsing(bool isUsing) { m_UsingImGui = isUsing; }

private:
	bool m_UsingImGui;

	std::string m_IniFile;
};