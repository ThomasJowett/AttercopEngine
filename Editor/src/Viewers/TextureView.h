#pragma once
#include <filesystem>

#include "Core/Layer.h"
#include "Asset/Texture.h"
#include "ViewerManager.h"

class TextureView :
	public View
{
public :
	TextureView(bool* show, const std::filesystem::path& filepath);
	~TextureView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;

private:
	bool* m_Show;

	Ref<Texture2D> m_Texture;

	float m_Zoom = 1.0f;
};