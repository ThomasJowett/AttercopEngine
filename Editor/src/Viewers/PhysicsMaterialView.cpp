#include "PhysicsMaterialView.h"
#include "IconsFontAwesome6.h"
#include "Scene/AssetManager.h"
#include "MainDockSpace.h"
#include "FileSystem/FileDialog.h"
#include "Utilities/StringUtils.h"

#include "imgui/imgui.h"
#include "ImGui/ImGuiUtilities.h"
#include "FileSystem/WebProject.h"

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
	m_History.Reset(CaptureState());
}

void PhysicsMaterialView::OnImGuiRender()
{
	CloseEdit();

	if (!*m_Show)
		return;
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

		if (float density = m_PhysicsMaterial->GetDensity(); ImGui::DragFloat("Density", &density, 0.001f, 0.0f, 100.0f))
		{
			m_PhysicsMaterial->SetDensity(density);
			m_History.Changed();
		}
		ImGui::Tooltip("The substance's mass per unit of volume");


		if (float friction = m_PhysicsMaterial->GetFriction(); ImGui::DragFloat("Friction", &friction, 0.001f, 0.0f, 1.0f))
		{
			m_PhysicsMaterial->SetFriction(friction);
			m_History.Changed();
		}
		ImGui::Tooltip("The force between two surfaces that are sliding, or trying to slide, across each other");

		if (float restitution = m_PhysicsMaterial->GetRestitution(); ImGui::DragFloat("Restitution", &restitution, 0.001f, 0.0f, 1.0f))
		{
			m_PhysicsMaterial->SetRestitution(restitution);
			m_History.Changed();
		}
		ImGui::Tooltip("The restoration of an objects speed after a collision");
	}
	ImGui::End();
}

void PhysicsMaterialView::Save()
{
	CloseEdit(true);
	m_PhysicsMaterial->Save();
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

		// The edits go to the new file; the original goes back to what was saved
		CloseEdit(true);
		m_PhysicsMaterial->SaveAs(m_Filepath);
		m_PhysicsMaterial->Reload();
		m_PhysicsMaterial = AssetManager::GetAsset<PhysicsMaterial>(m_Filepath);
		m_PhysicsMaterial->Reload();
		m_History.Reset(CaptureState());
		m_History.MarkSaved();

		WebProject::Sync();
	}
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
	return { m_PhysicsMaterial->GetDensity(), m_PhysicsMaterial->GetFriction(), m_PhysicsMaterial->GetRestitution() };
}

void PhysicsMaterialView::ApplyState(const State& state)
{
	m_PhysicsMaterial->SetDensity(state.density);
	m_PhysicsMaterial->SetFriction(state.friction);
	m_PhysicsMaterial->SetRestitution(state.restitution);
}

void PhysicsMaterialView::CloseEdit(bool force)
{
	if (m_PhysicsMaterial && m_History.IsEditing() && (force || !ImGui::IsAnyItemActive()))
		m_History.Close(CaptureState());
}
