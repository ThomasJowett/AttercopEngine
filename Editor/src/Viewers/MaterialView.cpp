#include "MaterialView.h"

#include "IconsFontAwesome6.h"
#include "FileSystem/FileDialog.h"
#include "ImGui/ImGuiTextureEdit.h"

#include "MainDockSpace.h"

#include "Utilities/GeometryGenerator.h"
#include "Renderer/RenderCommand.h"
#include "Renderer/Renderer.h"
#include "Asset/Texture.h"
#include "ImGui/ImGuiUtilities.h"
#include "FileSystem/WebProject.h"
#include "Utilities/AssetReferenceUtils.h"
#include "Core/Colour.h"
#include "Logging/Instrumentor.h"
#include "Scene/AssetManager.h"
#include "Utilities/StringUtils.h"
#include "Viewers/ViewerManager.h"
#include "math/Matrix.h"
#include "Asset/Material.h"
#include "Renderer/FrameBuffer.h"

#include <cstdint>
#include <optional>
#include <vector>

MaterialView::MaterialView(bool* show, std::filesystem::path filepath)
	:View("MaterialView", filepath), m_Show(show), m_Camera(-1.0f, 1.0f, -1.0f, 1.0f)
{
	m_Mesh = GeometryGenerator::CreateSphere(1.0f, 50, 50);

	FrameBufferSpecification frameBufferSpecification = { 640, 480 };
	frameBufferSpecification.attachments = { FrameBufferTextureFormat::RGBA8, FrameBufferTextureFormat::RED_INTEGER, FrameBufferTextureFormat::Depth };
	m_Framebuffer = FrameBuffer::Create(frameBufferSpecification);
}

void MaterialView::OnAttach()
{
	SetWindowName(ICON_FA_BOWLING_BALL);

	m_Material = AssetManager::GetAsset<Material>(m_Filepath);
	if (!m_Material || m_Material->IsMissing())
	{
		*m_Show = false;
		return;
	}

	m_LocalMaterial = CreateRef<Material>(*m_Material);
	m_History.Reset(m_LocalMaterial->SaveToText());
}

void MaterialView::OnImGuiRender()
{
	CloseEdit();

	if (!*m_Show)
	{
		if (NeedsSaving())
		{
			ImGui::OpenPopup(GetPopupName("Save Prompt").c_str());
		}

		if (ImGui::BeginPopupModal(GetPopupName("Save Prompt").c_str()))
		{
			ImGui::TextUnformatted("Save unsaved changes?");
			if (ImGui::Button("Save"))
			{
				Save();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Don't Save"))
			{
				DiscardEdits();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel"))
			{
				*m_Show = true;
				ImGui::CloseCurrentPopup();
			}

			ImGui::EndPopup();
		}
		return;
	}

	ImGuiWindowFlags flags = ImGuiWindowFlags_MenuBar;

	if (NeedsSaving())
		flags |= ImGuiWindowFlags_UnsavedDocument;

	ImGui::CentreNextWindowOnFirstUse(ImVec2(1000, 640));

	if (ImGui::Begin(m_WindowName.c_str(), m_Show, flags))
	{
		if (ImGui::IsWindowFocused())
		{
			MainDockSpace::SetFocussedWindow(this);
		}
		if (ImGui::BeginMenuBar())
		{
			if (ImGui::BeginMenu("File"))
			{
				if (ImGui::MenuItem(ICON_FA_FLOPPY_DISK" Save"))
					Save();
				if (ImGui::MenuItem(ICON_FA_FILE_SIGNATURE" Save As"))
					SaveAs();
				ImGui::EndMenu();
			}
			ImGui::EndMenuBar();
		}
	}

	if (ImGui::BeginTable("##TopeLevel", 2, ImGuiTableFlags_Resizable))
	{
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);

		if (ImGui::BeginCombo("Shader", m_LocalMaterial->GetShader().c_str()))
		{
			//TODO: have a list of shaders available
			if (ImGui::Selectable("Standard"))
			{
				m_LocalMaterial->SetShader("Standard");
				m_History.Changed();
			}
			if (ImGui::Selectable("Grid"))
			{
				m_LocalMaterial->SetShader("Grid");
				m_History.Changed();
			}
			ImGui::EndCombo();
		}

		Colour tintColour = m_LocalMaterial->GetTint();
		if (ImGui::ColorEdit4("Tint", &tintColour[0]))
		{
			m_LocalMaterial->SetTint(tintColour);
			m_History.Changed();
		}

		bool twoSided = m_LocalMaterial->IsTwoSided();
		if (ImGui::Checkbox("Two Sided", &twoSided))
		{
			m_LocalMaterial->SetTwoSided(twoSided);
			m_History.Changed();
		}

		bool transparent = m_LocalMaterial->IsTransparent();
		if (ImGui::Checkbox("Transparent", &transparent))
		{
			m_LocalMaterial->SetTransparency(transparent);
			m_History.Changed();
		}

		bool castShadows = m_LocalMaterial->CastsShadows();
		if (ImGui::Checkbox("Casts Shadows", &castShadows))
		{
			m_LocalMaterial->SetCastShadows(castShadows);
			m_History.Changed();
		}

		Ref<Texture2D> albedo = m_LocalMaterial->GetTexture(0);
		Material::TextureSampling& albedoSampling = m_LocalMaterial->GetTextureSampling(0);
		if (ImGui::Texture2DEdit("Albedo", albedo, albedoSampling.filterMethod, albedoSampling.wrapMethod, ImVec2(128, 128)))
		{
			m_LocalMaterial->AddTexture(albedo, 0);
			m_History.Changed();
		}

		Ref<Texture2D> normalMap = m_LocalMaterial->GetTexture(1);
		Material::TextureSampling& normalMapSampling = m_LocalMaterial->GetTextureSampling(1);
		if (ImGui::Texture2DEdit("Normal Map", normalMap, normalMapSampling.filterMethod, normalMapSampling.wrapMethod, ImVec2(128, 128)))
		{
			m_LocalMaterial->AddTexture(normalMap, 1);
			m_History.Changed();
		}

		Ref<Texture2D> mixMap = m_LocalMaterial->GetTexture(2);
		Material::TextureSampling& mixMapSampling = m_LocalMaterial->GetTextureSampling(2);
		if (ImGui::Texture2DEdit("Mix Map", mixMap, mixMapSampling.filterMethod, mixMapSampling.wrapMethod, ImVec2(128, 128)))
		{
			m_LocalMaterial->AddTexture(mixMap, 2);
			m_History.Changed();
		}

		ImGui::TableSetColumnIndex(1);

		m_ViewportSize = ImGui::GetContentRegionAvail();

		ImGui::Image(m_Framebuffer->GetColourAttachment(), m_ViewportSize);

		ImGui::EndTable();
	}
	ImGui::End();
}

void MaterialView::OnUpdate(float deltaTime)
{
	PROFILE_FUNCTION();
	if (!m_LocalMaterial)
		return;

	FrameBufferSpecification spec = m_Framebuffer->GetSpecification();
	if (((uint32_t)m_ViewportSize.x != spec.width || (uint32_t)m_ViewportSize.y != spec.height) && (m_ViewportSize.x > 0.0f && m_ViewportSize.y > 0.0f))
	{
		m_Framebuffer->Resize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		float aspectRatio = m_ViewportSize.x / m_ViewportSize.y;
		if (aspectRatio > 1.0f)
			m_Camera.SetProjection(-aspectRatio, aspectRatio, -1.0f, 1.0f);
		else
			m_Camera.SetProjection(-1.0f, 1.0f, -1.0f / aspectRatio, 1.0f / aspectRatio);
	}

	m_Framebuffer->Bind();
	RenderCommand::Clear();
	RenderCommand::StartRenderPass();

	Renderer::BeginScene(Matrix4x4::Translate(Vector3f(0.0f, 0.0f, 1.5f)), m_Camera.GetProjectionMatrix());

	// TODO: Add a light source here if needed

	Renderer::Submit(m_Mesh, m_LocalMaterial);

	Renderer::EndScene();
	RenderCommand::EndRenderPass();
	m_Framebuffer->UnBind();
}

void MaterialView::Save()
{
	CloseEdit(true);
	m_LocalMaterial->SaveMaterial();
	m_Material->Load(m_Filepath);
	m_LocalMaterial = CreateRef<Material>(*m_Material);
	m_History.Reset(m_LocalMaterial->SaveToText());
	m_History.MarkSaved();

	WebProject::Sync();
}

void MaterialView::SaveAs()
{
	auto ext = m_Filepath.extension();
	std::optional<std::wstring> dialogPath = FileDialog::SaveAs(L"Save As...", { {L"Material File", std::wstring(L"*") + ConvertToWideChar(m_Filepath.extension().string())} });

	if (dialogPath)
	{
		std::filesystem::path newPath = dialogPath.value();
		if (!newPath.has_extension())
			newPath.replace_extension(ext);
		if (!FollowSaveAs(newPath))
			return;

		// The edits go to the new file; the original keeps what was saved
		CloseEdit(true);
		m_LocalMaterial->SetCopyFilepath(m_Filepath);
		m_LocalMaterial->SaveMaterial();
		m_Material = AssetManager::GetAsset<Material>(m_Filepath);
		m_Material->Reload();
		m_LocalMaterial = CreateRef<Material>(*m_Material);
		m_History.Reset(m_LocalMaterial->SaveToText());
		m_History.MarkSaved();

		WebProject::Sync();
	}
}

void MaterialView::OnFileRenamed(const std::filesystem::path& newPath)
{
	View::OnFileRenamed(newPath);
	if (m_LocalMaterial && m_Material)
		m_LocalMaterial->SetCopyFilepath(m_Material->GetFilepath());
}

void MaterialView::OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	m_History.ForEachState([&](std::string& state) { AssetReferenceUtils::UpdateReferencesInText(state, oldPath, newPath); });
}

void MaterialView::CloseEdit(bool force)
{
	if (m_LocalMaterial && m_History.IsEditing() && (force || !ImGui::IsAnyItemActive()))
		m_History.Close(m_LocalMaterial->SaveToText());
}

void MaterialView::ApplyState(const std::string& state)
{
	const std::filesystem::path filepath = m_LocalMaterial->GetFilepath();
	m_LocalMaterial->Load(filepath, std::vector<uint8_t>(state.begin(), state.end()));
}

void MaterialView::DiscardEdits()
{
	ApplyState(m_Material->SaveToText());
	m_History = {};
	m_History.Reset(m_LocalMaterial->SaveToText());
}

void MaterialView::Undo(int asteps)
{
	CloseEdit(true);
	while (CanUndo() && asteps-- > 0)
		ApplyState(*m_History.Undo());
}

void MaterialView::Redo(int asteps)
{
	CloseEdit(true);
	while (CanRedo() && asteps-- > 0)
		ApplyState(*m_History.Redo());
}

bool MaterialView::CanUndo() const
{
	return m_History.CanUndo() || m_History.IsEditing();
}

bool MaterialView::CanRedo() const
{
	return m_History.CanRedo();
}
