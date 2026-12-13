#include "ViewportPanel.h"
#include "JointGizmos.h"
#include "ColliderPointHandles.h"

#include "MainDockSpace.h"

#include "IconsFontAwesome6.h"
#include "Fonts/IconsMaterialDesignIcons.h"
#include "Fonts/Fonts.h"

#include "Renderer/FrameBuffer.h"
#include "Core/Settings.h"
#include "Input/Input.h"
#include "Input/MouseButtonCodes.h"
#include "Renderer/Renderer2D.h"
#include "Renderer/Renderer.h"
#include "Math/Frustum.h"
#include "Renderer/RenderCommand.h"
#include "Math/MathUtils.h"
#include "Scene/Components.h"
#include "Scene/SceneManager.h"
#include "ImGui/ImGuiUtilities.h"
#include "Viewers/ViewerManager.h"
#include "Importers/ImportManager.h"
#include "History/PropertyCommands.h"
#include "Inspector/PropertyEdits.h"

#include "HierarchyPanel.h"
#include "Scene/Components.h"

#include "ImGui/ImGuizmo.h"
#include "imgui/imgui_internal.h"
#include "Math/MathUtils.h"

#include "Events/SceneEvent.h"
#include "ImGui/ImGuiShortcut.h"
#include "Asset/Material.h"
#include "Asset/StaticMesh.h"
#include "Core/Application.h"
#include "Core/Colour.h"
#include "EnTT/entt.hpp"
#include "History/HistoryCommands.h"
#include "Logging/Instrumentor.h"
#include "Reflection/ComponentType.h"
#include "Reflection/Reflection.h"
#include "Scene/AssetManager.h"
#include "Selection/BoxSelect.h"
#include "Utilities/FileUtils.h"
#include "Utilities/GeometryGenerator.h"
#include "math/Line3D.h"
#include "math/Plane.h"
#include "math/Quaternion.h"
#include "math/Vector4f.h"
#include "History/SceneHistory.h"
#include "ImGui/ImGuiTilemapEditor.h"
#include "Events/Event.h"
#include "Renderer/Mesh.h"
#include "Physics/PhysicsEngine2D.h"
#include "Scene/Systems/PhysicsSystem.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <cfloat>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <vector>

ViewportPanel::ViewportPanel(bool* show, Ref<HierarchyPanel> hierarchyPanel, Ref<EntitySelection> selection, Ref<TilemapEditor> tilemapEditor, Ref<SceneHistory> history)
	:Layer("Viewport"), m_Show(show), m_Operation(OperationMode::Select), m_Translation(TranslationMode::Local),
	m_HierarchyPanel(hierarchyPanel), m_Selection(selection), m_TilemapEditor(tilemapEditor), m_History(history)
{
	FrameBufferSpecification frameBufferSpecificationEditorCamera = { 1920, 1080 };
	frameBufferSpecificationEditorCamera.attachments = { FrameBufferTextureFormat::RGBA8, FrameBufferTextureFormat::RED_INTEGER, FrameBufferTextureFormat::Depth };
	m_Framebuffer = FrameBuffer::Create(frameBufferSpecificationEditorCamera);

	FrameBufferSpecification frameBufferSpecificationPreview = { 240, 135 };
	frameBufferSpecificationPreview.attachments = { FrameBufferTextureFormat::RGBA8, FrameBufferTextureFormat::RED_INTEGER, FrameBufferTextureFormat::Depth };
	m_CameraPreview = FrameBuffer::Create(frameBufferSpecificationPreview);

	m_Framebuffer->ClearAttachment(1, -1);

	Ref<Material> gridMaterial = CreateRef<Material>("Grid", Colour(0.2f, 0.2f, 0.2f, 1.0f));
	gridMaterial->SetTwoSided(true);
	gridMaterial->SetTilingFactor(100.0f);
	gridMaterial->SetTransparency(true);

	m_GridMesh = GeometryGenerator::CreateGrid(1000.0f, 1000.0f, 2, 2, 1.0f, 1.0f);
	m_GridMesh->SetMaterials({ gridMaterial });
}

void ViewportPanel::OnAttach()
{
	//TODO: Load where the camera was in the scene and load that
	m_CameraController.SetPosition({ 0.0, 0.0, 0.0 });

	Settings::SetDefaultBool("Viewport", "ShowCollision", false);
	Settings::SetDefaultBool("Viewport", "ShowFps", true);
	Settings::SetDefaultBool("Viewport", "ShowStats", false);
	Settings::SetDefaultBool("Viewport", "ShowBoundingBoxes", false);
	Settings::SetDefaultBool("Viewport", "ShowGrid", false);
	Settings::SetDefaultBool("Viewport", "ShowShadows", true);
	Settings::SetDefaultBool("Viewport", "ShowLighting", true);
	Settings::SetDefaultBool("Viewport", "ShowReflections", true);
	Settings::SetDefaultBool("Viewport", "Is2D", true);
	Settings::SetDefaultValue("Viewport", "Shading", "Lit");

	m_ShowCollision = Settings::GetBool("Viewport", "ShowCollision");
	m_ShowFrameRate = Settings::GetBool("Viewport", "ShowFps");
	m_ShowStats = Settings::GetBool("Viewport", "ShowStats");
	m_ShowBoundingBoxes = Settings::GetBool("Viewport", "ShowBoundingBoxes");
	m_ShowGrid = Settings::GetBool("Viewport", "ShowGrid");
	m_ShowShadows = Settings::GetBool("Viewport", "ShowShadows");
	m_ShowLighting = Settings::GetBool("Viewport", "ShowLighting");
	m_ShowReflections = Settings::GetBool("Viewport", "ShowReflections");
	m_Is2DMode = Settings::GetBool("Viewport", "Is2D");
	const char* shading = Settings::GetValue("Viewport", "Shading");
	m_ShadingMode = shading && std::strcmp(shading, "Unlit") == 0 ? ViewportShadingMode::Unlit : ViewportShadingMode::Lit;
	m_CameraController.SwitchCamera(!m_Is2DMode);
}

void ViewportPanel::OnDetach()
{
	Settings::SetBool("Viewport", "ShowCollision", m_ShowCollision);
	Settings::SetBool("Viewport", "ShowFps", m_ShowFrameRate);
	Settings::SetBool("Viewport", "ShowStats", m_ShowStats);
	Settings::SetBool("Viewport", "ShowBoundingBoxes", m_ShowBoundingBoxes);
	Settings::SetBool("Viewport", "ShowGrid", m_ShowGrid);
	Settings::SetBool("Viewport", "ShowShadows", m_ShowShadows);
	Settings::SetBool("Viewport", "ShowLighting", m_ShowLighting);
	Settings::SetBool("Viewport", "ShowReflections", m_ShowReflections);
	Settings::SetBool("Viewport", "Is2D", m_Is2DMode);
	Settings::SetValue("Viewport", "Shading", m_ShadingMode == ViewportShadingMode::Unlit ? "Unlit" : "Lit");
}

void ViewportPanel::OnUpdate(float deltaTime)
{
	PROFILE_FUNCTION();

	if (!*m_Show)
		return;

	if (!SceneManager::IsSceneLoaded())
		return;

	bool rightMouseDown = Input::IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);

	m_CameraController.OnUpdate(deltaTime, m_ViewportHovered);

	if (m_ViewportHovered && rightMouseDown && !m_CursorDisabled)
	{
		ViewportCameraController::BeginMouseLook();
		m_CursorDisabled = true;
	}

	else if (m_CursorDisabled && !rightMouseDown)
	{
		m_CursorDisabled = false;
		ViewportCameraController::EndMouseLook();
	}

	FrameBufferSpecification spec = m_Framebuffer->GetSpecification();
	if (((uint32_t)m_ViewportSize.x != spec.width || (uint32_t)m_ViewportSize.y != spec.height) && (m_ViewportSize.x > 0.0f && m_ViewportSize.y > 0.0f))
	{
		m_Framebuffer->Resize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		m_CameraPreview->Resize((uint32_t)(m_ViewportSize.x / 8.0f), (uint32_t)(m_ViewportSize.y / 8.0f));
		SceneManager::CurrentScene()->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
	}

	m_Framebuffer->Bind();
	RenderCommand::Clear();
	m_Framebuffer->ClearAttachment(1, -1);
	m_HoveredEntity = Entity();

	SceneState sceneState = SceneManager::GetSceneState();

	Application::ClearGameViewportOverride();

	if (sceneState == SceneState::Play || sceneState == SceneState::Pause)
	{
		auto [view, projection] = SceneManager::CurrentScene()->GetPrimaryCameraViewProjection();
		Renderer::RenderScene(SceneManager::CurrentScene(), view, projection, m_Framebuffer);
		m_LightsInView = Renderer::GetStats().lightsInView;
		m_LightsDrawn = Renderer::GetStats().lightsDrawn;
		m_Framebuffer->UnBind();

		if (sceneState == SceneState::Play)
		{
			// m_RelativeMousePosition/m_ViewportHovered are computed in OnImGuiRender, one frame behind -
			// same established lag the camera controller already relies on for this exact class of data.
			Vector2f uiMousePosition = m_ViewportHovered ? m_RelativeMousePosition : Vector2f(-1e6f, -1e6f);
			SceneManager::CurrentScene()->UpdateUIInput(uiMousePosition, (uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
			Application::SetGameViewportOverride(m_RelativeMousePosition.x, m_RelativeMousePosition.y, (uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		}
	}
	else if (sceneState == SceneState::SimulatePause || sceneState == SceneState::Edit || sceneState == SceneState::Simulate)
	{
		Renderer::RenderScene(SceneManager::CurrentScene(), m_CameraController.GetTransformMatrix(), m_CameraController.GetCamera()->GetProjectionMatrix(),
			m_Framebuffer, m_ShadingMode);
		m_LightsInView = Renderer::GetStats().lightsInView;
		m_LightsDrawn = Renderer::GetStats().lightsDrawn;
		m_Framebuffer->UnBind();

		if (sceneState == SceneState::Simulate)
		{
			Vector2f uiMousePosition = m_ViewportHovered ? m_RelativeMousePosition : Vector2f(-1e6f, -1e6f);
			SceneManager::CurrentScene()->UpdateUIInput(uiMousePosition, (uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
			Application::SetGameViewportOverride(m_RelativeMousePosition.x, m_RelativeMousePosition.y, (uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		}

		if (m_ViewportHovered && !m_TilemapEditor->IsHovered())
		{
			// Read the hovered entity every frame, calling this every frame is cheap
			if (m_RelativeMousePosition.x >= 0.0f && m_RelativeMousePosition.x < m_ViewportSize.x
				&& m_RelativeMousePosition.y >= 0.0f && m_RelativeMousePosition.y < m_ViewportSize.y)
			{
				m_Framebuffer->Bind();
				m_PixelData = m_Framebuffer->ReadPixel(1, (int)m_RelativeMousePosition.x, (int)(m_ViewportSize.y - 1.0f - m_RelativeMousePosition.y));
				m_Framebuffer->UnBind();

				// m_PixelData can be a stale entity id left over from a previously loaded scene - validate it.
				Scene* currentScene = SceneManager::CurrentScene();
				bool validHoveredEntity = m_PixelData != -1 && currentScene && currentScene->GetRegistry().valid((entt::entity)m_PixelData);
				m_HoveredEntity = validHoveredEntity ? Entity((entt::entity)m_PixelData, currentScene) : Entity();
			}
			else
			{
				m_HoveredEntity = Entity();
			}
		}

		// What only makes sense for one entity needs exactly one selected
		Entity selectedEntity = GetSingleSelected(*SceneManager::CurrentScene());

		// Preview Camera window
		if (selectedEntity && selectedEntity.HasComponent<CameraComponent>() && selectedEntity.HasComponent<TransformComponent>())
		{
			TransformComponent& transformComp = selectedEntity.GetComponent<TransformComponent>();

			CameraComponent& cameraComp = selectedEntity.GetComponent<CameraComponent>();
			Matrix4x4 view = Matrix4x4::Translate(transformComp.GetWorldPosition()) * Matrix4x4::Rotate(transformComp.GetWorldRotation());
			Matrix4x4 projection = cameraComp.camera.GetProjectionMatrix();
			m_CameraPreview->Bind();
			RenderCommand::Clear();
			Renderer::RenderScene(SceneManager::CurrentScene(), view, projection, m_CameraPreview);
			m_CameraPreview->UnBind();
		}

		// Debug render pass - draws gizmo overlays on top of the scene already rendered into
		// m_Framebuffer above, so this must load (not clear) the existing attachment contents.
		m_Framebuffer->Bind();
		RenderCommand::StartRenderPass();
		Renderer::BeginScene(m_CameraController.GetTransformMatrix(), m_CameraController.GetCamera()->GetProjectionMatrix());

		DrawSelectionOutlines(*SceneManager::CurrentScene());

		if (selectedEntity && selectedEntity.HasComponent<TransformComponent>() && selectedEntity.HasComponent<TilemapComponent>())
		{
			TransformComponent& transformComp = selectedEntity.GetComponent<TransformComponent>();

			TilemapComponent& tilemapComp = selectedEntity.GetComponent<TilemapComponent>();

			Colour gridLineColour(0.2f, 0.2f, 0.2f, 0.5f);
			switch (tilemapComp.orientation)
			{
			case TilemapComponent::Orientation::orthogonal:

				for (size_t i = 0; i < tilemapComp.tilesHigh + 1; i++)
				{
					Vector3f start(0.0f, -(float)i, 0.001f);
					Vector3f end((float)(tilemapComp.tilesWide), -(float)i, 0.001f);

					start = transformComp.GetWorldMatrix() * start;
					end = transformComp.GetWorldMatrix() * end;

					Renderer2D::DrawHairLine(start, end, gridLineColour, selectedEntity);
				}
				for (size_t i = 0; i < tilemapComp.tilesWide + 1; i++)
				{
					Vector3f start((float)i, 0.0f, 0.001f);
					Vector3f end((float)i, -(float)(tilemapComp.tilesHigh), 0.001f);

					start = transformComp.GetWorldMatrix() * start;
					end = transformComp.GetWorldMatrix() * end;

					Renderer2D::DrawHairLine(start, end, gridLineColour, selectedEntity);
				}
				break;
			case TilemapComponent::Orientation::isometric:
				for (uint32_t i = 0; i < tilemapComp.tilesHigh + 1; i++)
				{
					Vector2f startIso = tilemapComp.IsoToWorld(0, i);
					Vector2f endIso = tilemapComp.IsoToWorld(tilemapComp.tilesWide, i);
					Vector3f start(startIso.x, startIso.y, 0.001f);
					Vector3f end(endIso.x, endIso.y, 0.001f);

					start = transformComp.GetWorldMatrix() * start;
					end = transformComp.GetWorldMatrix() * end;

					Renderer2D::DrawHairLine(start, end, gridLineColour, selectedEntity);
				}
				for (uint32_t i = 0; i < tilemapComp.tilesWide + 1; i++)
				{
					Vector2f startIso = tilemapComp.IsoToWorld(i, 0);
					Vector2f endIso = tilemapComp.IsoToWorld(i, tilemapComp.tilesHigh);
					Vector3f start(startIso.x, startIso.y, 0.001f);
					Vector3f end(endIso.x, endIso.y, 0.001f);

					start = transformComp.GetWorldMatrix() * start;
					end = transformComp.GetWorldMatrix() * end;

					Renderer2D::DrawHairLine(start, end, gridLineColour, selectedEntity);
				}
				break;
			case TilemapComponent::Orientation::hexagonal:
			{
				Vector2f hexSize = tilemapComp.GetHexSize();
				float halfWidth = hexSize.x / 2.0f;
				float halfHeight = hexSize.y / 2.0f;
				float quarterWidth = halfWidth * 0.5f;

				std::vector<Vector2f> cornerOffsets = {
					{-halfWidth, 0.0f},                // Left
					{-quarterWidth, -halfHeight},      // Bottom-left
					{quarterWidth, -halfHeight},       // Bottom-right
					{halfWidth, 0.0f},                 // Right
					{quarterWidth, halfHeight},        // Top-right
					{-quarterWidth, halfHeight}        // Top-left
				};

				/*      5 ----- 4
					   /         \
					  /           \
					0 ------------ 3
					  \           /
					   \         /
					    1 ----- 2
				*/

				for (uint32_t r = 0; r < tilemapComp.tilesHigh; ++r)
				{
					for (uint32_t q = 0; q < tilemapComp.tilesWide; ++q)
					{
						Vector2f centerHex = tilemapComp.HexToWorld(q, r);

						std::vector<Vector3f> transformedCorners(cornerOffsets.size());

						for (size_t i = 0; i < cornerOffsets.size(); ++i)
						{
							Vector2f corner = centerHex + cornerOffsets[i];
							transformedCorners[i] = transformComp.GetWorldMatrix() * Vector3f(corner.x, corner.y, 0.001f);
						}

						for (size_t i : {0, 1, 2})
						{
							Renderer2D::DrawHairLine(transformedCorners[i], transformedCorners[i + 1], gridLineColour, selectedEntity);
						}

						if (q == tilemapComp.tilesWide - 1 || (q % 2 == 0 && r == 0))
						{
							Renderer2D::DrawHairLine(transformedCorners[3], transformedCorners[4], gridLineColour, selectedEntity);
						}

						if (r == 0)
						{
							Renderer2D::DrawHairLine(transformedCorners[4], transformedCorners[5], gridLineColour, selectedEntity);
						}

						if (q == 0 || (q % 2 == 0 && r == 0))
						{
							Renderer2D::DrawHairLine(transformedCorners[0], transformedCorners[5], gridLineColour, selectedEntity);
						}

					}
				}
				break;
			}
			case TilemapComponent::Orientation::staggered:
				//TODO: draw lines on staggered grid
				break;
			default:
				break;
			}

			m_TilemapEditor->SetTilemapEntity(selectedEntity);

			if (m_TilemapEditor->IsShown() && m_WindowHovered)
			{
				// Calculate which tilemap cell is hovered
				Matrix4x4 cameraViewMat = Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
				Matrix4x4 cameraProjectionMat = m_CameraController.GetCamera()->GetProjectionMatrix();
				Line3D ray = MathUtils::ComputeCameraRay(cameraViewMat, cameraProjectionMat, m_RelativeMousePosition, Vector2f(m_ViewportSize.x, m_ViewportSize.y));

				const Vector3f normal = transformComp.GetWorldRotation() * Vector3f(0.0f, 0.0f, 1.0f);
				Plane tilemapPlane(transformComp.GetWorldPosition(), normal);

				if (Vector3f position; Plane::PlaneLineIntersection(tilemapPlane, ray, transformComp.GetWorldPosition(), position))
				{
					m_TilemapEditor->OnRender(position);
				}
			}
		}
		else
		{
			m_TilemapEditor->Hide();
		}

		SceneManager::CurrentScene()->GetRegistry().view<TransformComponent, CameraComponent>().each(
			[](const auto entity, auto& transformComp, auto& cameraComp)
			{
				Matrix4x4 view = Matrix4x4::Translate(transformComp.GetWorldPosition()) * Matrix4x4::Rotate(transformComp.GetWorldRotation());
				Matrix4x4 projection = Matrix4x4::Inverse(cameraComp.camera.GetProjectionMatrix());

				Vector4f frontTopLeft_4 = Vector4f(-1.0f, 1.0f, 0.0f, 1.0f) * projection * view;
				Vector4f frontTopRight_4 = Vector4f(1.0f, 1.0f, 0.0f, 1.0f) * projection * view;
				Vector4f frontBottomLeft_4 = Vector4f(-1.0f, -1.0f, 0.0f, 1.0f) * projection * view;
				Vector4f frontBottomRight_4 = Vector4f(1.0f, -1.0f, 0.0f, 1.0f) * projection * view;

				Vector4f backTopLeft_4 = Vector4f(-1.0f, 1.0f, 1.0f, 1.0f) * projection * view;
				Vector4f backTopRight_4 = Vector4f(1.0f, 1.0f, 1.0f, 1.0f) * projection * view;
				Vector4f backBottomLeft_4 = Vector4f(-1.0f, -1.0f, 1.0f, 1.0f) * projection * view;
				Vector4f backBottomRight_4 = Vector4f(1.0f, -1.0f, 1.0f, 1.0f) * projection * view;

				Vector3f frontTopLeft = frontTopLeft_4.xyz() / frontTopLeft_4.w;
				Vector3f frontTopRight = frontTopRight_4.xyz() / frontTopRight_4.w;
				Vector3f frontBottomLeft = frontBottomLeft_4.xyz() / frontBottomLeft_4.w;
				Vector3f frontBottomRight = frontBottomRight_4.xyz() / frontBottomRight_4.w;

				Vector3f backTopLeft = backTopLeft_4.xyz() / backTopLeft_4.w;
				Vector3f backTopRight = backTopRight_4.xyz() / backTopRight_4.w;
				Vector3f backBottomLeft = backBottomLeft_4.xyz() / backBottomLeft_4.w;
				Vector3f backBottomRight = backBottomRight_4.xyz() / backBottomRight_4.w;

				Renderer2D::DrawHairLine(frontTopLeft, frontTopRight, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(frontTopRight, frontBottomRight, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(frontBottomRight, frontBottomLeft, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(frontBottomLeft, frontTopLeft, Colours::SILVER, (int)entity);

				Renderer2D::DrawHairLine(backTopLeft, backTopRight, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(backTopRight, backBottomRight, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(backBottomRight, backBottomLeft, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(backBottomLeft, backTopLeft, Colours::SILVER, (int)entity);

				Renderer2D::DrawHairLine(frontTopLeft, backTopLeft, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(frontTopRight, backTopRight, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(frontBottomRight, backBottomRight, Colours::SILVER, (int)entity);
				Renderer2D::DrawHairLine(frontBottomLeft, backBottomLeft, Colours::SILVER, (int)entity);
			});

		if (m_ShowLighting)
			DrawSelectedLightShapes(*SceneManager::CurrentScene());

		if (m_ShowBoundingBoxes)
			DrawBoundingBoxes();

		Renderer2D::FlushHairLines();

		if (m_ShowGrid)
		{
			if (m_Is2DMode)
			{
				Matrix4x4 gridTransform = Matrix4x4::Translate(Vector3f(m_CameraController.GetPosition().x, m_CameraController.GetPosition().y, 0.001f))
					* Matrix4x4::RotateX((float)PIDIV2);
				Renderer::Submit(m_GridMesh, gridTransform);
			}
			else
			{
				Renderer::Submit(m_GridMesh, Matrix4x4::Translate(Vector3f(m_CameraController.GetPosition().x, 0.0f, m_CameraController.GetPosition().z)));
			}
		}

		Renderer::EndScene();
		RenderCommand::EndRenderPass();
		m_Framebuffer->UnBind();
	}

	if (sceneState == SceneState::Simulate)
	{
		m_TilemapEditor->Hide();
		m_Framebuffer->Bind();
		RenderCommand::StartRenderPass();
		Renderer2D::BeginScene();
		SceneManager::CurrentScene()->GetRegistry().view<LuaScriptComponent>().each([](auto entity, auto& luaScriptComp)
			{
				luaScriptComp.OnDebugRender();
			});
		Renderer2D::EndScene();
		RenderCommand::EndRenderPass();
		m_Framebuffer->UnBind();
	}
	else if (sceneState == SceneState::Play)
	{
		m_TilemapEditor->Hide();
		m_Framebuffer->Bind();
		RenderCommand::StartRenderPass();
		// The scene camera, not the in-game UI's
		auto [view, projection] = SceneManager::CurrentScene()->GetPrimaryCameraViewProjection();
		Renderer::BeginScene(view, projection);
		SceneManager::CurrentScene()->GetRegistry().view<LuaScriptComponent>().each([](auto entity, auto& luaScriptComp)
			{
				luaScriptComp.OnDebugRender();
			});
		Renderer::EndScene();
		RenderCommand::EndRenderPass();
		m_Framebuffer->UnBind();
	}
}

std::string ViewportPanel::GetWindowName()
{
	std::string name = ICON_FA_BORDER_ALL" Viewport";
	const std::filesystem::path& scenePath = SceneManager::CurrentScene()->GetFilepath();
	if (!scenePath.empty())
		name += " | " + scenePath.stem().string();
	return name + s_WindowId;
}

void ViewportPanel::KeepOldLayoutPlace()
{
	if (m_CheckedOldLayout)
		return;
	m_CheckedOldLayout = true;

	// Takes the dock that a saved layout gives the old title, when the new ID has no settings yet
	if (ImGui::FindWindowByID(ImHashStr(s_WindowId)) || ImGui::FindWindowSettingsByID(ImHashStr(s_WindowId)))
		return;
	ImGuiWindowSettings* oldSettings = ImGui::FindWindowSettingsByID(ImHashStr(ICON_FA_BORDER_ALL" Viewport"));
	if (oldSettings && oldSettings->DockId)
		ImGui::SetNextWindowDockID(oldSettings->DockId);
}

void ViewportPanel::OnImGuiRender()
{
	PROFILE_FUNCTION();

	if (!*m_Show || !SceneManager::IsSceneLoaded())
	{
		return;
	}

	ImGuizmo::SetOrthographic(m_Is2DMode);
	ImGuizmo::BeginFrame();
	m_GizmoDrawn = false;

	ImGuiIO& io = ImGui::GetIO();
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_MenuBar;

	if (SceneManager::CurrentScene()->IsDirty() && SceneManager::GetSceneState() == SceneState::Edit)
		flags |= ImGuiWindowFlags_UnsavedDocument;

	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	bool shown;

	if (m_Fullscreen) {
		bool use_work_area = true;
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(use_work_area ? viewport->WorkPos : viewport->Pos);
		ImGui::SetNextWindowSize(use_work_area ? viewport->WorkSize : viewport->Size);
		flags |= ImGuiWindowFlags_NoDecoration;
		shown = ImGui::Begin("Viewport fullscreen", m_Show, flags);
	}
	else {
		ImGui::SetNextWindowSize(ImVec2(800, 800), ImGuiCond_FirstUseEver);
		KeepOldLayoutPlace();
		shown = ImGui::Begin(GetWindowName().c_str(), m_Show, flags);
	}

	if (shown)
	{
		if (ImGui::BeginMenuBar())
		{
			ImGui::PopStyleVar();
			bool selected = false;

			// Select ------------------------------------------------------------------------------
			selected = m_Operation == OperationMode::Select;
			if (!selected)
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

			if (ImGui::Button(ICON_FA_ARROW_POINTER))
				m_Operation = OperationMode::Select;

			if (!selected)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Select (Q)");

			// Move --------------------------------------------------------------------------------
			selected = m_Operation == OperationMode::Move;
			if (!selected)
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

			if (ImGui::Button(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT))
				m_Operation = OperationMode::Move;

			if (!selected)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Move (W)");

			// Rotate ------------------------------------------------------------------------------
			selected = m_Operation == OperationMode::Rotate;
			if (!selected)
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

			if (ImGui::Button(ICON_MDI_ROTATE_ORBIT))
				m_Operation = OperationMode::Rotate;

			if (!selected)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Rotate (E)");

			// Scale -------------------------------------------------------------------------------
			selected = m_Operation == OperationMode::Scale;
			if (!selected)
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

			if (ImGui::Button(ICON_MDI_RESIZE))
				m_Operation = OperationMode::Scale;

			if (!selected)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Scale (R)");

			// Universal -------------------------------------------------------------------------------
			selected = m_Operation == OperationMode::Universal;
			if (!selected)
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

			if (ImGui::Button(ICON_MDI_CROP_ROTATE))
				m_Operation = OperationMode::Universal;

			if (!selected)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Universal (T)");

			ImGui::Separator();
			if (m_Translation == TranslationMode::Local)
			{
				if (ImGui::Button(ICON_FA_CUBE))
					m_Translation = TranslationMode::World;
				ImGui::Tooltip("Local axes, from the active entity");
			}
			else
			{
				if (ImGui::Button(ICON_FA_EARTH_EUROPE))
					m_Translation = TranslationMode::Local;
				ImGui::Tooltip("World axes");
			}
			if (m_Pivot == GizmoTransform::Pivot::Centre)
			{
				if (ImGui::Button(ICON_FA_CROSSHAIRS))
					m_Pivot = GizmoTransform::Pivot::Active;
				ImGui::Tooltip("Pivot: the centre of the selection");
			}
			else
			{
				if (ImGui::Button(ICON_FA_LOCATION_DOT))
					m_Pivot = GizmoTransform::Pivot::Centre;
				ImGui::Tooltip("Pivot: the active entity");
			}
			ImGui::Separator();

			selected = m_Is2DMode;
			if (!selected)
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
			if (ImGui::Button("2D"))
			{
				m_Is2DMode = !m_Is2DMode;
				if (m_Is2DMode)
					m_GridAxis = 'z';
				else
					m_GridAxis = 'y';
				m_CameraController.SwitchCamera(!m_Is2DMode);
			}
			if (!selected)
				ImGui::PopStyleColor();

			ImGui::Separator();

			if (ImGui::BeginMenu("Show"))
			{
				if (ImGui::MenuItem("Collision", "", &m_ShowCollision))
					SceneManager::CurrentScene()->SetShowDebug(m_ShowCollision);
				ImGui::MenuItem("FPS", "", &m_ShowFrameRate);
				ImGui::MenuItem("Statistics", "", &m_ShowStats);
				ImGui::MenuItem("Bounding Boxes", "", &m_ShowBoundingBoxes);
				ImGui::MenuItem("Grid", "", &m_ShowGrid);
				ImGui::MenuItem("Shadows", "", &m_ShowShadows, false);
				ImGui::MenuItem("Lighting", "", &m_ShowLighting);
				ImGui::Tooltip("Light icons, and the shapes of the selected lights");
				ImGui::MenuItem("Reflections", "", &m_ShowReflections, false);

				ImGui::EndMenu();
			}

			// Named after the current mode
			if (ImGui::BeginMenu(m_ShadingMode == ViewportShadingMode::Lit ? "Lit###Shading" : "Unlit###Shading"))
			{
				if (ImGui::MenuItem("Lit", "", m_ShadingMode == ViewportShadingMode::Lit))
					m_ShadingMode = ViewportShadingMode::Lit;
				ImGui::Tooltip("Meshes lit by the scene's lights");
				if (ImGui::MenuItem("Unlit", "", m_ShadingMode == ViewportShadingMode::Unlit))
					m_ShadingMode = ViewportShadingMode::Unlit;
				ImGui::Tooltip("Meshes drawn without lighting, to check textures. The camera preview and Play stay lit");
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("View", !m_Is2DMode))
			{
				for (const AxisView& view : s_AxisViews)
				{
					if (ImGui::MenuItem(view.name))
						m_CameraController.SetView(view.pitch, view.yaw);
				}
				ImGui::EndMenu();
			}

			// Fullscreen, at the right-hand end
			const char* fullscreenIcon = m_Fullscreen ? ICON_FA_COMPRESS : ICON_FA_EXPAND;
			const float fullscreenWidth = ImGui::CalcTextSize(fullscreenIcon).x + ImGui::GetStyle().FramePadding.x * 2.0f;
			ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - fullscreenWidth - ImGui::GetStyle().ItemSpacing.x));
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
			if (ImGui::Button(fullscreenIcon))
				m_Fullscreen = !m_Fullscreen;
			ImGui::PopStyleColor();
#if defined(__APPLE__) || defined(__EMSCRIPTEN__)
			ImGui::Tooltip(m_Fullscreen ? "Exit Fullscreen (Shift + Space)" : "Fullscreen (Shift + Space)");
#else
			ImGui::Tooltip(m_Fullscreen ? "Exit Fullscreen (Shift + Space or F11)" : "Fullscreen (Shift + Space or F11)");
#endif

			ImGui::EndMenuBar();
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		}

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		ImVec2 topLeft = ImGui::GetCursorPos();
		m_WindowHovered = ImGui::IsWindowHovered();
		m_WindowFocussed = ImGui::IsWindowFocused();

		HandleKeyboardInputs();

		if (m_WindowHovered)
		{
			if (!Input::IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
			{
			}

			if (Input::IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) || Input::IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
			{
				ImGui::SetWindowFocus();
			}
		}

		if (m_WindowFocussed)
		{
			MainDockSpace::SetFocussedWindow(this);
		}

		ImVec2 panelSize = ImGui::GetContentRegionAvail();
		if (m_ViewportSize.x != panelSize.x || m_ViewportSize.y != panelSize.y)
		{
			m_ViewportSize = panelSize;
			m_CameraController.SetViewPortSize(Vector2f(m_ViewportSize.x, m_ViewportSize.y));
			m_CameraController.SetAspectRatio(m_ViewportSize.x / m_ViewportSize.y);
			SceneManager::CurrentScene()->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		}

		ImVec2 window_pos = ImGui::GetCursorScreenPos();

		ImGui::Image(m_Framebuffer->GetColourAttachment(), m_ViewportSize);
		ImGui::PopStyleVar(2);
		m_RightClickMenuOpen = false;
		if (ImGui::GetMouseDragDelta(ImGuiMouseButton_Right) == ImVec2(0.0f, 0.0f))
		{
			if (ImGui::BeginPopupContextItem("Viewport Right Click"))
			{
				m_RightClickMenuOpen = true;
				if (ImGui::MenuItem(ICON_FA_SCISSORS" Cut", ShortcutLabel("X").c_str(), nullptr, HasSelection()))
					Cut();
				if (ImGui::MenuItem(ICON_FA_COPY" Copy", ShortcutLabel("C").c_str(), nullptr, HasSelection()))
					Copy();
				if (ImGui::MenuItem(ICON_FA_PASTE" Paste", ShortcutLabel("V").c_str(), nullptr, ImGui::GetClipboardText() != nullptr))
					Paste();
				if (ImGui::MenuItem(ICON_FA_CLONE" Duplicate", ShortcutLabel("D").c_str(), nullptr, HasSelection()))
					Duplicate();
				if (ImGui::MenuItem(ICON_FA_TRASH_CAN" Delete", "Del", nullptr, HasSelection()))
					Delete();
				ImGui::EndPopup();
			}
		}

		ImVec2 mouse_pos = ImGui::GetMousePos();

		m_RelativeMousePosition = { mouse_pos.x - window_pos.x, mouse_pos.y - window_pos.y };
		if ((ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)))
		{
			// Clicks on a window overlapping the viewport start outside it, mouse look clears hover so counts as inside
			bool clickedViewport = m_WindowHovered || m_CursorDisabled;
			m_MousePositionBeginClick = clickedViewport ? m_RelativeMousePosition : Vector2f(-1.0f, -1.0f);
		}

		m_ViewportHovered = (m_WindowHovered
			&& m_RelativeMousePosition.x < m_ViewportSize.x && m_RelativeMousePosition.y < m_ViewportSize.y
			&& m_RelativeMousePosition.x > 0.0f && m_RelativeMousePosition.y > 0.0f)
			|| (Input::IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)
				&& m_MousePositionBeginClick.x < m_ViewportSize.x && m_MousePositionBeginClick.y < m_ViewportSize.y
				&& m_MousePositionBeginClick.x > 0.0f && m_MousePositionBeginClick.y > 0.0f);

		if (SceneManager::GetSceneState() == SceneState::Edit)
		{
			if (ImGui::BeginDragDropTarget())
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_AcceptPeekOnly))
				{
					std::filesystem::path* file = (std::filesystem::path*)payload->Data;

					if (ViewerManager::GetFileType(*file) == FileType::MESH)
					{
						if (ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_None))
						{
							std::string entityName = file->filename().string();
							entityName = entityName.substr(0, entityName.find_last_of('.'));
							Entity staticMeshEntity = SceneManager::CurrentScene()->CreateEntity(entityName);
							staticMeshEntity.AddComponent<TransformComponent>();

							StaticMeshComponent& staticMeshComp = staticMeshEntity.AddComponent<StaticMeshComponent>();

							staticMeshComp.SetMesh(AssetManager::GetAsset<StaticMesh>(FileUtils::RelativePath(*file, Application::GetOpenDocumentDirectory())));
							m_History->Push(*SceneManager::CurrentScene(), CreateScope<CreateEntitiesCommand>(std::vector<Entity>{ staticMeshEntity }));
						}
					}
					else if (file->extension() == ".tmx")
					{
						if (ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_None))
						{
							HistoryGroup group(*m_History, *SceneManager::CurrentScene(), "Import " + file->filename().string());
							std::vector<Entity> roots;
							ImportManager::ImportAsset(*file, file->stem(), &roots);
							m_History->Push(*SceneManager::CurrentScene(), CreateScope<CreateEntitiesCommand>(roots));
						}
					}
					else if (file->extension() == ".scene")
					{
						if (ImGui::AcceptDragDropPayload("Asset", ImGuiDragDropFlags_None))
						{
							Ref<Scene> scene = CreateRef<Scene>(*file);
							scene->Load();
							std::vector<Entity> roots = SceneManager::CurrentScene()->InstantiateScene(scene, Vector3f());
							m_History->Push(*SceneManager::CurrentScene(), CreateScope<CreateEntitiesCommand>(roots));
						}
					}
				}
				ImGui::EndDragDropTarget();
			}
		}

		if (SceneManager::GetSceneState() != SceneState::Play && SceneManager::GetSceneState() != SceneState::Pause)
		{
			ImGuizmo::PushID(0);
			ImGuizmo::SetDrawlist();
			// Gives ImGuizmo its window directly, not by the draw list's owner name
			ImGuizmo::SetAlternativeWindow(ImGui::GetCurrentWindow());
			ImGuizmo::SetRect(window_pos.x, window_pos.y, (float)panelSize.x, (float)panelSize.y);

			Matrix4x4 cameraViewMat = Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
			Matrix4x4 cameraProjectionMat = m_CameraController.GetCamera()->GetProjectionMatrix();
			cameraViewMat.Transpose();
			cameraProjectionMat.Transpose();

			// A double-click in the Hierarchy frames the whole selection
			if (m_HierarchyPanel->IsFocused())
			{
				FrameSelectedEntities();
				m_HierarchyPanel->HasFocused();
			}

			Scene& gizmoScene = *SceneManager::CurrentScene();
			Entity selectedEntity = GetSingleSelected(gizmoScene);

			// Under the gizmo, and ahead of the ID buffer for clicks
			if (m_ShowLighting)
				DrawSelectedLightArrows(gizmoScene, window_pos);
			Entity iconHovered = DrawIcons(gizmoScene, window_pos);
			if (iconHovered && m_ViewportHovered && !m_TilemapEditor->IsHovered())
				m_HoveredEntity = iconHovered;

			// Draw a camera preview if the one selected entity has a camera
			if (selectedEntity && selectedEntity.HasComponent<CameraComponent>() && selectedEntity.HasComponent<TransformComponent>())
			{
				ImVec2 cameraPreviewPosition = ImVec2(window_pos.x - ImGui::GetStyle().ItemSpacing.x - 1 + m_ViewportSize.x - m_CameraPreview->GetSpecification().width,
					window_pos.y - ImGui::GetStyle().ItemSpacing.y + m_ViewportSize.y - m_CameraPreview->GetSpecification().height - 24.0f);

				ImU32 color = ((ImU32)(ImGui::GetStyle().Colors[ImGuiCol_TitleBg].x * 255.0f)) |
					((ImU32)(ImGui::GetStyle().Colors[ImGuiCol_TitleBg].y * 255.0f) << 8) |
					((ImU32)(ImGui::GetStyle().Colors[ImGuiCol_TitleBg].z * 255.0f) << 16) |
					255 << 24;

				ImGui::GetWindowDrawList()->AddRectFilled(cameraPreviewPosition,
					ImVec2(cameraPreviewPosition.x + m_CameraPreview->GetSpecification().width + 2,
						cameraPreviewPosition.y + m_CameraPreview->GetSpecification().height + 24.0f),
					color, ImGui::GetStyle().WindowRounding);

				float cameraCursorPosition = topLeft.x - ImGui::GetStyle().ItemSpacing.x + m_ViewportSize.x - m_CameraPreview->GetSpecification().width;
				ImGui::SetCursorPos(ImVec2(cameraCursorPosition, topLeft.y - ImGui::GetStyle().ItemSpacing.y + m_ViewportSize.y - m_CameraPreview->GetSpecification().height - 21.0f));
				ImGui::Text(" %s", selectedEntity.GetName().c_str());
				ImGui::SetCursorPos(ImVec2(cameraCursorPosition, ImGui::GetCursorPosY()));
				ImGui::Image(m_CameraPreview->GetColourAttachment(), ImVec2((float)m_CameraPreview->GetSpecification().width, (float)m_CameraPreview->GetSpecification().height));
			}

			DrawGizmo(gizmoScene, cameraViewMat, cameraProjectionMat);

			m_WidgetHandleActive = false;
			// Widget handles edit one widget, so only with exactly one selected
			if (WidgetComponent* widgetComp = selectedEntity ? selectedEntity.TryGetComponent<WidgetComponent>() : nullptr)
			{
				// widgetComp->position/size are reference-resolution pixels (see SceneGraph::TraverseUI) -
				// this scale converts them to the screen pixels window_pos/m_ViewportSize are already in.
				// Anchor corners need no such conversion (they're 0-1 fractions of the parent already).
				// Assumes the selected widget is a direct Canvas child (parent size == the reference
				// canvas) - a widget nested under another widget's rect isn't precisely represented here.
				float viewportScaleX = m_ViewportSize.x / (float)WidgetComponent::s_referenceWidth;
				float viewportScaleY = m_ViewportSize.y / (float)WidgetComponent::s_referenceHeight;

				ImVec2 anchorTopLeft(m_ViewportSize.x * widgetComp->anchorLeft + window_pos.x, m_ViewportSize.y * widgetComp->anchorTop + window_pos.y);
				ImVec2 bottomLeft(m_ViewportSize.x * widgetComp->anchorLeft + window_pos.x, m_ViewportSize.y * widgetComp->anchorBottom + window_pos.y);
				ImVec2 bottomRight(m_ViewportSize.x * widgetComp->anchorRight + window_pos.x, m_ViewportSize.y * widgetComp->anchorBottom + window_pos.y);
				ImVec2 topRight(m_ViewportSize.x * widgetComp->anchorRight + window_pos.x, m_ViewportSize.y * widgetComp->anchorTop + window_pos.y);

				// Fixed width/height means the rendered size is literal screen pixels, not scaled like
				// everything else (see SceneGraph::UpdateUIWidgetTransform) - match that here too, or
				// these handles land wherever the un-fixed case would have put them.
				float renderWidth = widgetComp->fixedWidth ? widgetComp->size.x : widgetComp->size.x * viewportScaleX;
				float renderHeight = widgetComp->fixedHeight ? widgetComp->size.y : widgetComp->size.y * viewportScaleY;

				float rectLeft = window_pos.x + widgetComp->position.x * viewportScaleX;
				float rectTop = window_pos.y + widgetComp->position.y * viewportScaleY;
				float rectRight = rectLeft + renderWidth;
				float rectBottom = rectTop + renderHeight;

				ImVec2 leftMid(rectLeft, (rectTop + rectBottom) * 0.5f);
				ImVec2 topMid((rectLeft + rectRight) * 0.5f, rectTop);
				ImVec2 rightMid(rectRight, (rectTop + rectBottom) * 0.5f);
				ImVec2 bottomMid((rectLeft + rectRight) * 0.5f, rectBottom);

				ImDrawList* drawList = ImGui::GetWindowDrawList();

				auto drawHandle = [drawList](ImVec2 pos)
				{
					drawList->AddCircleFilled(pos, 4, IM_COL32(44, 44, 44, 255));
					drawList->AddCircleFilled(pos, 3, IM_COL32(255, 255, 255, 255));
				};

				// The step closes when the handle is let go
				auto beginWidgetEdit = [&]()
				{
					HistoryCommands::RecordComponent(*m_History, PropertyEdits::NewInteraction(), { selectedEntity },
						Reflection::TypeOf<WidgetComponent>());
				};

				auto trackHandle = [&]()
				{
					m_WidgetHandleActive |= ImGui::IsItemHovered() || ImGui::IsItemActive();
				};

				const float handleRadius = 6.0f;
				const ImVec2 handleSize(handleRadius * 2.0f, handleRadius * 2.0f);

				// Corner handles drag the anchor point they sit on (both axes at once).
				struct CornerHandle { const char* id; ImVec2 pos; bool left, top; };
				CornerHandle corners[] = {
					{ "anchor_tl", anchorTopLeft, true, true },
					{ "anchor_bl", bottomLeft, true, false },
					{ "anchor_br", bottomRight, false, false },
					{ "anchor_tr", topRight, false, true },
				};
				for (CornerHandle& corner : corners)
				{
					ImGui::PushID(corner.id);
					ImGui::SetCursorScreenPos(ImVec2(corner.pos.x - handleRadius, corner.pos.y - handleRadius));
					ImGui::InvisibleButton(corner.id, handleSize);
					if (ImGui::IsItemActivated())
						beginWidgetEdit();
					if (ImGui::IsItemActive())
					{
						ImVec2 mousePos = ImGui::GetMousePos();
						float fractionX = std::clamp((mousePos.x - window_pos.x) / m_ViewportSize.x, 0.0f, 1.0f);
						float fractionY = std::clamp((mousePos.y - window_pos.y) / m_ViewportSize.y, 0.0f, 1.0f);
						if (corner.left)
							widgetComp->SetAnchorLeft(fractionX);
						else
							widgetComp->SetAnchorRight(fractionX);
						if (corner.top)
							widgetComp->SetAnchorTop(fractionY);
						else
							widgetComp->SetAnchorBottom(fractionY);
					}
					trackHandle();
					ImGui::PopID();
				}

				// Edge handles: the near edge (left/top) always drags margin; the far edge (right/bottom)
				// resizes directly when fixedWidth/fixedHeight, otherwise drags the opposite margin -
				// matches which fields SceneGraph::UpdateUIWidgetTransform actually reads for each mode.
				// All margin/size values passed to the Set* setters are reference-resolution pixels,
				// matching WidgetComponent's own formulas - screen-space mouse deltas are converted to
				// reference space (divide by viewportScale) before being handed to a setter.
				ImGui::PushID("margin_left");
				ImGui::SetCursorScreenPos(ImVec2(leftMid.x - handleRadius, leftMid.y - handleRadius));
				ImGui::InvisibleButton("margin_left", handleSize);
				if (ImGui::IsItemActivated())
					beginWidgetEdit();
				if (ImGui::IsItemActive())
				{
					float desiredLeftRef = (ImGui::GetMousePos().x - window_pos.x) / viewportScaleX;
					widgetComp->SetMarginLeft(desiredLeftRef - (float)WidgetComponent::s_referenceWidth * widgetComp->anchorLeft);
				}
				trackHandle();
				ImGui::PopID();

				ImGui::PushID("margin_top");
				ImGui::SetCursorScreenPos(ImVec2(topMid.x - handleRadius, topMid.y - handleRadius));
				ImGui::InvisibleButton("margin_top", handleSize);
				if (ImGui::IsItemActivated())
					beginWidgetEdit();
				if (ImGui::IsItemActive())
				{
					float desiredTopRef = (ImGui::GetMousePos().y - window_pos.y) / viewportScaleY;
					widgetComp->SetMarginTop(desiredTopRef - (float)WidgetComponent::s_referenceHeight * widgetComp->anchorTop);
				}
				trackHandle();
				ImGui::PopID();

				ImGui::PushID("margin_right");
				ImGui::SetCursorScreenPos(ImVec2(rightMid.x - handleRadius, rightMid.y - handleRadius));
				ImGui::InvisibleButton("margin_right", handleSize);
				if (ImGui::IsItemActivated())
					beginWidgetEdit();
				if (ImGui::IsItemActive())
				{
					if (widgetComp->fixedWidth)
						// Fixed size is literal screen pixels - no reference-space conversion here.
						widgetComp->SetSizeX(std::max(1.0f, ImGui::GetMousePos().x - rectLeft));
					else
					{
						float desiredRightRef = (ImGui::GetMousePos().x - window_pos.x) / viewportScaleX;
						widgetComp->SetMarginRight(desiredRightRef - (float)WidgetComponent::s_referenceWidth * widgetComp->anchorRight);
					}
				}
				trackHandle();
				ImGui::PopID();

				ImGui::PushID("margin_bottom");
				ImGui::SetCursorScreenPos(ImVec2(bottomMid.x - handleRadius, bottomMid.y - handleRadius));
				ImGui::InvisibleButton("margin_bottom", handleSize);
				if (ImGui::IsItemActivated())
					beginWidgetEdit();
				if (ImGui::IsItemActive())
				{
					if (widgetComp->fixedHeight)
						// Fixed size is literal screen pixels - no reference-space conversion here.
						widgetComp->SetSizeY(std::max(1.0f, ImGui::GetMousePos().y - rectTop));
					else
					{
						float desiredBottomRef = (ImGui::GetMousePos().y - window_pos.y) / viewportScaleY;
						widgetComp->SetMarginBottom(desiredBottomRef - (float)WidgetComponent::s_referenceHeight * widgetComp->anchorBottom);
					}
				}
				trackHandle();
				ImGui::PopID();

				drawHandle(anchorTopLeft);
				drawHandle(bottomLeft);
				drawHandle(bottomRight);
				drawHandle(topRight);
				drawHandle(leftMid);
				drawHandle(topMid);
				drawHandle(rightMid);
				drawHandle(bottomMid);
			}

			if (selectedEntity)
			{
				const Matrix4x4 view = Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
				const Matrix4x4 projection = m_CameraController.GetCamera()->GetProjectionMatrix();
				m_WidgetHandleActive |= DrawColliderPointHandles(selectedEntity, *m_History, view, projection, window_pos,
					Vector2f(m_ViewportSize.x, m_ViewportSize.y));
			}
			ImGuizmo::PopID();
		}

		ImVec2 statsBoxPosition = ImVec2(topLeft.x + ImGui::GetStyle().ItemSpacing.x, topLeft.y + ImGui::GetStyle().ItemSpacing.y);
		ImGui::SetCursorPos(statsBoxPosition);
		if (m_ShowFrameRate)
		{
			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(window_pos.x + ImGui::GetStyle().ItemSpacing.x, window_pos.y + ImGui::GetStyle().ItemSpacing.y), ImVec2(window_pos.x + 50, window_pos.y + 24), IM_COL32(0, 0, 0, 30), 3.0f);
			ImGui::Text("%.1f", io.Framerate);
		}

		HandleSelectionMouse(*SceneManager::CurrentScene(), window_pos);

		if (m_ShowStats)
		{
			char statsLines[11][32];
			snprintf(statsLines[0], sizeof(statsLines[0]), "Draw Calls: %i", Renderer2D::GetStats().drawCalls + Renderer::GetStats().drawCalls);
			snprintf(statsLines[1], sizeof(statsLines[1]), "Quad Count: %i", Renderer2D::GetStats().quadCount);
			snprintf(statsLines[2], sizeof(statsLines[2]), "Culled Quads: %i", Renderer2D::GetStats().culledQuadCount);
			snprintf(statsLines[3], sizeof(statsLines[3]), "Line Count: %i", Renderer2D::GetStats().lineCount);
			snprintf(statsLines[4], sizeof(statsLines[4]), "Hair Line Count: %i", Renderer2D::GetStats().hairLineCount);
			snprintf(statsLines[5], sizeof(statsLines[5]), "Culled Hair Lines: %i", Renderer2D::GetStats().culledHairLineCount);
			snprintf(statsLines[6], sizeof(statsLines[6]), "Mesh Count: %i", Renderer::GetStats().meshCount);
			snprintf(statsLines[7], sizeof(statsLines[7]), "Culled Meshes: %i", Renderer::GetStats().culledMeshCount);
			snprintf(statsLines[8], sizeof(statsLines[8]), "Culled Strings: %i", Renderer2D::GetStats().culledStringCount);
			snprintf(statsLines[9], sizeof(statsLines[9]), "Lights In View: %u", m_LightsInView);
			snprintf(statsLines[10], sizeof(statsLines[10]), "Lights Drawn: %u", m_LightsDrawn);

			ImVec2 statsBoxSize(0.0f, 0.0f);
			for (const char* line : statsLines)
			{
				ImVec2 lineSize = ImGui::CalcTextSize(line);
				statsBoxSize.x = std::max(statsBoxSize.x, lineSize.x);
				statsBoxSize.y += ImGui::GetTextLineHeightWithSpacing();
			}

			float statsBoxStartY = window_pos.y + ImGui::GetStyle().ItemSpacing.y;
			if (m_ShowFrameRate)
				statsBoxStartY += ImGui::GetTextLineHeightWithSpacing();

			ImVec2 padding = ImGui::GetStyle().ItemSpacing;
			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(window_pos.x, statsBoxStartY),
				ImVec2(window_pos.x + statsBoxSize.x + padding.x * 2.0f, statsBoxStartY + statsBoxSize.y), IM_COL32(0, 0, 0, 30), 3.0f);

			for (const char* line : statsLines)
				ImGui::Text("%s", line);
		}

		Renderer2D::ResetStats();
		Renderer::ResetStats();
	}
	if (!shown)
		ImGui::PopStyleVar();
	ImGui::End();
}

void ViewportPanel::OnEvent(Event& event)
{
	EventDispatcher dispatcher(event);
	dispatcher.Dispatch<SceneChangedEvent>([&](SceneChangedEvent& event) {
		SceneManager::CurrentScene()->SetShowDebug(m_ShowCollision);
		if (m_ViewportSize.x > 0.0f && m_ViewportSize.y > 0.0f)
			SceneManager::CurrentScene()->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);

		m_CameraController.SetPosition(Vector3f());
		return false;
		});
}

void ViewportPanel::Copy()
{
	m_HierarchyPanel->Copy();
}

void ViewportPanel::Cut()
{
	m_HierarchyPanel->Cut();
}

void ViewportPanel::Paste()
{
	m_HierarchyPanel->Paste();
}

void ViewportPanel::Duplicate()
{
	m_HierarchyPanel->Duplicate();
}

void ViewportPanel::Delete()
{
	m_HierarchyPanel->Delete();
}

void ViewportPanel::SelectAll()
{
	m_HierarchyPanel->SelectAll();
}

void ViewportPanel::SelectNone()
{
	m_HierarchyPanel->SelectNone();
}

void ViewportPanel::InvertSelection()
{
	m_HierarchyPanel->InvertSelection();
}

bool ViewportPanel::HasSelection() const
{
	return m_HierarchyPanel->HasSelection();
}

void ViewportPanel::HandleKeyboardInputs()
{
	ImGuiIO& io = ImGui::GetIO();
	auto shift = io.KeyShift;
	auto ctrl = io.KeyCtrl;
	auto alt = io.KeyAlt;

	// While box selecting, Escape cancels the box instead
	if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !m_BoxSelecting)
	{
		SceneManager::ChangeSceneState(SceneState::Edit);
	}

	// Shift + Space is left to the game in play mode; F11 is taken by macOS and browsers
	const bool shiftSpace = m_WindowHovered && shift && !ctrl && !alt && !io.WantTextInput
		&& SceneManager::GetSceneState() != SceneState::Play && ImGui::IsKeyPressed(ImGuiKey_Space, false);
	if (shiftSpace || ImGui::IsKeyPressed(ImGuiKey_F11, false))
	{
		m_Fullscreen = !m_Fullscreen;
	}

	if (SceneManager::GetSceneState() == SceneState::Play) {
		if (shift && ImGui::IsKeyPressed(ImGuiKey_Tab))
		{
			Application::GetWindow()->EnableCursor();
			io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
			io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		}
	}
	else if (alt && ImGui::IsKeyPressed(ImGuiKey_P))
	{
		SceneManager::ChangeSceneState(SceneState::Play);
	}

	if (m_WindowHovered && !ImGui::IsAnyMouseDown())
	{
		if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_Q))
			m_Operation = OperationMode::Select;
		else if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_W))
			m_Operation = OperationMode::Move;
		else if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_E))
			m_Operation = OperationMode::Rotate;
		else if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_R))
			m_Operation = OperationMode::Scale;
		else if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_T))
			m_Operation = OperationMode::Universal;
		else if (!ctrl && !shift && !alt && ImGui::IsKeyPressed(ImGuiKey_F) && SceneManager::GetSceneState() != SceneState::Play)
			FrameSelectedEntities();
		else if (!ctrl && !shift && !alt && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_H) && SceneManager::GetSceneState() != SceneState::Play)
			m_HierarchyPanel->ToggleHidden();
	}
}

/* ------------------------------------------------------------------------------------------------------------------ */

void ViewportPanel::DrawColliderOutlines(Entity entity)
{
	TransformComponent& transformComp = entity.GetComponent<TransformComponent>();

	if (entity.HasComponent<CircleCollider2DComponent>())
	{
		CircleCollider2DComponent& circleComp = entity.GetComponent<CircleCollider2DComponent>();

		float scale = circleComp.radius * std::max(transformComp.GetScale().x, transformComp.GetScale().y);

		Matrix4x4 transform = transformComp.GetParentMatrix()
			* Matrix4x4::Translate(transformComp.GetPosition())
			* Matrix4x4::RotateZ(transformComp.GetAngle2D())
			* Matrix4x4::Translate(Vector3f(circleComp.offset.x, circleComp.offset.y, 0.001f))
			* Matrix4x4::Scale(Vector3f(scale, scale, 1.0f));

		Renderer2D::DrawHairLineCircle(transform, 60, Colours::LIME_GREEN, entity);
	}

	if (entity.HasComponent<BoxCollider2DComponent>())
	{
		BoxCollider2DComponent& boxComp = entity.GetComponent<BoxCollider2DComponent>();

		Matrix4x4 transform = transformComp.GetParentMatrix()
			* Matrix4x4::Translate(transformComp.GetPosition())
			* Matrix4x4::RotateZ(transformComp.GetAngle2D())
			* Matrix4x4::Translate(Vector3f(boxComp.offset.x, boxComp.offset.y, 0.001f))
			* Matrix4x4::Scale(Vector3f(boxComp.size.x * transformComp.GetScale().x * 2, boxComp.size.y * transformComp.GetScale().y * 2, 1.0f));

		Renderer2D::DrawHairLineRect(transform, Colours::LIME_GREEN, entity);
	}

	if (entity.HasComponent<PolygonCollider2DComponent>())
	{
		PolygonCollider2DComponent& polygonComp = entity.GetComponent<PolygonCollider2DComponent>();

		std::vector<Vector3f> vertices;
		vertices.reserve(polygonComp.vertices.size());

		for (Vector2f& vertex : polygonComp.vertices)
		{
			Matrix4x4 transform = transformComp.GetParentMatrix()
				* Matrix4x4::Translate(transformComp.GetPosition())
				* Matrix4x4::RotateZ(transformComp.GetAngle2D())
				* Matrix4x4::Translate(Vector3f(polygonComp.offset.x + vertex.x * transformComp.GetScale().x,
					polygonComp.offset.y + vertex.y * transformComp.GetScale().y, 0.001f));
			vertices.push_back(transform * Vector3f());
		}

		Renderer2D::DrawHairLinePolygon(vertices, Colours::LIME_GREEN, entity);
	}

	if (entity.HasComponent<CapsuleCollider2DComponent>())
	{
		CapsuleCollider2DComponent& capsuleComp = entity.GetComponent<CapsuleCollider2DComponent>();
		Matrix4x4 transform = transformComp.GetParentMatrix()
			* Matrix4x4::Translate(transformComp.GetPosition())
			* Matrix4x4::RotateZ(transformComp.GetAngle2D())
			* Matrix4x4::Translate(Vector3f(capsuleComp.offset.x, capsuleComp.offset.y, 0.001f));
		float scaledradius;
		float halfHeight;
		if (capsuleComp.direction == CapsuleCollider2DComponent::Direction::Horizontal)
		{
			scaledradius = abs(capsuleComp.radius * transformComp.GetScale().y);
			halfHeight = abs((capsuleComp.height * transformComp.GetScale().x) / 2.0f);
			transform = transform * Matrix4x4::RotateZ((float)PIDIV2);
		}
		else
		{
			scaledradius = abs(capsuleComp.radius * transformComp.GetScale().x);
			halfHeight = abs((capsuleComp.height * transformComp.GetScale().y) / 2.0f);
		}

		if (halfHeight > scaledradius)
		{
			Matrix4x4 topArcTransform = transform
				* Matrix4x4::Translate(Vector3f(0.0f, halfHeight - scaledradius, 0.0f))
				* Matrix4x4::Scale(Vector3f(scaledradius, scaledradius, 1.0f));
			Renderer2D::DrawHairLineArc(topArcTransform, (float)DegToRad(270), (float)DegToRad(90), 30U, Colours::LIME_GREEN, entity);

			Matrix4x4 bottomArcTransform = transform
				* Matrix4x4::Translate(Vector3f(0.0f, -(halfHeight - scaledradius), 0.0f))
				* Matrix4x4::Scale(Vector3f(scaledradius, scaledradius, 1.0f));
			Renderer2D::DrawHairLineArc(bottomArcTransform, (float)DegToRad(90), (float)DegToRad(270), 30U, Colours::LIME_GREEN, entity);

			Vector3f leftStart = transform * Vector3f(-scaledradius, -(halfHeight - scaledradius), 0.0f);
			Vector3f leftEnd = transform * Vector3f(-scaledradius, halfHeight - scaledradius, 0.0f);
			Renderer2D::DrawHairLine(leftStart, leftEnd, Colours::LIME_GREEN, entity);

			Vector3f rightStart = transform * Vector3f(scaledradius, -(halfHeight - scaledradius), 0.0f);
			Vector3f rightEnd = transform * Vector3f(scaledradius, halfHeight - scaledradius, 0.0f);
			Renderer2D::DrawHairLine(rightStart, rightEnd, Colours::LIME_GREEN, entity);
		}
		else
		{
			Matrix4x4 circleTransform = transform * Matrix4x4::Scale(Vector3f(scaledradius, scaledradius, 1.0f));
			Renderer2D::DrawHairLineCircle(circleTransform, 60U, Colours::LIME_GREEN, entity);
		}
	}

	if (entity.HasComponent<EdgeCollider2DComponent>())
	{
		EdgeCollider2DComponent& edgeComp = entity.GetComponent<EdgeCollider2DComponent>();
		const Vector3f& scale = transformComp.GetScale();
		const Matrix4x4 transform = transformComp.GetParentMatrix()
			* Matrix4x4::Translate(transformComp.GetPosition())
			* Matrix4x4::RotateZ(transformComp.GetAngle2D());

		std::vector<Vector3f> points;
		points.reserve(edgeComp.points.size());
		for (const Vector2f& point : edgeComp.points)
			points.push_back(transform * Vector3f(edgeComp.offset.x + point.x * scale.x, edgeComp.offset.y + point.y * scale.y, 0.001f));

		// A tick on the side bodies collide from, the left of each edge unless the entity is mirrored
		const float side = scale.x * scale.y < 0.0f ? -1.0f : 1.0f;
		const size_t edgeCount = edgeComp.loop && points.size() > 2 ? points.size() : (points.empty() ? 0 : points.size() - 1);
		for (size_t i = 0; i < edgeCount; ++i)
		{
			const Vector3f& start = points[i];
			const Vector3f& end = points[(i + 1) % points.size()];
			Renderer2D::DrawHairLine(start, end, Colours::LIME_GREEN, entity);

			const Vector3f along = end - start;
			const float length = std::sqrt(along.x * along.x + along.y * along.y);
			if (length <= 0.0f)
				continue;
			const float tickLength = std::min(0.25f, 0.2f * length);
			const Vector3f middle = start + along * 0.5f;
			const Vector3f normal(-along.y / length * side, along.x / length * side, 0.0f);
			Renderer2D::DrawHairLine(middle, middle + normal * tickLength, Colours::LIME_GREEN, entity);
		}
	}
}

BoundingBox ViewportPanel::GetLocalBounds(Entity entity) const
{
	if (entity.HasComponent<SpriteComponent, AnimatedSpriteComponent, CircleRendererComponent>())
		return BoundingBox(Vector3f(-0.5f, -0.5f, 0.0f), Vector3f(0.5f, 0.5f, 0.0f));

	if (auto comp = entity.TryGetComponent<StaticMeshComponent>(); comp && comp->mesh && comp->mesh->GetMesh())
		return comp->mesh->GetBounds();
	if (auto comp = entity.TryGetComponent<PrimitiveComponent>(); comp && comp->mesh)
		return comp->mesh->GetBounds();
	if (auto comp = entity.TryGetComponent<TilemapComponent>(); comp && comp->mesh)
		return comp->mesh->GetBounds();
	if (auto comp = entity.TryGetComponent<TextComponent>(); comp && comp->GetBounds().IsValid())
		return comp->GetBounds();

	if (auto boxColliderComp = entity.TryGetComponent<BoxCollider2DComponent>())
	{
		const TransformComponent& transformComp = entity.GetComponent<TransformComponent>();
		Vector3f offset(boxColliderComp->offset.x / transformComp.GetScale().x, boxColliderComp->offset.y / transformComp.GetScale().y, 0.0f);
		Vector3f halfSize(boxColliderComp->size.x, boxColliderComp->size.y, 0.0f);
		return BoundingBox(offset - halfSize, offset + halfSize);
	}

	return BoundingBox(Vector3f(), Vector3f());
}

static void DrawBox(const BoundingBox& box, const Matrix4x4& transform, const Colour& colour, int entityId)
{
	// Skipped whole when off screen, before any of its edges are worked out
	if (!box.IsValid() || !Renderer::GetFrustum().Intersects(box, transform))
		return;

	Vector3f min = box.Min();
	Vector3f max = box.Max();

	// Bit 0, 1 and 2 of a corner's index pick max over min for x, y and z
	Vector3f corners[8];
	for (int i = 0; i < 8; ++i)
		corners[i] = transform * Vector3f((i & 1) ? max.x : min.x, (i & 2) ? max.y : min.y, (i & 4) ? max.z : min.z);

	// Each edge joins two corners that differ in exactly one bit
	for (int i = 0; i < 8; ++i)
	{
		for (int bit : { 1, 2, 4 })
		{
			if (!(i & bit))
				Renderer2D::DrawHairLine(corners[i], corners[i | bit], colour, entityId);
		}
	}
}

void ViewportPanel::DrawBoundingBoxes()
{
	const Colour boxColour = Colours::YELLOW;
	Scene* scene = SceneManager::CurrentScene();

	scene->GetRegistry().view<TransformComponent>().each([this, scene, &boxColour](const auto entityHandle, auto& transformComp)
		{
			Entity entity(entityHandle, scene);
			const Matrix4x4& transform = transformComp.GetWorldMatrix();

			if (auto staticMeshComp = entity.TryGetComponent<StaticMeshComponent>(); staticMeshComp && staticMeshComp->mesh && staticMeshComp->mesh->GetMesh())
			{
				for (const Submesh& submesh : staticMeshComp->mesh->GetMesh()->GetSubmeshes())
					DrawBox(submesh.boundingBox, transform * submesh.transform, boxColour, (int)entityHandle);
			}
			else if (entity.HasComponent<PrimitiveComponent, TilemapComponent, SpriteComponent, AnimatedSpriteComponent, CircleRendererComponent, TextComponent>())
			{
				DrawBox(GetLocalBounds(entity), transform, boxColour, (int)entityHandle);
			}
		});
}

Entity ViewportPanel::GetSingleSelected(Scene& scene) const
{
	return m_Selection->Count() == 1 ? m_Selection->GetActiveEntity(scene) : Entity();
}

// Grows each side of a box that has size by one screen pixel, so the outline sits just outside the edges
static BoundingBox GrowByPixel(const BoundingBox& box, const Matrix4x4& transform, const Matrix4x4& viewProjection, float pixelAtUnitDepth)
{
	const Vector3f min = box.Min();
	const Vector3f max = box.Max();
	const Vector4f clip = viewProjection * Vector4f(transform * ((min + max) * 0.5f), 1.0f);
	if (clip.w <= 1e-6f)
		return box;

	const float pixel = clip.w * pixelAtUnitDepth;
	Vector3f grow;
	for (int axis = 0; axis < 3; ++axis)
	{
		const float axisScale = Vector3f(transform.m[0][axis], transform.m[1][axis], transform.m[2][axis]).Magnitude();
		if (max[axis] > min[axis] && axisScale > 1e-6f)
			grow[axis] = pixel / axisScale;
	}
	return BoundingBox(min - grow, max + grow);
}

void ViewportPanel::DrawSelectionOutlines(Scene& scene)
{
	const Colour selectedColour(1.0f, 0.55f, 0.1f, 0.6f);
	const Colour activeColour(1.0f, 0.75f, 0.3f, 1.0f);
	const Uuid active = m_Selection->GetActive();

	const Matrix4x4 projection = m_CameraController.GetCamera()->GetProjectionMatrix();
	const Matrix4x4 viewProjection = projection * Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
	// World size of one pixel at a clip w of one
	const float pixelAtUnitDepth = (m_ViewportSize.y > 0.0f && projection.m[1][1] != 0.0f) ? 2.0f / (std::abs(projection.m[1][1]) * m_ViewportSize.y) : 0.0f;

	for (Entity entity : m_Selection->Resolve(scene))
	{
		const TransformComponent* transformComp = entity.TryGetComponent<TransformComponent>();
		if (!transformComp)
			continue;

		const Colour& colour = entity.GetID() == active ? activeColour : selectedColour;
		const Matrix4x4& transform = transformComp->GetWorldMatrix();
		const int entityId = (int)entity.GetHandle();
		if (auto staticMeshComp = entity.TryGetComponent<StaticMeshComponent>(); staticMeshComp && staticMeshComp->mesh && staticMeshComp->mesh->GetMesh())
		{
			for (const Submesh& submesh : staticMeshComp->mesh->GetMesh()->GetSubmeshes())
			{
				const Matrix4x4 submeshTransform = transform * submesh.transform;
				DrawBox(GrowByPixel(submesh.boundingBox, submeshTransform, viewProjection, pixelAtUnitDepth), submeshTransform, colour, entityId);
			}
		}
		else
		{
			// Entities with no bounds have nothing to outline
			const BoundingBox bounds = GetLocalBounds(entity);
			if (!(bounds.Min() == bounds.Max()))
				DrawBox(GrowByPixel(bounds, transform, viewProjection, pixelAtUnitDepth), transform, colour, entityId);
		}

		DrawColliderOutlines(entity);
		DrawJointGizmos(entity);
	}
}

std::vector<Uuid> ViewportPanel::BoxSelectHits(Scene& scene, const Vector2f& corner, const Vector2f& otherCorner)
{
	const BoxSelect::Rect rect = BoxSelect::FromPixels(corner, otherCorner, Vector2f(m_ViewportSize.x, m_ViewportSize.y));
	const BoxSelect::Tester tester(m_CameraController.GetCamera()->GetProjectionMatrix(), Matrix4x4::Inverse(m_CameraController.GetTransformMatrix()), rect);

	// Hierarchy order, so the last hit is the lowest in the Hierarchy
	std::vector<Uuid> hits;
	entt::registry& registry = scene.GetRegistry();
	for (Entity entity : HistoryCommands::AllInHierarchyOrder(scene))
	{
		const TransformComponent* transformComp = entity.TryGetComponent<TransformComponent>();
		if (!transformComp || registry.all_of<HiddenInHierarchyMarker>(entity.GetHandle()))
			continue;

		const Matrix4x4& transform = transformComp->GetWorldMatrix();
		bool touches = false;
		if (auto staticMeshComp = entity.TryGetComponent<StaticMeshComponent>(); staticMeshComp && staticMeshComp->mesh && staticMeshComp->mesh->GetMesh())
		{
			for (const Submesh& submesh : staticMeshComp->mesh->GetMesh()->GetSubmeshes())
				touches = touches || tester.Touches(submesh.boundingBox, transform * submesh.transform);
		}
		else
		{
			// No bounds is a box of no size at the entity's position
			touches = tester.Touches(GetLocalBounds(entity), transform);
		}

		if (touches)
			hits.push_back(entity.GetID());
	}
	return hits;
}

void ViewportPanel::HandleSelectionMouse(Scene& scene, const ImVec2& windowPos)
{
	const SceneState sceneState = SceneManager::GetSceneState();
	if (sceneState != SceneState::Simulate)
	{
		EndMouseDrag();
		EndGizmoDrags();
	}
	if (sceneState != SceneState::Edit && sceneState != SceneState::Simulate && sceneState != SceneState::SimulatePause)
	{
		m_SelectPressed = m_BoxSelecting = false;
		return;
	}

	// A press on the gizmo, a widget handle, the tilemap being painted or a menu is theirs
	if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		const bool overGizmo = m_GizmoDrawn && (ImGuizmo::IsUsing() || ImGuizmo::IsOver());
		m_SelectPressed = m_ViewportHovered && !overGizmo && !m_WidgetHandleActive && !m_RightClickMenuOpen
			&& !m_TilemapEditor->IsHovered() && !m_CursorDisabled;
		m_SelectPressPosition = m_RelativeMousePosition;
		m_SelectPressShift = ImGui::GetIO().KeyShift;
		m_SelectPressCtrl = ImGui::GetIO().KeyCtrl;
		m_BoxSelecting = false;

		m_DragBody = PhysicsBodyHandle();
		PhysicsEngine2D* engine = SimulationEngine();
		if (m_SelectPressed && engine && sceneState == SceneState::Simulate)
		{
			m_DragGrabPoint = MouseWorldPoint();
			m_DragBody = engine->FindDynamicBody(m_DragGrabPoint);
		}
	}

	// A right-click on an unselected entity selects it for the context menu; on a selected one it keeps the selection
	if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && m_ViewportHovered && m_RelativeMousePosition == m_MousePositionBeginClick
		&& m_HoveredEntity.BelongsToScene(&scene) && !m_Selection->Contains(m_HoveredEntity.GetID()))
	{
		m_Selection->Select(m_HoveredEntity.GetID());
	}

	if (!m_SelectPressed)
		return;

	// Moving further than this turns the press into a body drag or a box select
	const float dragThreshold = 4.0f;
	if (!m_BoxSelecting && !m_DragJoint && ImGui::IsMouseDown(ImGuiMouseButton_Left)
		&& (m_RelativeMousePosition - m_SelectPressPosition).SqrMagnitude() > dragThreshold * dragThreshold)
	{
		PhysicsEngine2D* engine = SimulationEngine();
		if (engine && m_DragBody)
			m_DragJoint = engine->CreateDragJoint(m_DragBody, m_DragGrabPoint);
		if (!m_DragJoint)
		{
			m_BoxSelecting = true;
			m_SelectionBeforeBox = m_Selection->Capture();
		}
	}

	if (m_DragJoint)
	{
		PhysicsEngine2D* engine = SimulationEngine();
		if (engine && ImGui::IsMouseDown(ImGuiMouseButton_Left))
			engine->SetDragTarget(m_DragJoint, MouseWorldPoint());
		else
		{
			EndMouseDrag();
			m_SelectPressed = false;
		}
		return;
	}

	if (m_BoxSelecting)
	{
		if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		{
			m_Selection->SetAll(m_SelectionBeforeBox.ids, m_SelectionBeforeBox.active);
			m_SelectPressed = m_BoxSelecting = false;
			return;
		}

		// Live, so the outlines show what will be selected
		const std::vector<Uuid> hits = BoxSelectHits(scene, m_SelectPressPosition, m_RelativeMousePosition);
		std::vector<Uuid> ids;
		Uuid active = m_SelectionBeforeBox.active;
		if (m_SelectPressCtrl)
		{
			for (const Uuid& id : m_SelectionBeforeBox.ids)
			{
				if (std::find(hits.begin(), hits.end(), id) == hits.end())
					ids.push_back(id);
			}
		}
		else if (m_SelectPressShift)
		{
			ids = m_SelectionBeforeBox.ids;
			for (const Uuid& id : hits)
			{
				if (std::find(ids.begin(), ids.end(), id) == ids.end())
					ids.push_back(id);
			}
		}
		else
		{
			ids = hits;
			active = Uuid::Nil();
		}
		if (ids != m_Selection->GetAll())
			m_Selection->SetAll(ids, active);

		const ImVec4 fill = ImGui::GetStyle().Colors[ImGuiCol_FrameBgHovered];
		const ImVec2 from(windowPos.x + m_SelectPressPosition.x, windowPos.y + m_SelectPressPosition.y);
		const ImVec2 to(windowPos.x + m_RelativeMousePosition.x, windowPos.y + m_RelativeMousePosition.y);
		ImGui::GetWindowDrawList()->AddRectFilled(from, to, ImGui::GetColorU32(ImVec4(fill.x, fill.y, fill.z, 0.4f)));
		ImGui::GetWindowDrawList()->AddRect(from, to, ImGui::GetColorU32(ImVec4(fill.x, fill.y, fill.z, 0.9f)));

		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
			m_SelectPressed = m_BoxSelecting = false;
		return;
	}

	// A click selects on release, with the entity the ID buffer has under the mouse
	if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
	{
		m_SelectPressed = false;
		Entity hovered = m_HoveredEntity.BelongsToScene(&scene) ? m_HoveredEntity : Entity();
		if (m_SelectPressCtrl)
		{
			if (hovered)
				m_Selection->Toggle(hovered.GetID());
		}
		else if (m_SelectPressShift)
		{
			if (hovered)
				m_Selection->Add(hovered.GetID());
		}
		else if (hovered)
			m_Selection->Select(hovered.GetID());
		else
			m_Selection->Clear();
	}
}

void ViewportPanel::BuildGizmoPivot(Scene& scene, const std::vector<GizmoTransform::Item>& targets)
{
	// Local uses the active entity's axes, and so does Select, as each entity scales on its own axes
	Entity activeEntity = m_Selection->GetActiveEntity(scene);
	std::optional<GizmoTransform::Item> active;
	if (activeEntity && activeEntity.HasComponent<TransformComponent>())
		active = GizmoTransform::ItemOf(activeEntity);

	Quaternion orientation;
	if ((m_Translation == TranslationMode::Local || m_Operation == OperationMode::Select) && active)
	{
		Vector3f position, scale;
		if (!active->world.Decompose(position, orientation, scale, active->local.scale))
			orientation = Quaternion();
	}

	if (m_Operation != OperationMode::Select)
	{
		const Vector3f position = GizmoTransform::PivotPosition(targets, active ? &*active : nullptr, m_Pivot);
		m_GizmoPivot = GizmoTransform::PivotMatrix(position, orientation);
		return;
	}

	// Select mode: the merged bounds of the selection on the pivot's axes, with the pivot at their centre
	const Matrix4x4 toAxes = Matrix4x4::Rotate(orientation.Conjugate());
	BoundingBox merged;
	merged.Invalidate();
	auto addBox = [&merged, &toAxes](const BoundingBox& box, const Matrix4x4& transform)
	{
		const Vector3f min = box.Min();
		const Vector3f max = box.Max();
		for (int i = 0; i < 8; ++i)
			merged.Merge(toAxes * (transform * Vector3f((i & 1) ? max.x : min.x, (i & 2) ? max.y : min.y, (i & 4) ? max.z : min.z)));
	};
	for (Entity entity : m_Selection->Resolve(scene))
	{
		const TransformComponent* transformComp = entity.TryGetComponent<TransformComponent>();
		if (!transformComp)
			continue;
		const Matrix4x4 transform = transformComp->GetParentMatrix() * transformComp->GetLocalMatrix();
		if (auto staticMeshComp = entity.TryGetComponent<StaticMeshComponent>(); staticMeshComp && staticMeshComp->mesh && staticMeshComp->mesh->GetMesh())
		{
			for (const Submesh& submesh : staticMeshComp->mesh->GetMesh()->GetSubmeshes())
				addBox(submesh.boundingBox, transform * submesh.transform);
		}
		else
			addBox(GetLocalBounds(entity), transform);
	}

	const Vector3f centre = merged.IsValid() ? merged.Center() : toAxes * GizmoTransform::PivotPosition(targets, nullptr, GizmoTransform::Pivot::Centre);
	m_GizmoPivot = GizmoTransform::PivotMatrix(orientation * centre, orientation);
	const Vector3f min = merged.IsValid() ? merged.Min() - centre : Vector3f();
	const Vector3f max = merged.IsValid() ? merged.Max() - centre : Vector3f();
	const float bounds[6] = { min.x, min.y, min.z, max.x, max.y, max.z };
	std::copy(std::begin(bounds), std::end(bounds), m_GizmoBounds);
}

void ViewportPanel::DrawGizmo(Scene& scene, const Matrix4x4& view, const Matrix4x4& projection)
{
	const std::vector<Entity> targets = GizmoTransform::GetTargets(scene, *m_Selection);
	if (targets.empty())
	{
		m_GizmoInteraction = 0;
		EndGizmoDrags();
		return;
	}
	m_GizmoDrawn = true;

	std::vector<GizmoTransform::Item> items;
	items.reserve(targets.size());
	for (Entity target : targets)
		items.push_back(GizmoTransform::ItemOf(target));

	// The pivot is kept through a drag, as ImGuizmo scales from where the drag started
	if (!ImGuizmo::IsUsing())
		BuildGizmoPivot(scene, items);

	const bool snap = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper;
	// Universal snaps in degrees on its rings, which are only used when no arrow or scale handle is under the mouse
	if (!ImGuizmo::IsUsing())
		m_SnapInDegrees = m_Operation == OperationMode::Rotate || (m_Operation == OperationMode::Universal
			&& ImGuizmo::IsOver(ImGuizmo::ROTATE) && !ImGuizmo::IsOver(ImGuizmo::TRANSLATE) && !ImGuizmo::IsOver(ImGuizmo::SCALEU));
	const float snapValue = m_SnapInDegrees ? 10.0f : 0.5f;
	float snapValues[3] = { snapValue, snapValue, snapValue };

	ImGuizmo::OPERATION gizmoOperation = ImGuizmo::BOUNDS;
	switch (m_Operation)
	{
	case OperationMode::Select: gizmoOperation = ImGuizmo::BOUNDS; break;
	case OperationMode::Move: gizmoOperation = ImGuizmo::TRANSLATE; break;
	case OperationMode::Rotate: gizmoOperation = ImGuizmo::ROTATE; break;
	case OperationMode::Scale: gizmoOperation = ImGuizmo::SCALE; break;
	case OperationMode::Universal: gizmoOperation = ImGuizmo::UNIVERSAL; break;
	}
	// The pivot already has the chosen axes
	const ImGuizmo::MODE gizmoMode = ImGuizmo::LOCAL;

	Matrix4x4 pivot = m_GizmoPivot;
	pivot.Transpose();
	// A handle under the mouse last frame takes the press instead
	ImGuizmo::Enable(!m_WidgetHandleActive);
	ImGuizmo::Manipulate(view.m16, projection.m16, gizmoOperation, gizmoMode, pivot.m16,
		NULL, snap ? &snapValues[0] : NULL,
		gizmoOperation == ImGuizmo::BOUNDS ? m_GizmoBounds : NULL,
		snap ? snapValues : NULL);
	pivot.Transpose();

	// One step per drag, with each entity's own values; the rotation is recorded as its quaternion
	if (!ImGuizmo::IsUsing())
	{
		m_GizmoInteraction = 0;
		EndGizmoDrags();
		return;
	}
	if (m_GizmoInteraction == 0)
		m_GizmoInteraction = PropertyEdits::NewInteraction();
	if (std::equal(std::begin(pivot.m16), std::end(pivot.m16), std::begin(m_GizmoPivot.m16)))
		return;

	const Reflection::ComponentType& transformType = Reflection::TypeOf<TransformComponent>();
	for (const char* field : { "Position", "Orientation", "Scale" })
		HistoryCommands::RecordProperty(*m_History, m_GizmoInteraction, targets, Reflection::PropertyPath{ &transformType, transformType.FindField(field) });

	// World axes and Select mode's bounds also scale the offsets from the pivot
	const bool scalePositions = m_Translation == TranslationMode::World || m_Operation == OperationMode::Select;
	const SceneState sceneState = SceneManager::GetSceneState();
	bool changed = false;
	for (size_t i = 0; i < targets.size(); ++i)
	{
		Entity target = targets[i];
		TransformComponent& transformComp = target.GetComponent<TransformComponent>();
		const GizmoTransform::Transform moved = GizmoTransform::Apply(m_GizmoPivot, pivot, items[i], scalePositions);
		CORE_ASSERT(!std::isnan(moved.position.x), "Translation is not a number!");

		RigidBody2DComponent* rigidBody2DComp = target.TryGetComponent<RigidBody2DComponent>();

		// A running dynamic body is pulled by a joint, so it pushes others instead of passing through them
		PhysicsEngine2D* engine = SimulationEngine();
		if (engine && sceneState == SceneState::Simulate && rigidBody2DComp && rigidBody2DComp->type == RigidBody2DComponent::BodyType::DYNAMIC
			&& moved.rotation == transformComp.GetRotation() && moved.scale == transformComp.GetScale())
		{
			const Vector3f current = transformComp.GetPosition();
			auto drag = std::find_if(m_GizmoDrags.begin(), m_GizmoDrags.end(), [&](const GizmoDrag& d) { return d.id == target.GetID(); });
			if (drag == m_GizmoDrags.end())
			{
				const Vector2f centre(current.x, current.y);
				const PhysicsJointHandle joint = engine->CreateDragJoint(rigidBody2DComp->runtimeBody, centre);
				if (joint)
					drag = m_GizmoDrags.insert(m_GizmoDrags.end(), GizmoDrag{ target.GetID(), joint, centre });
			}
			if (drag != m_GizmoDrags.end())
			{
				drag->target += Vector2f(moved.position.x - current.x, moved.position.y - current.y);
				engine->SetDragTarget(drag->joint, drag->target);
				continue;
			}
		}

		// Otherwise in Simulate, bodies are moved through physics, one by one
		if (sceneState != SceneState::Edit && rigidBody2DComp)
		{
			transformComp.SetRotation(moved.rotation);
			rigidBody2DComp->SetTransform(*target.GetScene(), Vector2f(moved.position.x, moved.position.y), transformComp.GetAngle2D());
			const Vector3f currentPosition = transformComp.GetPosition();
			transformComp.SetPosition(Vector3f(currentPosition.x, currentPosition.y, moved.position.z));

			if (sceneState == SceneState::SimulatePause)
			{
				Vector2f bodyPosition;
				float angle;
				rigidBody2DComp->GetTransform(*target.GetScene(), bodyPosition, angle);
				transformComp.SetPosition(Vector3f(bodyPosition.x, bodyPosition.y, moved.position.z));
				transformComp.SetAngle2D(angle);
			}
			continue;
		}

		// Less than this is float noise from the matrix round trip
		if ((moved.position - transformComp.GetPosition()).SqrMagnitude() >= 1e-10f)
		{
			transformComp.SetPosition(moved.position);
			changed = true;
		}
		if (!(moved.rotation == transformComp.GetRotation()))
		{
			transformComp.SetRotation(moved.rotation);
			changed = true;
		}
		if (!(moved.scale == transformComp.GetScale()))
		{
			transformComp.SetScale(moved.scale);
			changed = true;
		}
	}
	if (changed)
		scene.MakeDirty();
	m_GizmoPivot = pivot;
}

PhysicsEngine2D* ViewportPanel::SimulationEngine() const
{
	const SceneState sceneState = SceneManager::GetSceneState();
	Scene* scene = SceneManager::CurrentScene();
	if (!scene || (sceneState != SceneState::Simulate && sceneState != SceneState::SimulatePause))
		return nullptr;
	return scene->GetSystem<PhysicsSystem>().GetEngine();
}

Vector2f ViewportPanel::MouseWorldPoint() const
{
	const Matrix4x4 cameraViewMat = Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
	const Matrix4x4 cameraProjectionMat = m_CameraController.GetCamera()->GetProjectionMatrix();
	const Vector3f point = MathUtils::ScreenToWorldPoint(cameraViewMat, cameraProjectionMat, m_RelativeMousePosition, Vector2f(m_ViewportSize.x, m_ViewportSize.y));
	return Vector2f(point.x, point.y);
}

void ViewportPanel::EndMouseDrag()
{
	if (PhysicsEngine2D* engine = SimulationEngine())
		engine->DestroyDragJoint(m_DragJoint);
	m_DragJoint = PhysicsJointHandle();
	m_DragBody = PhysicsBodyHandle();
}

void ViewportPanel::EndGizmoDrags()
{
	if (PhysicsEngine2D* engine = SimulationEngine())
	{
		for (const GizmoDrag& drag : m_GizmoDrags)
			engine->DestroyDragJoint(drag.joint);
	}
	m_GizmoDrags.clear();
}

void ViewportPanel::FrameSelectedEntities()
{
	Scene* scene = SceneManager::CurrentScene();
	if (!scene)
		return;

	// Enclose all eight transformed corners of every selected entity, so rotation and scale are accounted for
	BoundingBox worldBounds;
	for (Entity entity : m_Selection->Resolve(*scene))
	{
		const TransformComponent* transformComp = entity.TryGetComponent<TransformComponent>();
		if (!transformComp)
			continue;

		BoundingBox localBounds = GetLocalBounds(entity);
		Vector3f min = localBounds.Min();
		Vector3f max = localBounds.Max();
		for (int corner = 0; corner < 8; ++corner)
		{
			Vector3f point((corner & 1) ? max.x : min.x, (corner & 2) ? max.y : min.y, (corner & 4) ? max.z : min.z);
			worldBounds.Merge(transformComp->GetWorldMatrix() * point);
		}
	}

	if (worldBounds.IsValid())
		m_CameraController.Frame(worldBounds);
}

/* ------------------------------------------------------------------------------------------------------------------ */

// The way a light shines: its world -Z, as the renderer uses
static Vector3f LightDirection(const TransformComponent& transformComp)
{
	const Matrix4x4& world = transformComp.GetWorldMatrix();
	const Vector3f forward(-world(0, 2), -world(1, 2), -world(2, 2));
	return forward.Magnitude() > 1e-6f ? forward.GetNormalized() : Vector3f(0.0f, 0.0f, -1.0f);
}

// A rotation whose Z is the direction, for drawing circles around it
static Matrix4x4 AxisRotation(const Vector3f& direction)
{
	const Vector3f up = std::abs(direction.y) < 0.99f ? Vector3f(0.0f, 1.0f, 0.0f) : Vector3f(1.0f, 0.0f, 0.0f);
	const Vector3f right = Vector3f::Cross(up, direction).GetNormalized();
	const Vector3f along = Vector3f::Cross(direction, right);

	Matrix4x4 rotation;
	rotation.m[0][0] = right.x;		rotation.m[0][1] = along.x;		rotation.m[0][2] = direction.x;
	rotation.m[1][0] = right.y;		rotation.m[1][1] = along.y;		rotation.m[1][2] = direction.y;
	rotation.m[2][0] = right.z;		rotation.m[2][1] = along.z;		rotation.m[2][2] = direction.z;
	return rotation;
}

void ViewportPanel::DrawSelectedLightShapes(Scene& scene)
{
	for (Entity entity : m_Selection->Resolve(scene))
	{
		const TransformComponent* transformComp = entity.TryGetComponent<TransformComponent>();
		if (!transformComp || scene.GetRegistry().all_of<HiddenInHierarchyMarker>(entity.GetHandle()))
			continue;

		const Vector3f position = transformComp->GetWorldMatrix().ExtractTranslation();
		const Vector3f direction = LightDirection(*transformComp);
		const int entityId = (int)entity.GetHandle();

		if (const PointLightComponent* light = entity.TryGetComponent<PointLightComponent>())
		{
			const Colour colour(light->colour.r, light->colour.g, light->colour.b, 1.0f);
			const Matrix4x4 scale = Matrix4x4::Scale(Vector3f(light->range, light->range, light->range));
			Renderer2D::DrawHairLineCircle(Matrix4x4::Translate(position) * scale, 60, colour, entityId);
			Renderer2D::DrawHairLineCircle(Matrix4x4::Translate(position) * Matrix4x4::RotateX((float)PIDIV2) * scale, 60, colour, entityId);
			Renderer2D::DrawHairLineCircle(Matrix4x4::Translate(position) * Matrix4x4::RotateY((float)PIDIV2) * scale, 60, colour, entityId);
		}

		if (const SpotLightComponent* light = entity.TryGetComponent<SpotLightComponent>())
		{
			const Colour colour(light->colour.r, light->colour.g, light->colour.b, 1.0f);

			// The outer cone, its sides as long as the range
			const float outer = light->GetClampedOuterAngle();
			const float radius = light->range * std::sin(outer);
			const Vector3f centre = position + direction * (light->range * std::cos(outer));
			const Matrix4x4 rotation = AxisRotation(direction);
			Renderer2D::DrawHairLineCircle(Matrix4x4::Translate(centre) * rotation * Matrix4x4::Scale(Vector3f(radius, radius, radius)), 60, colour, entityId);

			const Vector3f right(rotation.m[0][0], rotation.m[1][0], rotation.m[2][0]);
			const Vector3f along(rotation.m[0][1], rotation.m[1][1], rotation.m[2][1]);
			for (const Vector3f& side : { right, right * -1.0f, along, along * -1.0f })
				Renderer2D::DrawHairLine(position, centre + side * radius, colour, entityId);
		}
	}
}

void ViewportPanel::DrawSelectedLightArrows(Scene& scene, const ImVec2& windowPos)
{
	const Matrix4x4 projection = m_CameraController.GetCamera()->GetProjectionMatrix();
	const Matrix4x4 viewProjection = projection * Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
	// World size of one pixel at a clip w of one
	const float pixelAtUnitDepth = (m_ViewportSize.y > 0.0f && projection.m[1][1] != 0.0f) ? 2.0f / (std::abs(projection.m[1][1]) * m_ViewportSize.y) : 0.0f;
	const float nearW = 1e-3f;
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const ImU32 edge = IM_COL32(20, 20, 20, 200);

	auto toScreen = [&](const Vector4f& clip)
		{
			return ImVec2(windowPos.x + (clip.x / clip.w * 0.5f + 0.5f) * m_ViewportSize.x,
				windowPos.y + (0.5f - clip.y / clip.w * 0.5f) * m_ViewportSize.y);
		};

	for (Entity entity : m_Selection->Resolve(scene))
	{
		const TransformComponent* transformComp = entity.TryGetComponent<TransformComponent>();
		if (!transformComp || scene.GetRegistry().all_of<HiddenInHierarchyMarker>(entity.GetHandle()))
			continue;

		Colour colour;
		if (const DirectionalLightComponent* light = entity.TryGetComponent<DirectionalLightComponent>())
			colour = light->colour;
		else if (const SpotLightComponent* spotLight = entity.TryGetComponent<SpotLightComponent>())
			colour = spotLight->colour;
		else
			continue;
		const ImU32 fill = ImGui::ColorConvertFloat4ToU32(ImVec4(colour.r, colour.g, colour.b, 1.0f));

		const Vector3f position = transformComp->GetWorldMatrix().ExtractTranslation();
		const Vector4f start = viewProjection * Vector4f(position, 1.0f);
		if (start.w <= nearW)
			continue;

		// 80 pixels long when side on, shorter as it turns towards or away from the camera
		const float length = 80.0f * pixelAtUnitDepth * start.w;
		Vector4f end = viewProjection * Vector4f(position + LightDirection(*transformComp) * length, 1.0f);
		if (end.w < nearW)
		{
			// Cut off where it passes behind the camera
			const float t = (start.w - nearW) / (start.w - end.w);
			end = Vector4f(start.x + (end.x - start.x) * t, start.y + (end.y - start.y) * t, start.z + (end.z - start.z) * t, nearW);
		}

		const ImVec2 from = toScreen(start);
		const ImVec2 to = toScreen(end);
		const ImVec2 along = to - from;
		const float screenLength = std::sqrt(along.x * along.x + along.y * along.y);

		// Pointing straight at or away from the camera: a ring
		if (screenLength < 6.0f)
		{
			drawList->AddCircle(from, 7.0f, edge, 0, 5.0f);
			drawList->AddCircle(from, 7.0f, fill, 0, 3.0f);
			continue;
		}

		const ImVec2 unit = along / screenLength;
		const ImVec2 side(-unit.y, unit.x);
		const float headLength = std::min(16.0f, screenLength * 0.5f);
		const ImVec2 base = to - unit * headLength;

		drawList->AddLine(from, base, edge, 5.0f);
		drawList->AddLine(from, base, fill, 3.0f);
		drawList->AddTriangleFilled(to + unit * 1.5f, base + side * 8.5f - unit * 1.0f, base - side * 8.5f - unit * 1.0f, edge);
		drawList->AddTriangleFilled(to, base + side * 7.0f, base - side * 7.0f, fill);
	}
}

Entity ViewportPanel::DrawIcons(Scene& scene, const ImVec2& windowPos)
{
	const Matrix4x4 viewProjection = m_CameraController.GetCamera()->GetProjectionMatrix() * Matrix4x4::Inverse(m_CameraController.GetTransformMatrix());
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	ImFont* font = ImGui::GetFont();
	const float size = ImGui::GetFontSize() * 1.5f;
	const ImVec2 mouse = ImGui::GetMousePos();
	Entity hovered;

	auto drawIcon = [&](entt::entity handle, const TransformComponent& transformComp, const Colour& colour, const char* icon)
		{
			const Vector4f clip = viewProjection * Vector4f(transformComp.GetWorldMatrix().ExtractTranslation(), 1.0f);
			if (clip.w <= 1e-6f)
				return;
			const ImVec2 centre(windowPos.x + (clip.x / clip.w * 0.5f + 0.5f) * m_ViewportSize.x,
				windowPos.y + (0.5f - clip.y / clip.w * 0.5f) * m_ViewportSize.y);
			if (centre.x < windowPos.x || centre.y < windowPos.y || centre.x > windowPos.x + m_ViewportSize.x || centre.y > windowPos.y + m_ViewportSize.y)
				return;

			const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, icon);
			const ImVec2 topLeft(std::floor(centre.x - textSize.x * 0.5f), std::floor(centre.y - textSize.y * 0.5f));
			// A dark edge keeps dark lights visible
			const ImU32 edge = IM_COL32(20, 20, 20, 200);
			for (const ImVec2& offset : { ImVec2(-1.0f, 0.0f), ImVec2(1.0f, 0.0f), ImVec2(0.0f, -1.0f), ImVec2(0.0f, 1.0f) })
				drawList->AddText(font, size, ImVec2(topLeft.x + offset.x, topLeft.y + offset.y), edge, icon);
			drawList->AddText(font, size, topLeft, ImGui::ColorConvertFloat4ToU32(ImVec4(colour.r, colour.g, colour.b, 1.0f)), icon);

			if (mouse.x >= topLeft.x && mouse.y >= topLeft.y && mouse.x < topLeft.x + textSize.x && mouse.y < topLeft.y + textSize.y)
				hovered = Entity(handle, &scene);
		};

	entt::registry& registry = scene.GetRegistry();
	// Silver, as the camera's frustum lines
	auto cameraView = registry.view<TransformComponent, CameraComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto handle : cameraView)
		drawIcon(handle, cameraView.get<TransformComponent>(handle), Colours::SILVER, ICON_FA_VIDEO);

	if (!m_ShowLighting)
		return hovered;

	auto directionalView = registry.view<TransformComponent, DirectionalLightComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto handle : directionalView)
		drawIcon(handle, directionalView.get<TransformComponent>(handle), directionalView.get<DirectionalLightComponent>(handle).colour, ICON_FA_SUN);
	auto pointView = registry.view<TransformComponent, PointLightComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto handle : pointView)
		drawIcon(handle, pointView.get<TransformComponent>(handle), pointView.get<PointLightComponent>(handle).colour, ICON_FA_LIGHTBULB);
	auto spotView = registry.view<TransformComponent, SpotLightComponent>(entt::exclude<HiddenInHierarchyMarker>);
	for (auto handle : spotView)
		drawIcon(handle, spotView.get<TransformComponent>(handle), spotView.get<SpotLightComponent>(handle).colour, ICON_MDI_SPOTLIGHT_BEAM);

	return hovered;
}
