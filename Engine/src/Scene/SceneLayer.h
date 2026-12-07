#pragma once

#include "Core/Layer.h"

// Runs the current scene; push it first, so it sits at the bottom of the stack and updates before the other layers
class SceneLayer : public Layer
{
public:
	// render draws the scene to the window after each update
	explicit SceneLayer(bool render = false);

	void OnFixedUpdate() override;
	void OnUpdate(float deltaTime) override;
	// Keeps the scene updating, without drawing it
	void OnMinimizedUpdate(float deltaTime) override;

private:
	bool m_Render;
};
