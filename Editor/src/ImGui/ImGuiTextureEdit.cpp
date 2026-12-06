#include "ImGuiTextureEdit.h"
#include "ImGui/ImGuiUtilities.h"

#include "Core/Application.h"
#include "FileSystem/Directory.h"
#include "Viewers/ViewerManager.h"
#include "IconsFontAwesome6.h"
#include "Scene/AssetManager.h"
#include "Utilities/FileUtils.h"
#include "Panels/ContentExplorerPanel.h"
#include "ImGui/ImGuiAssetEdit.h"
#include "FileSystem/ThumbnailCache.h"

#include <filesystem>
#include <algorithm>
#include <cstdint>

// The project path, with a thumbnail once the content explorer has loaded one
static void TexturePathTooltip(const std::filesystem::path& file, const std::filesystem::path& relativePath)
{
	ImGui::BeginTooltip();
	ImGui::TextUnformatted(relativePath.string().c_str());

	if (ThumbnailCache* thumbnails = ContentExplorerPanel::GetThumbnailCache())
	{
		if (const ThumbnailCache::Thumbnail* thumbnail = thumbnails->Get(file); thumbnail && thumbnail->sourceWidth > 0 && thumbnail->sourceHeight > 0)
		{
			const float maxSize = 128.0f;
			float scale = maxSize / (float)std::max(thumbnail->sourceWidth, thumbnail->sourceHeight);
			ImGui::Image(thumbnail->texture, ImVec2(thumbnail->sourceWidth * scale, thumbnail->sourceHeight * scale));
		}
	}
	ImGui::EndTooltip();
}

// The filter and wrap drop-downs are left out when they're nullptr
static bool TextureEdit(const char* label, Ref<Texture2D>& texture, Texture::FilterMethod* filterMethod, Texture::WrapMethod* wrapMethod,
	const ImVec2& size, bool mixed = false)
{
	bool edited = false;
	ImGui::PushID(label);
	ImGui::TextUnformatted(label);
	ImGui::BeginGroup();
	if (texture)
	{
		ImGui::BeginGroup();
		uint32_t textureHeight = texture->GetHeight();
		uint32_t textureWidth = texture->GetWidth();
		if (textureHeight == textureWidth)
		{
			ImGui::Image(texture, ImVec2(size.x, size.y));
		}
		else if (textureHeight < textureWidth)
		{
			float aspectRatio = (float)textureHeight / (float)textureWidth;
			ImGui::Dummy({ 0.0f,((1.0f - aspectRatio) * size.y / 2.0f) - 0.5f * (textureWidth / size.y) });
			ImGui::Image(texture, ImVec2(size.x, aspectRatio * size.y));
			ImGui::Dummy({ 0.0f,((1.0f - aspectRatio) * size.y / 2.0f) - 0.5f * (textureWidth / size.y) });
		}
		else
		{
			float aspectRatio = (float)textureWidth / (float)textureHeight;
			ImGui::Dummy({ ((1.0f - aspectRatio) * size.x / 2.0f) - 0.5f * ((float)textureHeight / size.x), 0.0f });
			ImGui::SameLine();
			ImGui::Image(texture, ImVec2(aspectRatio * size.x, size.y));
			ImGui::SameLine();
			ImGui::Dummy({ ((1.0f - aspectRatio) * size.x / 2.0f) - 0.5f * ((float)textureHeight / size.x), 0.0f });
		}
		ImGui::EndGroup();

		if (ImGui::IsItemHovered())
		{
			const float maxSize = size.x * 4.0f;
			ImVec2 tooltipSize;
			if (textureHeight == textureWidth && textureWidth > maxSize)
			{
				tooltipSize = ImVec2(maxSize, maxSize);
			}
			else if (textureHeight > textureWidth && textureHeight > maxSize)
			{
				float aspectRatio = (float)textureWidth / (float)textureHeight;
				tooltipSize = ImVec2(maxSize * aspectRatio, maxSize);
			}
			else if (textureWidth > textureHeight && textureWidth > maxSize)
			{
				float aspectRatio = (float)textureHeight / (float)textureWidth;
				tooltipSize = ImVec2(maxSize, maxSize * aspectRatio);
			}
			else
			{
				tooltipSize = ImVec2((float)textureWidth, (float)textureHeight);
			}
			ImGui::BeginTooltip();
			ImGui::Image(texture, tooltipSize);
			ImGui::EndTooltip();
		}
	}
	else
		ImGui::Button(mixed ? "--##nullTexture" : "##nullTexture", size);
	ImGui::SameLine();

	std::string textureName = mixed ? "--" : "";
	if (texture)
		textureName = texture->GetFilepath().string();

	ImGui::BeginGroup();
	std::string comboLabel = "##textureEdit" + std::string(label);
	if (ImGui::BeginAssetCombo(comboLabel.c_str(), textureName, texture.get()))
	{
		for (std::filesystem::path& file : Directory::GetFilesRecursive(Application::GetOpenDocumentDirectory(), ViewerManager::GetExtensions(FileType::IMAGE)))
		{
			std::filesystem::path relativePath = FileUtils::RelativePath(file, Application::GetOpenDocumentDirectory());
			bool isSelected = texture && texture->GetFilepath() == relativePath;

			// Files with the same name in different folders need their own IDs
			ImGui::PushID(relativePath.string().c_str());
			bool clicked = ImGui::Selectable(file.filename().string().c_str(), isSelected);
			if (ImGui::IsItemHovered())
				TexturePathTooltip(file, relativePath);
			ImGui::PopID();

			if (clicked)
			{
				texture = AssetManager::GetTexture(relativePath);
				edited = true;
				break;
			}
		}
		ImGui::EndCombo();
	}

	if (texture || mixed)
	{
		ImGui::SameLine();
		if (ImGui::Button(std::string(std::string(ICON_FA_ARROW_ROTATE_LEFT"##reset") + std::string(label)).c_str()))
		{
			texture.reset();
			edited = true;
		}
		ImGui::Tooltip("Reset texture");
	}

	if (texture && filterMethod && wrapMethod)
	{
		ImGui::SetNextItemWidth(150);
		Texture::FilterMethod filter = *filterMethod;
		std::string filterlabel = "Filter Method##" + std::string(label);
		if (ImGui::Combo(filterlabel.c_str(), (int*)&filter,
			"Linear\0"
			"Nearest\0"))
		{
			*filterMethod = filter;
			edited = true;
		}

		ImGui::Tooltip("Filter Method");

		ImGui::SetNextItemWidth(150);
		Texture::WrapMethod wrap = *wrapMethod;
		std::string wraplabel = "Wrap Method##" + std::string(label);
		if (ImGui::Combo(wraplabel.c_str(), (int*)&wrap,
			"Clamp\0"
			"Mirror\0"
			"Repeat\0"))
		{
			*wrapMethod = wrap;
			edited = true;
		}

		ImGui::Tooltip("Wrapping Method");
	}
	ImGui::EndGroup();
	ImGui::EndGroup();
	if (ImGui::BeginDragDropTarget())
	{
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_AcceptPeekOnly))
		{
			std::filesystem::path* file = (std::filesystem::path*)payload->Data;

			for (std::string& ext : ViewerManager::GetExtensions(FileType::IMAGE))
			{
				if (file->extension().string() == ext)
				{
					if (ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_None))
					{
						auto relativePath = FileUtils::RelativePath(*file, Application::GetOpenDocumentDirectory());
						texture = AssetManager::GetTexture(relativePath);
						edited = true;
					}
				}
			}
		}
		ImGui::EndDragDropTarget();
	}

	ImGui::PopID();

	return edited;
}

bool ImGui::Texture2DEdit(const char* label, Ref<Texture2D>& texture, Texture::FilterMethod& filterMethod, Texture::WrapMethod& wrapMethod,
	const ImVec2& size)
{
	return TextureEdit(label, texture, &filterMethod, &wrapMethod, size);
}

bool ImGui::Texture2DEdit(const char* label, Ref<Texture2D>& texture, const ImVec2& size, bool mixed)
{
	return TextureEdit(label, texture, nullptr, nullptr, size, mixed && !texture);
}
