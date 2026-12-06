#include "TextureView.h"

#include "ImGui/ImGuiUtilities.h"

#include "IconsFontAwesome6.h"
#include "MainDockSpace.h"
#include "FileSystem/ExternalEditor.h"
#include "FileSystem/AssetRename.h"
#include "stb_image.h"
#include "stb_image_write.h"
#include "FileSystem/WebProject.h"
#include "Core/Application.h"
#include "Logging/Logger.h"
#include "Scene/AssetManager.h"
#include "Viewers/ViewerManager.h"
#include "imgui/imgui.h"

#include <fstream>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <ios>
#include <string>

TextureView::TextureView(bool* show, const std::filesystem::path& filepath)
	:View("TextureView", filepath), m_Show(show)
{

}
void TextureView::OnAttach()
{
	m_Texture = AssetManager::GetTexture(m_Filepath);

	SetWindowName(ICON_FA_IMAGE);

	if (m_Texture->GetWidth() <= 32 || m_Texture->GetHeight() <= 32)
		m_Zoom = 2.0f;
	if (m_Texture->GetWidth() <= 16 || m_Texture->GetHeight() <= 16)
		m_Zoom = 4.0f;
}
void TextureView::OnImGuiRender()
{
	if (!*m_Show)
		return;

	ImVec2 displaySize = ImVec2((float)m_Texture->GetWidth() * m_Zoom, (float)m_Texture->GetHeight() * m_Zoom);

	ImGui::CentreNextWindowOnFirstUse(ImVec2(std::max(displaySize.x, 400.0f), std::max(displaySize.y + 200, 400.0f)));

	if (ImGui::Begin(m_WindowName.c_str(), m_Show, ExternalEditor::IsSupported() ? ImGuiWindowFlags_MenuBar : ImGuiWindowFlags_None))
	{
		if (ImGui::IsWindowFocused())
		{
			MainDockSpace::SetFocussedWindow(this);
		}

		if (ImGui::BeginMenuBar())
		{
			if (ImGui::BeginMenu("File"))
			{
				ExternalEditor::MenuItem(std::filesystem::absolute(Application::GetOpenDocumentDirectory() / m_Filepath));
				ImGui::EndMenu();
			}
			ImGui::EndMenuBar();
		}

		std::string size = "Size: " + std::to_string(m_Texture->GetWidth()) + "x" + std::to_string(m_Texture->GetHeight());
		ImGui::TextUnformatted(size.c_str());
		auto absolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / m_Texture->GetFilepath());
		ImGui::TextUnformatted(absolutePath.string().c_str());

		if (m_Texture->GetChannels() == 3)
		{
			// Converting another format renames the file to .png, which is blocked while playing
			const bool renames = m_Texture->GetFilepath().extension() != ".png";
			const bool blocked = renames && !AssetRename::CanRename();
			ImGui::BeginDisabled(blocked);
			if (ImGui::Button("Convert to 4 channel image"))
				ConvertToFourChannels(absolutePath);
			ImGui::EndDisabled();
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGui::SetTooltip("%s", blocked ? "Stop the scene to convert, as it renames the file to .png" : "3 channels images are not supported by WebGPU");
		}

		ImGui::SliderFloat("Zoom", &m_Zoom, 0.25f, 8.0f, "%.2f");

		ImGuiWindowFlags window_flags_image = ImGuiWindowFlags_AlwaysHorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar;
		ImGui::BeginChild("Image", ImGui::GetContentRegionAvail(), false, window_flags_image);
		ImGui::Image(m_Texture, displaySize);
		ImGui::EndChild();
	}
	ImGui::End();
}

void TextureView::ConvertToFourChannels(const std::filesystem::path& absolutePath)
{
	int width, height, originalChannels;
	stbi_set_flip_vertically_on_load(1);
	unsigned char* data = stbi_load(absolutePath.string().c_str(), &width, &height, &originalChannels, STBI_rgb_alpha);
	if (data == nullptr)
	{
		CLIENT_ERROR("Failed to load image: {0}", stbi_failure_reason());
		return;
	}

	std::vector<uint8_t> png;
	stbi_flip_vertically_on_write(1);
	int encoded = stbi_write_png_to_func([](void* context, void* bytes, int size)
		{
			std::vector<uint8_t>* out = static_cast<std::vector<uint8_t>*>(context);
			out->insert(out->end(), static_cast<uint8_t*>(bytes), static_cast<uint8_t*>(bytes) + size);
		}, &png, width, height, 4, data, width * 4);
	stbi_image_free(data);
	if (!encoded)
	{
		CLIENT_ERROR("Failed to encode {0} as a PNG", absolutePath.filename());
		return;
	}

	// A file in another format is renamed to .png first, then the PNG is written over it
	std::filesystem::path newRelativePath = m_Texture->GetFilepath();
	newRelativePath.replace_extension(".png");
	if (newRelativePath != m_Texture->GetFilepath() && !AssetRename::RenameAssets({ { m_Texture->GetFilepath(), newRelativePath } }))
		return;

	std::filesystem::path newAbsolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / newRelativePath);
	std::ofstream file(newAbsolutePath, std::ios::binary | std::ios::trunc);
	file.write(reinterpret_cast<const char*>(png.data()), (std::streamsize)png.size());
	file.close();
	if (!file)
		CLIENT_ERROR("Failed to write {0}", newAbsolutePath);

	m_Texture = AssetManager::GetTexture(newRelativePath);
	m_Texture->Reload();
	WebProject::Sync();
}
