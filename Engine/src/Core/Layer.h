#pragma once

#include "Core/core.h"

#include <string>

class Event;

class Layer: public std::enable_shared_from_this<Layer>
{
public:
	Layer(const std::string& name = "Layer");
	virtual ~Layer();

	// Called when the layer is added to the layer stack
	virtual void OnAttach() {}

	// Called when the layer is removed from the layer stack
	virtual void OnDetach() {}

	// Called 100 times a second
	virtual void OnFixedUpdate() {}

	// Called each frame
	virtual void OnUpdate(float deltaTime) {}

	// Called each frame instead of OnUpdate while the window is minimised
	virtual void OnMinimizedUpdate(float deltaTime) {}

	// Called during the ImGui frame
	virtual void OnImGuiRender() {}

	// Called when an event is triggered
	virtual void OnEvent(Event& event) {}

protected:
	std::string m_debugName;
};
