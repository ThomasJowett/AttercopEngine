#include "FontView.h"

#include "Renderer/Renderer.h"
#include "Renderer/Renderer2D.h"
#include "Renderer/FrameBuffer.h"
#include "Asset/Font.h"
#include "Renderer/Camera.h"
#include "Renderer/RenderCommand.h"

#include "MainDockSpace.h"
#include "FileSystem/ExternalEditor.h"

#include "IconsFontAwesome6.h"
#include "imgui/imgui.h"
#include "ImGui/ImGuiUtilities.h"
#include "Core/Application.h"
#include "Scene/AssetManager.h"
#include "Viewers/ViewerManager.h"
#include "math/Matrix.h"

FontView::FontView(bool* show, std::filesystem::path filepath)
	:View("FontView", filepath), m_Show(show)
{
	FrameBufferSpecification frameBufferSpecification = { 512, 256 };
	frameBufferSpecification.attachments = { FrameBufferTextureFormat::RGBA8, FrameBufferTextureFormat::RED_INTEGER, FrameBufferTextureFormat::Depth };
	m_Framebuffer = FrameBuffer::Create(frameBufferSpecification);
}

void FontView::OnAttach()
{
	SetWindowName(ICON_FA_FONT);

	m_Font = AssetManager::GetAsset<Font>(m_Filepath);
	if (!m_Font || m_Font->IsMissing())
		*m_Show = false;
	m_Camera = CreateRef<OrthographicCamera>(-11.0f, 11.0f, -5.0f, 5.0f);
}

void FontView::OnImGuiRender()
{
	if (!*m_Show) {
		ViewerManager::CloseViewer(m_Filepath);
		return;
	}

	ImGui::CentreNextWindowOnFirstUse(ImVec2(0, 0));
	if(ImGui::Begin(m_WindowName.c_str(), m_Show, ExternalEditor::IsSupported() ? ImGuiWindowFlags_MenuBar : ImGuiWindowFlags_None))
	{
		if(ImGui::IsWindowFocused())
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

		m_Framebuffer->Bind();
		RenderCommand::Clear();
		RenderCommand::StartRenderPass();
		Renderer::BeginScene(Matrix4x4::Translate(Vector3f( 10.0f, -2.5f, 0.0f)), m_Camera->GetProjectionMatrix());
		Renderer2D::DrawString(m_String, m_Font, 20, Vector3f(0, 0, 0));
		Renderer::EndScene();
		RenderCommand::EndRenderPass();
		m_Framebuffer->UnBind();

		ImGui::Image(m_Framebuffer->GetColourAttachment(), ImVec2(512.0f, 256.0f));
	}

	ImGui::End();
}
