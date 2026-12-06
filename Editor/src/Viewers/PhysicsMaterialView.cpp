#include "PhysicsMaterialView.h"
#include "IconsFontAwesome6.h"
#include "Scene/AssetManager.h"
#include "MainDockSpace.h"
#include "FileSystem/FileDialog.h"
#include "Utilities/StringUtils.h"

#include "imgui/imgui.h"
#include "ImGui/ImGuiUtilities.h"
#include "FileSystem/WebProject.h"
#include "Logging/Logger.h"
#include "Viewers/ViewerManager.h"
#include "Asset/PhysicsMaterial.h"

#include <optional>
#include <string>

PhysicsMaterialView::PhysicsMaterialView(bool* show, std::filesystem::path filepath)
	:View("PhysicsMaterialView", filepath), m_Show(show)
{
}

void PhysicsMaterialView::OnAttach()
{
	m_PhysicsMaterial = AssetManager::GetAsset<PhysicsMaterial>(m_Filepath);
	SetWindowName(ICON_FA_VOLLEYBALL);
	if (!m_PhysicsMaterial || m_PhysicsMaterial->IsMissing())
	{
		*m_Show = false;
		return;
	}
	m_LocalMaterial = CreateRef<PhysicsMaterial>(*m_PhysicsMaterial);
	m_History.Reset(CaptureState());
}

void PhysicsMaterialView::OnImGuiRender()
{
	CloseEdit();

	if (!*m_Show)
	{
		if (NeedsSaving())
			ImGui::OpenPopup(GetPopupName("Save Prompt").c_str());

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

	ImGui::CentreNextWindowOnFirstUse(ImVec2(300, 150));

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

		if (float density = m_LocalMaterial->GetDensity(); ImGui::DragFloat("Density", &density, 0.001f, 0.0f, 100.0f))
		{
			m_LocalMaterial->SetDensity(density);
			m_History.Changed();
		}
		ImGui::Tooltip("The substance's mass per unit of volume");


		if (float friction = m_LocalMaterial->GetFriction(); ImGui::DragFloat("Friction", &friction, 0.001f, 0.0f, 1.0f))
		{
			m_LocalMaterial->SetFriction(friction);
			m_History.Changed();
		}
		ImGui::Tooltip("The force between two surfaces that are sliding, or trying to slide, across each other");

		if (float restitution = m_LocalMaterial->GetRestitution(); ImGui::DragFloat("Restitution", &restitution, 0.001f, 0.0f, 1.0f))
		{
			m_LocalMaterial->SetRestitution(restitution);
			m_History.Changed();
		}
		ImGui::Tooltip("The restoration of an objects speed after a collision");
	}
	ImGui::End();
}

void PhysicsMaterialView::Save()
{
	CloseEdit(true);
	if (!m_LocalMaterial->Save())
	{
		CLIENT_ERROR("Could not save physics material {0}", m_Filepath);
		return;
	}
	// The cached asset that scenes use takes the saved values
	m_PhysicsMaterial->SetDensity(m_LocalMaterial->GetDensity());
	m_PhysicsMaterial->SetFriction(m_LocalMaterial->GetFriction());
	m_PhysicsMaterial->SetRestitution(m_LocalMaterial->GetRestitution());
	m_History.MarkSaved();

	WebProject::Sync();
}

void PhysicsMaterialView::SaveAs()
{
	auto ext = m_Filepath.extension();
	std::optional<std::wstring> dialogPath = FileDialog::SaveAs(L"Save As...", { {L"Physics Material File", std::wstring(L"*") + ConvertToWideChar(m_Filepath.extension().string())} });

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
		if (!m_LocalMaterial->Save())
			CLIENT_ERROR("Could not save physics material {0}", m_Filepath);
		m_PhysicsMaterial = AssetManager::GetAsset<PhysicsMaterial>(m_Filepath);
		m_PhysicsMaterial->Reload();
		m_LocalMaterial = CreateRef<PhysicsMaterial>(*m_PhysicsMaterial);
		m_History.Reset(CaptureState());
		m_History.MarkSaved();

		WebProject::Sync();
	}
}

void PhysicsMaterialView::OnFileRenamed(const std::filesystem::path& newPath)
{
	View::OnFileRenamed(newPath);
	if (m_LocalMaterial && m_PhysicsMaterial)
		m_LocalMaterial->SetCopyFilepath(m_PhysicsMaterial->GetFilepath());
}

void PhysicsMaterialView::DiscardEdits()
{
	m_LocalMaterial = CreateRef<PhysicsMaterial>(*m_PhysicsMaterial);
	m_History = {};
	m_History.Reset(CaptureState());
}

void PhysicsMaterialView::Undo(int asteps)
{
	CloseEdit(true);
	while (CanUndo() && asteps-- > 0)
		ApplyState(*m_History.Undo());
}

void PhysicsMaterialView::Redo(int asteps)
{
	CloseEdit(true);
	while (CanRedo() && asteps-- > 0)
		ApplyState(*m_History.Redo());
}

bool PhysicsMaterialView::CanUndo() const
{
	return m_History.CanUndo() || m_History.IsEditing();
}

bool PhysicsMaterialView::CanRedo() const
{
	return m_History.CanRedo();
}

PhysicsMaterialView::State PhysicsMaterialView::CaptureState() const
{
	return { m_LocalMaterial->GetDensity(), m_LocalMaterial->GetFriction(), m_LocalMaterial->GetRestitution() };
}

void PhysicsMaterialView::ApplyState(const State& state)
{
	m_LocalMaterial->SetDensity(state.density);
	m_LocalMaterial->SetFriction(state.friction);
	m_LocalMaterial->SetRestitution(state.restitution);
}

void PhysicsMaterialView::CloseEdit(bool force)
{
	if (m_LocalMaterial && m_History.IsEditing() && (force || !ImGui::IsAnyItemActive()))
		m_History.Close(CaptureState());
}
