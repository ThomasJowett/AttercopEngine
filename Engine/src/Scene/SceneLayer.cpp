#include "SceneLayer.h"

#include "Renderer/Renderer.h"
#include "Renderer/Renderer2D.h"
#include "Scene/SceneManager.h"

SceneLayer::SceneLayer(bool render)
	: Layer("Scene"), m_Render(render)
{
}

void SceneLayer::OnFixedUpdate()
{
	SceneManager::FixedUpdate();
}

void SceneLayer::OnUpdate(float deltaTime)
{
	SceneManager::Update(deltaTime);

	if (m_Render)
	{
		Renderer2D::ResetStats();
		Renderer::RenderScene(SceneManager::CurrentScene());
	}
}

void SceneLayer::OnMinimizedUpdate(float deltaTime)
{
	SceneManager::Update(deltaTime);
}
