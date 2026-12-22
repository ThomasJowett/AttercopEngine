#include "TilesetView.h"

#include "IconsFontAwesome6.h"

#include "ImGui/ImGuiUtilities.h"

#include "ImGui/ImGuiTextureEdit.h"
#include "FileSystem/FileDialog.h"
#include "MainDockSpace.h"
#include "ViewerManager.h"

#include <cmath>
#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>
#include "FileSystem/WebProject.h"
#include "Utilities/AssetReferenceUtils.h"
#include "ImGui/ImGuiShortcut.h"
#include "Core/Application.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/AssetManager.h"
#include "Utilities/StringUtils.h"
#include "imgui/imgui.h"
#include "math/Vector2f.h"
#include "Asset/Tileset.h"

TilesetView::TilesetView(bool* show, std::filesystem::path filepath)
	:View("TilesetView", filepath), m_Show(show)
{
}

void TilesetView::OnAttach()
{
	SetWindowName(ICON_FA_GRIP);

	m_Tileset = AssetManager::GetAsset<Tileset>(m_Filepath);
	if (!m_Tileset || m_Tileset->IsMissing())
	{
		*m_Show = false;
		return;
	}
	m_LocalTileset = CreateRef<Tileset>(*m_Tileset);
	m_LocalTileset->SetSubTexture(CreateRef<SubTexture2D>(*m_LocalTileset->GetSubTexture()));
	m_LocalTileset->SetCurrentTile(0);

	if (m_LocalTileset->GetSubTexture()->GetSpriteWidth() <= 32 || m_LocalTileset->GetSubTexture()->GetSpriteHeight() <= 32)
		m_Zoom = 2.0f;
	if (m_LocalTileset->GetSubTexture()->GetSpriteWidth() <= 16 || m_LocalTileset->GetSubTexture()->GetSpriteHeight() <= 16)
		m_Zoom = 4.0f;

	m_SelectedXCoord = 0;
	m_SelectedYCoord = 0;
	m_History.Reset(m_LocalTileset->SaveToText());
}

void TilesetView::OnImGuiRender()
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

	ImGui::CentreNextWindowOnFirstUse(ImVec2(640, 480));

	ImVec2 displaySize;
	if (m_LocalTileset->GetSubTexture()->GetTexture())
	{
		displaySize = ImVec2((float)m_LocalTileset->GetSubTexture()->GetTexture()->GetWidth() * m_Zoom,
			(float)m_LocalTileset->GetSubTexture()->GetTexture()->GetHeight() * m_Zoom);
	}
	else
	{
		displaySize = ImVec2(100.0f, 100.0f);
	}

	ImGuiWindowFlags flags = ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_MenuBar;

	if (NeedsSaving())
		flags |= ImGuiWindowFlags_UnsavedDocument;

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
				if (ImGui::MenuItem(ICON_FA_FLOPPY_DISK" Save", ShortcutLabel("S").c_str()))
				{
					Save();
				}
				if (ImGui::MenuItem(ICON_FA_FILE_SIGNATURE" Save As", ShortcutLabel("Shift + S").c_str()))
				{
					SaveAs();
				}
				ImGui::EndMenu();
			}
		}
		ImGui::EndMenuBar();

		ImGuiTableFlags table_flags = ImGuiTableFlags_SizingFixedFit;
		if (ImGui::BeginTable("##TopLevel", 2, table_flags))
		{
			ImGui::TableSetupColumn("##Right", ImGuiTableColumnFlags_NoHeaderLabel);
			ImGui::TableSetupColumn("##Left", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoHeaderLabel);
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);

			if (ImGui::Texture2DEdit("Texture", m_LocalTileset->GetSubTexture()->GetTexture(), m_LocalTileset->GetFilterMethod(), m_LocalTileset->GetWrapMethod()))
			{
				m_History.Changed();
				m_LocalTileset->SetCurrentTile(0);
				m_LocalTileset->GetSubTexture()->RecalculateCellsDimensions();
				m_LocalTileset->ResizeTiles();
			}

			int tileSize[2] = { (int)m_LocalTileset->GetSubTexture()->GetSpriteWidth(), (int)m_LocalTileset->GetSubTexture()->GetSpriteHeight() };
			if (ImGui::InputInt2("Tile Size", tileSize))
			{
				m_LocalTileset->GetSubTexture()->SetSpriteDimensions(tileSize[0], tileSize[1]);
				m_LocalTileset->ResizeTiles();
				m_History.Changed();
			}

			int cellsWide = m_LocalTileset->GetSubTexture()->GetCellsWide();
			int cellsTall = m_LocalTileset->GetSubTexture()->GetCellsTall();

			if (ImGui::InputInt("Cells Wide", &cellsWide))
			{
				m_LocalTileset->GetSubTexture()->SetCellDimensions(cellsWide, cellsTall);
				m_LocalTileset->ResizeTiles();
				m_History.Changed();
			}
			if (ImGui::InputInt("Cells Tall", &cellsTall))
			{
				m_LocalTileset->GetSubTexture()->SetCellDimensions(cellsWide, cellsTall);
				m_LocalTileset->ResizeTiles();
				m_History.Changed();
			}

			ImGui::Separator();

			Tile& selectedTile = m_LocalTileset->GetTile(m_SelectedXCoord, m_SelectedYCoord);
			
			bool pushedColor = false;
			if (m_AddingPolygon)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
				pushedColor = true;
			}
			if (ImGui::Button(ICON_FA_DRAW_POLYGON"##Add Polygon Collider"))
			{
				m_AddingPolygon = !m_AddingPolygon;
				if (m_AddingPolygon)
				{
					selectedTile.SetCollisionShape(Tile::CollisionShape::Polygon);
					selectedTile.SetOneWay(false);
					m_LocalTileset->SetHasCollision(true);
					m_History.Changed();
				}
			}
			if (pushedColor)
			{
				ImGui::PopStyleColor();
				pushedColor = false;
			}
			ImGui::Tooltip("Add Polygon Collider");
			ImGui::SameLine();
			if (ImGui::Button(ICON_FA_VECTOR_SQUARE"##Add Box Collider"))
			{
				m_History.Changed();
				selectedTile.SetCollisionShape(Tile::CollisionShape::Rect);
				m_LocalTileset->SetHasCollision(true);
				m_AddingPolygon = false;
			}
			ImGui::Tooltip("Add Box Collider");
			ImGui::SameLine();

			if (m_SnapEnabled)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
				pushedColor = true;
			}
			if (ImGui::Button(ICON_FA_MAGNET"##Snap"))
			{
				m_SnapEnabled = !m_SnapEnabled;
			}
			if (pushedColor)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Snapping");
			ImGui::SameLine();
			if (ImGui::Button(ICON_FA_TRASH_CAN"##Delete Collider"))
			{
				m_History.Changed();
				selectedTile.SetCollisionShape(Tile::CollisionShape::None);
				selectedTile.SetOneWay(false);
				selectedTile.SetVertices(std::vector<Vector2f>());
				m_AddingPolygon = false;

				bool hasCollision = false;
				for (uint32_t i = 0; i < (uint32_t)(cellsWide * cellsTall); ++i)
				{
					if (m_LocalTileset->GetTile(i).GetCollisionShape() != Tile::CollisionShape::None)
					{
						hasCollision = true;
						break;
					}
				}
				m_LocalTileset->SetHasCollision(hasCollision);
			}
			ImGui::Tooltip("Remove Collider");

			if (selectedTile.GetCollisionShape() == Tile::CollisionShape::Rect)
			{
				bool oneWay = selectedTile.IsOneWay();
				if (ImGui::Checkbox("One Way", &oneWay))
				{
					m_History.Changed();
					selectedTile.SetOneWay(oneWay);
				}
				ImGui::Tooltip("Bodies pass up through the tile and land on its top edge");
			}

			float ratio = ImGui::GetContentRegionAvail().x / tileSize[0];
			const ImVec2 previewPos = ImGui::GetCursorScreenPos();

			ImVec2 previewSize = ImVec2(ImGui::GetContentRegionAvail().x, tileSize[1] * ratio);

			m_LocalTileset->SetCurrentTile(m_SelectedXCoord, m_SelectedYCoord);
			ImGui::Image(m_LocalTileset->GetSubTexture(), previewSize);

			if (selectedTile.GetCollisionShape() == Tile::CollisionShape::Rect)
			{
				ImVec2 topLeft(previewPos.x, previewPos.y);
				ImVec2 bottomRight(previewSize.x + previewPos.x, previewSize.y + previewPos.y);

				ImGui::GetWindowDrawList()->AddRectFilled(previewPos, bottomRight, ImColor(ImVec4(0.3f, 0.3f, 0.5f, 0.5f)));
				// A one-way tile's solid top edge
				if (selectedTile.IsOneWay())
					ImGui::GetWindowDrawList()->AddLine(topLeft, ImVec2(bottomRight.x, topLeft.y), ImColor(ImVec4(0.0f, 1.0f, 0.0f, 1.0f)), 4.0f);
			}
			else if (selectedTile.GetCollisionShape() == Tile::CollisionShape::Polygon)
			{
				const std::vector<Vector2f>& vertices = selectedTile.GetVertices();
				ImDrawList* draw_list = ImGui::GetWindowDrawList();

				for (size_t i = 0; i < vertices.size(); i++)
				{
					ImVec2 p1 = ImVec2(previewPos.x + vertices[i].x * previewSize.x, previewPos.y + vertices[i].y * previewSize.y);
					ImVec2 p2 = ImVec2(previewPos.x + vertices[(i + 1) % vertices.size()].x * previewSize.x, previewPos.y + vertices[(i + 1) % vertices.size()].y * previewSize.y);
					draw_list->AddLine(p1, p2, ImColor(ImVec4(0.0f, 1.0f, 0.0f, 1.0f)), 2.0f);
					draw_list->AddCircleFilled(p1, 4.0f, ImColor(ImVec4(1.0f, 1.0f, 0.0f, 1.0f)));
				}
			}

			if (ImGui::IsItemHovered())
			{
				ImVec2 mousePos = ImGui::GetMousePos();
				Vector2f relativeMousePos = Vector2f((mousePos.x - previewPos.x) / previewSize.x, (mousePos.y - previewPos.y) / previewSize.y);

				if (m_SnapEnabled)
				{
					relativeMousePos.x = std::round(relativeMousePos.x * 2.0f) / 2.0f;
					relativeMousePos.y = std::round(relativeMousePos.y * 2.0f) / 2.0f;
				}

				if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				{
					if (selectedTile.GetCollisionShape() == Tile::CollisionShape::Polygon)
					{
						std::vector<Vector2f> vertices = selectedTile.GetVertices();

						// Check if we clicked on a vertex to drag it
						bool clickedOnVertex = false;
						for (size_t i = 0; i < vertices.size(); i++)
						{
							ImVec2 p = ImVec2(previewPos.x + vertices[i].x * previewSize.x, previewPos.y + vertices[i].y * previewSize.y);
							float dx = mousePos.x - p.x;
							float dy = mousePos.y - p.y;
							if (dx * dx + dy * dy < 64.0f)
							{
								m_DraggedPoint = (int)i;
								clickedOnVertex = true;
								break;
							}
						}

						if (!clickedOnVertex && m_AddingPolygon)
						{
							vertices.push_back(relativeMousePos);
							selectedTile.SetVertices(vertices);
							m_History.Changed();
						}
					}
				}

				if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
				{
					if (selectedTile.GetCollisionShape() == Tile::CollisionShape::Polygon)
					{
						std::vector<Vector2f> vertices = selectedTile.GetVertices();
						for (size_t i = 0; i < vertices.size(); i++)
						{
							ImVec2 p = ImVec2(previewPos.x + vertices[i].x * previewSize.x, previewPos.y + vertices[i].y * previewSize.y);
							float dx = mousePos.x - p.x;
							float dy = mousePos.y - p.y;
							if (dx * dx + dy * dy < 64.0f)
							{
								vertices.erase(vertices.begin() + i);
								selectedTile.SetVertices(vertices);
								m_History.Changed();
								break;
							}
						}
					}
				}
			}

			if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
			{
				m_DraggedPoint = -1;
			}

			if (m_DraggedPoint != -1)
			{
				ImVec2 mousePos = ImGui::GetMousePos();
				Vector2f relativeMousePos = Vector2f((mousePos.x - previewPos.x) / previewSize.x, (mousePos.y - previewPos.y) / previewSize.y);

				if (m_SnapEnabled)
				{
					relativeMousePos.x = std::round(relativeMousePos.x * 2.0f) / 2.0f;
					relativeMousePos.y = std::round(relativeMousePos.y * 2.0f) / 2.0f;
				}

				std::vector<Vector2f> vertices = selectedTile.GetVertices();
				if (m_DraggedPoint < (int)vertices.size())
				{
					vertices[m_DraggedPoint] = relativeMousePos;
					selectedTile.SetVertices(vertices);
					m_History.Changed();
				}
			}

			if (float probability = (float)selectedTile.GetProbability();
				ImGui::SliderFloat("Probability", &probability, 0.0f, 1.0f, "%.2f"))
			{
				selectedTile.SetProbability((double)probability);
				m_History.Changed();
			}

			DrawAnimation(selectedTile);

			if (m_LocalTileset->GetTilesForBitmask(1))
			{
				if (int bitmask = m_LocalTileset->GetBitmaskForTile(&selectedTile);
					ImGui::InputInt("Bitmask", &bitmask))
				{
					m_LocalTileset->SetTileBitmask(&selectedTile, (uint16_t)bitmask);
				}
			}

			ImGui::TableSetColumnIndex(1);

			ImGui::SliderFloat("Zoom", &m_Zoom, 0.25f, 4.0f, "%.2f");

			if (ImGui::BeginCombo("## Add auto tile", ICON_FA_PLUS" Add Auto Tile", ImGuiComboFlags_NoArrowButton))
			{
				if (ImGui::Selectable("2X2"))
					m_LocalTileset->AddBitmask(Tileset::Bitmask::TwoByTwo);
				if (ImGui::Selectable("3x3"))
					m_LocalTileset->AddBitmask(Tileset::Bitmask::ThreeByThree);
				ImGui::EndCombo();
			}

			if (m_LocalTileset->GetSubTexture()->GetTexture())
			{
				ImVec2 tileSizeZoomed((float)m_LocalTileset->GetSubTexture()->GetSpriteWidth() * m_Zoom, (float)m_LocalTileset->GetSubTexture()->GetSpriteHeight() * m_Zoom);
				ImGuiWindowFlags window_flags_image = ImGuiWindowFlags_HorizontalScrollbar;
				ImGui::BeginChild("Tileset Texture",
					ImVec2(ImGui::GetContentRegionAvail().x - 5.0f, std::min(displaySize.y + 5.0f, ImGui::GetContentRegionAvail().y - 5.0f)),
					false, window_flags_image);
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::Image(m_LocalTileset->GetSubTexture()->GetTexture(), displaySize);
				ImDrawList* draw_list = ImGui::GetWindowDrawList();

				const ImU32 lineColour = ImColor(ImVec4(0.5f, 0.5f, 0.5f, 0.5f));
				const ImU32 selectionColour = ImColor(ImVec4(0.1f, 0.1f, 0.5f, 0.5f));
				const ImU32 selectionColourOutline = ImColor(ImVec4(0.2f, 0.2f, 0.7f, 0.7f));

				//Horizontal Lines
				for (uint32_t i = 0; i <= m_LocalTileset->GetSubTexture()->GetCellsTall(); i++)
				{
					float y = tileSizeZoomed.y * (float)i;
					draw_list->AddLine(ImVec2(p.x, p.y + y), ImVec2(p.x + displaySize.x, p.y + y), lineColour);
				}
				//Vertical Lines
				for (uint32_t i = 0; i <= m_LocalTileset->GetSubTexture()->GetCellsWide(); i++)
				{
					float x = tileSizeZoomed.x * (float)i;
					draw_list->AddLine(ImVec2(p.x + x, p.y), ImVec2(p.x + x, p.y + displaySize.y), lineColour);

					if (i != m_LocalTileset->GetSubTexture()->GetCellsWide()
						&& tileSizeZoomed.y > 20.0f)
					{
						for (uint32_t j = 0; j < m_LocalTileset->GetSubTexture()->GetCellsTall(); j++)
						{
							float y = tileSizeZoomed.y * (float)j;
							std::string number = std::to_string(i + (j * m_LocalTileset->GetSubTexture()->GetCellsWide()));
							draw_list->AddText(ImVec2(p.x + x + 2, p.y + y + 2), lineColour, number.c_str());
						}
					}
				}

				if (ImGui::IsItemHovered())
				{
					static float s_TileBeginClickPosX;
					static float s_TileBeginClickPosY;
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
					{
						s_TileBeginClickPosX = ImGui::GetMousePos().x - p.x;
						s_TileBeginClickPosY = ImGui::GetMousePos().y - p.y;
						uint32_t cellX = (uint32_t)std::floor(s_TileBeginClickPosX / tileSizeZoomed.x);
						uint32_t cellY = (uint32_t)std::floor(s_TileBeginClickPosY / tileSizeZoomed.y);

						if (m_PickingFrame >= 0)
						{
							// Picking a frame's tile, not a tile to edit
							if (cellX < m_LocalTileset->GetSubTexture()->GetCellsWide() && cellY < m_LocalTileset->GetSubTexture()->GetCellsTall())
								PickFrameTile(cellX + cellY * m_LocalTileset->GetSubTexture()->GetCellsWide());
						}
						else
						{
							m_LocalTileset->SetCurrentTile(cellX, cellY);
							if (m_SelectedXCoord != cellX || m_SelectedYCoord != cellY)
							{
								m_AddingPolygon = false;
							}
							m_SelectedXCoord = cellX;
							m_SelectedYCoord = cellY;
						}
					}
				}

				ImVec2 topLeft(m_SelectedXCoord * tileSizeZoomed.x + p.x, m_SelectedYCoord * tileSizeZoomed.y + p.y);
				ImVec2 bottomRight(m_SelectedXCoord * tileSizeZoomed.x + p.x + tileSizeZoomed.x, m_SelectedYCoord * tileSizeZoomed.y + p.y + tileSizeZoomed.y);
				draw_list->AddRectFilled(topLeft, bottomRight, selectionColour);
				draw_list->AddRect(topLeft, bottomRight, selectionColourOutline);

				// The selected tile's frames, as the sprite sheet viewer shows an animation's cells
				const uint32_t frameColumns = std::max(1u, m_LocalTileset->GetSubTexture()->GetCellsWide());
				for (const Tile::Frame& frame : m_LocalTileset->GetTile(m_SelectedXCoord, m_SelectedYCoord).GetFrames())
				{
					const ImVec2 frameTopLeft((float)(frame.tile % frameColumns) * tileSizeZoomed.x + p.x, (float)(frame.tile / frameColumns) * tileSizeZoomed.y + p.y);
					draw_list->AddRect(frameTopLeft, ImVec2(frameTopLeft.x + tileSizeZoomed.x, frameTopLeft.y + tileSizeZoomed.y), selectionColourOutline, 0.0f, 0, 2.0f);
				}

				ImGui::EndChild();
			}
			else
			{
				ImGui::Dummy(displaySize);
			}

			ImGui::EndTable();
		}
	}
	ImGui::End();
}

void TilesetView::DrawAnimation(Tile& tile)
{
	if (!ImGui::TreeNodeEx("Animation", ImGuiTreeNodeFlags_DefaultOpen))
		return;

	const uint32_t tileCount = (uint32_t)m_LocalTileset->GetNumberOfTiles();
	const uint32_t selectedIndex = m_SelectedXCoord + m_SelectedYCoord * m_LocalTileset->GetSubTexture()->GetCellsWide();
	std::vector<Tile::Frame> frames = tile.GetFrames();
	bool changed = false;

	const float thumbnailHeight = ImGui::GetFrameHeight();
	const float thumbnailWidth = thumbnailHeight * (float)m_LocalTileset->GetSubTexture()->GetSpriteWidth()
		/ (float)std::max(1u, m_LocalTileset->GetSubTexture()->GetSpriteHeight());

	if (!frames.empty())
	{
		// Played on the editor's clock, as it plays in the game
		const size_t shown = Tile::GetFrameAt(frames, ImGui::GetTime());
		if (frames[shown].tile < tileCount)
		{
			m_LocalTileset->SetCurrentTile(frames[shown].tile);
			ImGui::Image(m_LocalTileset->GetSubTexture(), ImVec2(thumbnailWidth * 3.0f, thumbnailHeight * 3.0f));
			ImGui::Tooltip("Preview");
		}
	}

	if (ImGui::Button(ICON_FA_PLUS " Add Frame") && tileCount > 0)
	{
		// The tile after the last frame's, or the tile itself first
		const uint32_t next = frames.empty() ? selectedIndex : (frames.back().tile + 1) % tileCount;
		frames.push_back({ next, frames.empty() ? 0.1f : frames.back().duration });
		changed = true;
	}
	ImGui::Tooltip("Add the next tile as a frame");
	ImGui::SameLine();
	const bool pickingNew = m_PickingFrame == (int)frames.size();
	if (pickingNew)
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
	if (ImGui::Button(ICON_FA_EYE_DROPPER " Pick Frame"))
		m_PickingFrame = pickingNew ? -1 : (int)frames.size();
	if (pickingNew)
		ImGui::PopStyleColor();
	ImGui::Tooltip("Add a frame by clicking a tile in the tileset");

	if (m_PickingFrame >= 0)
		ImGui::TextDisabled("Click a tile in the tileset -- right-click to cancel");
	if (m_PickingFrame >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
		m_PickingFrame = -1;

	int deleted = -1;
	int movedUp = -1;
	if (!frames.empty() && ImGui::BeginTable("Frames", 5, ImGuiTableFlags_Resizable))
	{
		// The button columns fit their buttons, Frame Time starts as wide as its header and Tile takes the rest
		const auto buttonWidth = [](const char* icon) { return ImGui::CalcTextSize(icon).x + ImGui::GetStyle().FramePadding.x * 2.0f; };
		const float orderWidth = buttonWidth(ICON_FA_EYE_DROPPER) + buttonWidth(ICON_FA_ARROW_UP) + buttonWidth(ICON_FA_ARROW_DOWN)
			+ ImGui::GetStyle().ItemSpacing.x * 2.0f;
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, thumbnailWidth);
		ImGui::TableSetupColumn("Tile", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Frame Time (s)", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Frame Time (s)").x);
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, orderWidth);
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, buttonWidth(ICON_FA_TRASH_CAN));
		ImGui::TableHeadersRow();

		for (size_t i = 0; i < frames.size(); i++)
		{
			ImGui::PushID((int)i);
			Tile::Frame& frame = frames[i];
			ImGui::TableNextRow();

			ImGui::TableSetColumnIndex(0);
			if (frame.tile < tileCount)
			{
				m_LocalTileset->SetCurrentTile(frame.tile);
				ImGui::Image(m_LocalTileset->GetSubTexture(), ImVec2(thumbnailWidth, thumbnailHeight));
			}

			ImGui::TableSetColumnIndex(1);
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			if (int frameTile = (int)frame.tile;
				ImGui::DragInt("##tile", &frameTile, 1.0f, 0, std::max(0, (int)tileCount - 1), "%d", ImGuiSliderFlags_AlwaysClamp))
			{
				frame.tile = (uint32_t)frameTile;
				changed = true;
			}

			ImGui::TableSetColumnIndex(2);
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			if (ImGui::DragFloat("##frameTime", &frame.duration, 0.001f, 0.001f, 10.0f, "% .3f", ImGuiSliderFlags_AlwaysClamp))
				changed = true;

			ImGui::TableSetColumnIndex(3);
			const bool picking = m_PickingFrame == (int)i;
			if (picking)
				ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
			if (ImGui::Button(ICON_FA_EYE_DROPPER "##pick"))
				m_PickingFrame = picking ? -1 : (int)i;
			if (picking)
				ImGui::PopStyleColor();
			ImGui::Tooltip("Pick the tile from the tileset");
			ImGui::SameLine();
			ImGui::BeginDisabled(i == 0);
			if (ImGui::Button(ICON_FA_ARROW_UP "##up"))
				movedUp = (int)i;
			ImGui::EndDisabled();
			ImGui::Tooltip("Move up");
			ImGui::SameLine();
			ImGui::BeginDisabled(i + 1 == frames.size());
			if (ImGui::Button(ICON_FA_ARROW_DOWN "##down"))
				movedUp = (int)i + 1;
			ImGui::EndDisabled();
			ImGui::Tooltip("Move down");

			ImGui::TableSetColumnIndex(4);
			if (ImGui::Button(ICON_FA_TRASH_CAN "##delete"))
				deleted = (int)i;
			ImGui::Tooltip("Delete Frame");
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	if (movedUp > 0)
	{
		std::swap(frames[(size_t)movedUp - 1], frames[(size_t)movedUp]);
		m_PickingFrame = -1;
		changed = true;
	}
	if (deleted >= 0)
	{
		frames.erase(frames.begin() + deleted);
		m_PickingFrame = -1;
		changed = true;
	}

	if (changed)
	{
		tile.SetFrames(frames);
		m_History.Changed();
	}

	m_LocalTileset->SetCurrentTile(m_SelectedXCoord, m_SelectedYCoord);
	ImGui::TreePop();
}

void TilesetView::PickFrameTile(uint32_t tileIndex)
{
	Tile& tile = m_LocalTileset->GetTile(m_SelectedXCoord, m_SelectedYCoord);
	std::vector<Tile::Frame> frames = tile.GetFrames();
	if (m_PickingFrame >= 0 && (size_t)m_PickingFrame < frames.size())
		frames[(size_t)m_PickingFrame].tile = tileIndex;
	else
		frames.push_back({ tileIndex, frames.empty() ? 0.1f : frames.back().duration });
	tile.SetFrames(frames);
	m_History.Changed();
	m_PickingFrame = -1;
}

void TilesetView::Save()
{
	CloseEdit(true);
	m_LocalTileset->Save();
	m_Tileset->Load(m_Filepath);
	m_History.Reset(m_LocalTileset->SaveToText());
	m_History.MarkSaved();

	WebProject::Sync();
}

void TilesetView::SaveAs()
{
	auto absolutePath = std::filesystem::absolute(Application::GetOpenDocumentDirectory() / m_LocalTileset->GetFilepath());
	auto ext = absolutePath.extension();
	std::optional<std::wstring> dialogPath = FileDialog::SaveAs(L"Save As...", { {L"Tileset File", std::wstring(L"*") + ConvertToWideChar(absolutePath.extension().string())} });
	if (dialogPath)
	{
		std::filesystem::path filepath = dialogPath.value();
		if (!filepath.has_extension())
			filepath.replace_extension(ext);
		CloseEdit(true);
		m_LocalTileset->SaveAs(filepath);
		m_History.MarkSaved();
	}
}

void TilesetView::OnFileRenamed(const std::filesystem::path& newPath)
{
	View::OnFileRenamed(newPath);
	if (m_LocalTileset && m_Tileset)
		m_LocalTileset->SetCopyFilepath(m_Tileset->GetFilepath());
}

void TilesetView::OnReferenceRenamed(const std::filesystem::path& oldPath, const std::filesystem::path& newPath)
{
	m_History.ForEachState([&](std::string& state) { AssetReferenceUtils::UpdateReferencesInText(state, oldPath, newPath); });
}

void TilesetView::CloseEdit(bool force)
{
	if (m_LocalTileset && m_History.IsEditing() && (force || (!ImGui::IsAnyItemActive() && m_DraggedPoint == -1)))
		m_History.Close(m_LocalTileset->SaveToText());
}

void TilesetView::ApplyState(const std::string& state)
{
	const std::filesystem::path filepath = m_LocalTileset->GetFilepath();
	m_LocalTileset->Load(filepath, std::vector<uint8_t>(state.begin(), state.end()));
	m_AddingPolygon = false;
	m_DraggedPoint = -1;
	m_PickingFrame = -1;
	if ((size_t)m_SelectedYCoord * m_LocalTileset->GetSubTexture()->GetCellsWide() + m_SelectedXCoord >= m_LocalTileset->GetNumberOfTiles())
	{
		m_SelectedXCoord = 0;
		m_SelectedYCoord = 0;
	}
	m_LocalTileset->SetCurrentTile(m_SelectedXCoord, m_SelectedYCoord);
}

void TilesetView::DiscardEdits()
{
	ApplyState(m_Tileset->SaveToText());
	m_History = {};
	m_History.Reset(m_LocalTileset->SaveToText());
}

void TilesetView::Undo(int asteps)
{
	CloseEdit(true);
	while (CanUndo() && asteps-- > 0)
		ApplyState(*m_History.Undo());
}

void TilesetView::Redo(int asteps)
{
	CloseEdit(true);
	while (CanRedo() && asteps-- > 0)
		ApplyState(*m_History.Redo());
}

bool TilesetView::CanUndo() const
{
	return m_History.CanUndo() || m_History.IsEditing();
}

bool TilesetView::CanRedo() const
{
	return m_History.CanRedo();
}
