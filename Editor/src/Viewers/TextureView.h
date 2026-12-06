#pragma once
#include <filesystem>

#include "Core/Layer.h"
#include "Asset/Texture.h"
#include "ViewerManager.h"
#include "Core/core.h"

class TextureView :
	public View
{
public :
	TextureView(bool* show, const std::filesystem::path& filepath);
	~TextureView() = default;

	virtual void OnAttach() override;
	virtual void OnImGuiRender() override;

private:
	// Rewrites the image as a 4 channel .png, first renaming the file and its references if it is in another format
	void ConvertToFourChannels(const std::filesystem::path& absolutePath);

	bool* m_Show;

	Ref<Texture2D> m_Texture;

	float m_Zoom = 1.0f;
};