#pragma once

#include "Scene/SceneLayer.h"

class Event;

// The scene layer that draws to the window, with the game's UI input and window resizes
class RuntimeLayer :
	public SceneLayer
{
public:
	RuntimeLayer();

	virtual void OnAttach() override;
	virtual void OnUpdate(float deltaTime) override;
	virtual void OnEvent(Event& event) override;
};
