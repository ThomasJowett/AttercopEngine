#pragma once

#include <filesystem>

#include "imgui/imgui.h"

#include "Core/Layer.h"
#include "Renderer/FrameBuffer.h"
#include "Renderer/Mesh.h"
#include "Renderer/Camera.h"

#include "Interfaces/ISaveable.h"
#include "ViewerManager.h"

class MaterialView :
	public View, public ISaveable
{
public:
	MaterialView(bool* show, std::filesystem::path filepath);
	~MaterialView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;
	virtual void OnUpdate(float deltaTime) override;
	virtual void OnFileRenamed(const std::filesystem::path& newPath) override;
private:
	bool* m_Show;


	bool m_Dirty = false;

	Ref<FrameBuffer> m_Framebuffer;
	OrthographicCamera m_Camera;
	Ref<Material> m_Material;
	Ref<Mesh> m_Mesh;

	Ref<Material> m_LocalMaterial;

	ImVec2 m_ViewportSize;

	// Inherited via ISaveable
	virtual void Save() override;

	virtual void SaveAs() override;

	virtual bool NeedsSaving() override { return m_Dirty; }
};