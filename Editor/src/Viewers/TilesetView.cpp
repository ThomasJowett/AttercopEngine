#include "TilesetView.h"

#include "IconsFontAwesome6.h"

#include "ImGui/ImGuiUtilities.h"

#include "ImGui/ImGuiTerrainPattern.h"
#include "ImGui/ImGuiTextureEdit.h"
#include "FileSystem/FileDialog.h"
#include "MainDockSpace.h"
#include "ViewerManager.h"

#include <cmath>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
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
#include "Scene/AutoTile.h"
#include "Scene/Components/TilemapComponent.h"
#include "imgui/imgui_internal.h"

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

			if (ImGui::BeginTabBar("##TileOrTerrain"))
			{
				if (ImGui::BeginTabItem("Tile"))
				{
					m_TerrainTab = false;
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Terrain"))
				{
					m_TerrainTab = true;
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}

			if (m_TerrainTab)
			{
				DrawTerrainSets();
			}
			else
			{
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

				DrawSortOffset(selectedTile);
				DrawAnimation(selectedTile);
			}

			ImGui::TableSetColumnIndex(1);

			ImGui::SliderFloat("Zoom", &m_Zoom, 0.25f, 4.0f, "%.2f");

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

				if (m_TerrainTab)
				{
					DrawTerrainGrids(p, tileSizeZoomed);
				}
				else if (ImGui::IsItemHovered())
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

				if (!m_TerrainTab)
				{
					ImVec2 topLeft(m_SelectedXCoord * tileSizeZoomed.x + p.x, m_SelectedYCoord * tileSizeZoomed.y + p.y);
					ImVec2 bottomRight(m_SelectedXCoord * tileSizeZoomed.x + p.x + tileSizeZoomed.x, m_SelectedYCoord * tileSizeZoomed.y + p.y + tileSizeZoomed.y);
					draw_list->AddRectFilled(topLeft, bottomRight, selectionColour);
					draw_list->AddRect(topLeft, bottomRight, selectionColourOutline);
				}

				// The selected tile's frames, as the sprite sheet viewer shows an animation's cells
				const uint32_t frameColumns = std::max(1u, m_LocalTileset->GetSubTexture()->GetCellsWide());
				for (const Tile::Frame& frame : m_TerrainTab ? std::vector<Tile::Frame>() : m_LocalTileset->GetTile(m_SelectedXCoord, m_SelectedYCoord).GetFrames())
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

void TilesetView::DrawSortOffset(Tile& tile)
{
	int sortOffset = (int)tile.GetSortOffset();
	if (ImGui::DragInt("Sort Offset", &sortOffset, 0.25f, -4096, 4096, "%d px"))
	{
		tile.SetSortOffset((int32_t)sortOffset);
		m_History.Changed();
	}
	ImGui::Tooltip("On a Y-sorted tilemap, moves where this tile sorts down by this many of its pixels,\n"
		"e.g. a tree's top one tile above its trunk uses one tile's height to sort with the trunk");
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
	if (m_LocalTileset && m_History.IsEditing() && (force || (!ImGui::IsAnyItemActive() && m_DraggedPoint == -1 && !m_PaintingSlots)))
		m_History.Close(m_LocalTileset->SaveToText());
}

void TilesetView::ApplyState(const std::string& state)
{
	const std::filesystem::path filepath = m_LocalTileset->GetFilepath();
	m_LocalTileset->Load(filepath, std::vector<uint8_t>(state.begin(), state.end()));
	m_AddingPolygon = false;
	m_DraggedPoint = -1;
	m_PickingFrame = -1;
	m_PaintingSlots = false;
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

namespace
{
	// Colours for new terrains, in turn
	const Colour s_TerrainColours[] = {
		Colour(0.30f, 0.69f, 0.31f, 1.0f),
		Colour(0.13f, 0.59f, 0.95f, 1.0f),
		Colour(0.91f, 0.65f, 0.35f, 1.0f),
		Colour(0.61f, 0.15f, 0.69f, 1.0f),
		Colour(0.96f, 0.26f, 0.21f, 1.0f),
		Colour(0.62f, 0.62f, 0.62f, 1.0f),
	};

	// The first of the colours above, then of the named colours, that no terrain in the set has; random once they're all taken
	Colour NextTerrainColour(const TerrainSet& set)
	{
		auto taken = [&set](const Colour& colour)
			{
				return std::any_of(set.terrains.begin(), set.terrains.end(), [&colour](const Terrain& terrain) { return terrain.colour == colour; });
			};
		for (const Colour& colour : s_TerrainColours)
		{
			if (!taken(colour))
				return colour;
		}
		for (int named = 0; named < (int)Colours::RANDOM; named++)
		{
			const Colour colour((Colours)named);
			if (!taken(colour))
				return colour;
		}
		return Colour(Colours::RANDOM);
	}

	// The name with the lowest number after it that isn't taken
	template<typename Taken>
	std::string UniqueName(const std::string& name, Taken taken)
	{
		if (!taken(name))
			return name;
		for (int number = 2;; number++)
		{
			const std::string candidate = name + " " + std::to_string(number);
			if (!taken(candidate))
				return candidate;
		}
	}

	// A text box for a name; a name that's empty or taken isn't kept, and says why
	template<typename Taken>
	bool EditName(const char* label, std::string& name, Taken taken, std::string& warning)
	{
		char buffer[128];
		std::snprintf(buffer, sizeof(buffer), "%s", name.c_str());
		if (!ImGui::InputText(label, buffer, sizeof(buffer)))
			return false;
		const std::string edited = buffer;
		if (edited.empty())
			warning = "A name can't be empty";
		else if (edited != name && taken(edited))
			warning = "\"" + edited + "\" is already taken";
		else
		{
			warning.clear();
			name = edited;
			return true;
		}
		return false;
	}

	const char* s_ModeNames[] = { "Corners (2x2)", "Corners and Sides (3x3)" };
	const char* s_ModeTooltips[] = {
		"Paint each tile's 4 corners: 16 tiles join two terrains",
		"Paint each tile's centre and the 8 cells around it: 47 tiles join two terrains",
	};

	const ImVec4 s_HalfPaintedColour(1.0f, 0.6f, 0.1f, 1.0f);
	const ImU32 s_MissingColour = IM_COL32(235, 60, 50, 255);

	// A tile with some of its slots painted and some not
	bool IsHalfPainted(const TerrainSet& set, const TileTerrain& terrain)
	{
		bool anyPainted = false;
		bool anyEmpty = false;
		for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
		{
			if (!set.UsesSlot(slot))
				continue;
			anyPainted |= terrain.slots[slot] != TileTerrain::s_None;
			anyEmpty |= terrain.slots[slot] == TileTerrain::s_None;
		}
		// One terrain's edges may be painted as none, meeting nothing
		const bool oneTerrain = set.terrains.size() < 2;
		if (set.mode == TerrainSet::Mode::Corners)
			return !oneTerrain && anyPainted && anyEmpty;
		if (terrain.centre == TileTerrain::s_None)
			return anyPainted;
		return !oneTerrain && anyEmpty;
	}
}

void TilesetView::DrawTerrainSets()
{
	const std::vector<TerrainSet>& sets = m_LocalTileset->GetTerrainSets();
	if (m_SelectedTerrainSet >= (int)sets.size() || (m_SelectedTerrainSet < 0 && !sets.empty()))
		m_SelectedTerrainSet = sets.empty() ? -1 : 0;
	if (!ImGui::IsAnyItemActive())
		m_NameWarning.clear();

	auto setTaken = [&sets](const std::string& name)
		{
			return std::any_of(sets.begin(), sets.end(), [&name](const TerrainSet& set) { return set.name == name; });
		};

	if (sets.empty())
		ImGui::TextWrapped("A terrain set lets the Tilemap Editor pick each tile to fit its neighbours as you paint terrain.");
	if (ImGui::Button(ICON_FA_PLUS " Add Terrain Set"))
	{
		TerrainSet set;
		set.name = UniqueName("Terrain Set", setTaken);
		set.terrains.push_back({ "Terrain", s_TerrainColours[0] });
		m_LocalTileset->AddTerrainSet(set);
		m_SelectedTerrainSet = (int)sets.size() - 1;
		m_SelectedTerrain = 0;
		m_History.Changed();
	}
	if (m_SelectedTerrainSet < 0)
		return;

	if (sets.size() > 1)
	{
		if (ImGui::BeginCombo("Set", sets[(size_t)m_SelectedTerrainSet].name.c_str()))
		{
			for (size_t i = 0; i < sets.size(); i++)
			{
				ImGui::PushID((int)i);
				if (ImGui::Selectable(sets[i].name.c_str(), (int)i == m_SelectedTerrainSet))
				{
					m_SelectedTerrainSet = (int)i;
					m_SelectedTerrain = -1;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
	}

	const size_t setIndex = (size_t)m_SelectedTerrainSet;
	TerrainSet& set = m_LocalTileset->GetTerrainSet(setIndex);

	ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x);
	if (EditName("##SetName", set.name, setTaken, m_NameWarning))
		m_History.Changed();
	ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
	if (ImGui::Button(ICON_FA_TRASH_CAN "##Delete Terrain Set"))
	{
		m_LocalTileset->RemoveTerrainSet(setIndex);
		m_SelectedTerrainSet = -1;
		m_SelectedTerrain = -1;
		m_History.Changed();
		return;
	}
	ImGui::Tooltip("Delete Terrain Set");
	ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
	ImGui::TextUnformatted("Name");

	int mode = (int)set.mode;
	if (ImGui::Combo("Mode", &mode, s_ModeNames, IM_ARRAYSIZE(s_ModeNames)))
	{
		set.mode = (TerrainSet::Mode)mode;
		m_LocalTileset->TidyTerrains();
		m_History.Changed();
	}
	ImGui::Tooltip(s_ModeTooltips[mode]);

	int grid = (int)set.grid;
	const char* gridNames[] = { "Square", "Isometric" };
	if (ImGui::Combo("Grid", &grid, gridNames, IM_ARRAYSIZE(gridNames)))
	{
		set.grid = (TerrainSet::Grid)grid;
		m_History.Changed();
	}
	ImGui::Tooltip("How each tile's slots are drawn here: as a square, or as a diamond for isometric art");

	// Flips: off by default, as shaded art looks wrong mirrored
	const bool isometric = set.grid == TerrainSet::Grid::Isometric;
	const Ref<SubTexture2D> subTexture = m_LocalTileset->GetSubTexture();
	const bool squareTiles = subTexture->GetSpriteWidth() == subTexture->GetSpriteHeight();
	auto flipBox = [&](const char* label, bool& value)
		{
			if (ImGui::Checkbox(label, &value))
				m_History.Changed();
		};
	flipBox("Flip horizontally", set.flipHorizontally);
	if (!isometric)
	{
		ImGui::SameLine();
		flipBox("Flip vertically", set.flipVertically);
		if (squareTiles)
		{
			ImGui::SameLine();
			flipBox("Rotate", set.rotate);
		}
	}
	flipBox("Prefer drawn tiles", set.preferDrawnTiles);
	ImGui::Tooltip("Flipped tiles are only used where no drawn tile fits");
	ImGui::TextDisabled("Flips fill gaps in a set with mirrored or turned tiles.");

	if (m_SelectedTerrain >= (int)set.terrains.size())
		m_SelectedTerrain = -1;
	if (m_SelectedTerrain < 0 && !set.terrains.empty())
		m_SelectedTerrain = 0;

	DrawTerrains(set);
	DrawCoverage(setIndex, squareTiles);

	if (!m_NameWarning.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.3f, 1.0f), "%s", m_NameWarning.c_str());
}

void TilesetView::DrawCoverage(size_t setIndex, bool squareTiles)
{
	const TerrainSet& set = m_LocalTileset->GetTerrainSets()[setIndex];
	if (set.terrains.empty())
		return;
	ImGui::SeparatorText("Tiles");

	size_t halfPainted = 0;
	bool anyFrames = false;
	for (uint32_t i = 0; i < m_LocalTileset->GetNumberOfTiles(); i++)
	{
		const TileTerrain& terrain = m_LocalTileset->GetTile(i).GetTerrain();
		halfPainted += terrain.set == (int32_t)setIndex && IsHalfPainted(set, terrain) ? 1 : 0;
		anyFrames |= m_LocalTileset->GetTile(i).IsAnimated();
	}
	if (halfPainted > 0)
		ImGui::TextColored(s_HalfPaintedColour, "%zu %s half painted, outlined in orange", halfPainted, halfPainted == 1 ? "tile is" : "tiles are");
	if (anyFrames)
		ImGui::TextDisabled("Animation frames are greyed out: an animation's first tile stands for it.");

	// What each pair of terrains has, and the patterns it lacks
	TerrainSet allFlips = set;
	allFlips.flipHorizontally = true;
	allFlips.flipVertically = true;
	allFlips.rotate = true;
	const std::vector<AutoTile::PairCoverage> pairs = AutoTile::GetCoverage(*m_LocalTileset, setIndex);
	// A picked pattern the set no longer has, after its mode or terrains changed, is dropped
	if (m_PendingPattern && std::none_of(pairs.begin(), pairs.end(), [this](const AutoTile::PairCoverage& pair)
		{
			return std::any_of(pair.patterns.begin(), pair.patterns.end(), [this](const AutoTile::Pattern& pattern)
				{
					return pattern.centre == m_PendingPattern->centre && pattern.slots == m_PendingPattern->slots;
				});
		}))
		m_PendingPattern.reset();
	if (m_PendingPattern)
		ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "Click a tile to give it the picked pattern; right-click cancels.");
	const std::vector<AutoTile::PairCoverage> possible = AutoTile::GetCoverage(*m_LocalTileset, setIndex, AutoTile::AllowedFlips(allFlips, squareTiles));
	const float size = ImGui::GetFrameHeight() * 1.25f;
	const ImGuiStyle& style = ImGui::GetStyle();
	for (size_t p = 0; p < pairs.size(); p++)
	{
		const AutoTile::PairCoverage& pair = pairs[p];
		const std::string second = set.terrains[(size_t)pair.second].name;
		const std::string names = pair.first == TileTerrain::s_None ? second : set.terrains[(size_t)pair.first].name + " and " + second;
		ImGui::PushID((int)p);
		if (pair.joined)
		{
			std::string text = names + ": " + std::to_string(pair.withFlips) + " of " + std::to_string(pair.total);
			if (pair.withFlips > pair.drawn)
				text += ", " + std::to_string(pair.withFlips - pair.drawn) + " from flips";
			else if (p < possible.size() && possible[p].withFlips > pair.withFlips)
				text += ", " + std::to_string(possible[p].withFlips - pair.withFlips) + " more if flipped";
			ImGui::TextUnformatted(text.c_str());
		}
		else
			ImGui::TextDisabled("%s: no tiles join them yet, so they can't meet", names.c_str());

		// Every pattern, wrapped to the panel's width, outlined in red where no tile has it
		const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		for (size_t m = 0; m < pair.patterns.size(); m++)
		{
			if (m > 0)
			{
				ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
				if (ImGui::GetCursorScreenPos().x + size > right)
					ImGui::NewLine();
			}
			ImGui::PushID((int)m);
			const AutoTile::Pattern& pattern = pair.patterns[m];
			const bool picked = m_PendingPattern && m_PendingPattern->centre == pattern.centre && m_PendingPattern->slots == pattern.slots;
			const ImVec2 topLeft = ImGui::GetCursorScreenPos();
			if (ImGui::TerrainPattern("##Pattern", set, pattern, size))
			{
				if (picked)
					m_PendingPattern.reset();
				else
					m_PendingPattern = pattern;
			}
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			if (!pair.has[m])
				drawList->AddRect(ImVec2(topLeft.x - 1.0f, topLeft.y - 1.0f), ImVec2(topLeft.x + size + 1.0f, topLeft.y + size + 1.0f), s_MissingColour, 0.0f, 0, 2.0f);
			if (picked)
				drawList->AddRect(ImVec2(topLeft.x - 3.0f, topLeft.y - 3.0f), ImVec2(topLeft.x + size + 3.0f, topLeft.y + size + 3.0f),
					ImGui::GetColorU32(ImGuiCol_CheckMark), 0.0f, 0, 2.0f);
			// "No Grass tile with ..." becomes "Has a Grass tile with ..." where there's one
			const std::string description = pair.has[m] ? "Has a " + AutoTile::Describe(set, pattern).substr(3) : AutoTile::Describe(set, pattern);
			ImGui::Tooltip((description + "\nClick, then click a tile to give it these slots").c_str());
			ImGui::PopID();
		}
		ImGui::PopID();
	}
}

void TilesetView::DrawTerrains(TerrainSet& set)
{
	ImGui::SeparatorText("Terrains");
	auto terrainTaken = [&set](const std::string& name) { return set.FindTerrain(name) != TileTerrain::s_None; };

	const ImGuiStyle& style = ImGui::GetStyle();
	for (size_t i = 0; i < set.terrains.size(); i++)
	{
		Terrain& terrain = set.terrains[i];
		ImGui::PushID((int)i);
		if (ImGui::RadioButton("##Paint", m_SelectedTerrain == (int)i))
			m_SelectedTerrain = (int)i;
		ImGui::Tooltip("Paint this terrain on the tiles' grids");
		ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
		float colour[4] = { terrain.colour.r, terrain.colour.g, terrain.colour.b, terrain.colour.a };
		if (ImGui::ColorEdit4("##Colour", colour, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel))
		{
			terrain.colour = Colour(colour[0], colour[1], colour[2], colour[3]);
			m_History.Changed();
		}
		ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
		const float buttonWidth = ImGui::GetFrameHeight();
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 2.0f * (buttonWidth + style.ItemInnerSpacing.x));
		if (EditName("##Name", terrain.name, terrainTaken, m_NameWarning))
			m_History.Changed();
		ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
		ImGui::BeginDisabled(i == 0);
		const bool movedUp = ImGui::Button(ICON_FA_ARROW_UP "##Move Up", ImVec2(buttonWidth, 0.0f));
		ImGui::EndDisabled();
		ImGui::Tooltip("Move up, under the terrains below it");
		ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
		const bool removed = ImGui::Button(ICON_FA_TRASH_CAN "##Delete Terrain");
		ImGui::Tooltip("Delete Terrain");
		ImGui::PopID();
		if (movedUp)
		{
			m_LocalTileset->SwapTerrains((size_t)m_SelectedTerrainSet, i - 1, i);
			if (m_SelectedTerrain == (int)i || m_SelectedTerrain == (int)i - 1)
				m_SelectedTerrain = m_SelectedTerrain == (int)i ? (int)i - 1 : (int)i;
			m_History.Changed();
			break;
		}
		if (removed)
		{
			m_LocalTileset->RemoveTerrain((size_t)m_SelectedTerrainSet, i);
			if (m_SelectedTerrain >= (int)i)
				m_SelectedTerrain--;
			m_History.Changed();
			break;
		}
	}

	if (ImGui::Button(ICON_FA_PLUS " Add Terrain"))
	{
		set.terrains.push_back({ UniqueName("Terrain", terrainTaken), NextTerrainColour(set) });
		m_SelectedTerrain = (int)set.terrains.size() - 1;
		m_History.Changed();
	}
	ImGui::TextDisabled("Paint the grid over each tile on the right; right-click clears.");
	if (set.mode == TerrainSet::Mode::CornersAndSides)
	{
		ImGui::TextDisabled("A tile's centre puts it in the set.");
		if (set.terrains.size() > 1)
			ImGui::TextDisabled("A terrain lies under the ones below it in the list: their tiles draw the edge between them.");
	}
}

void TilesetView::DrawTerrainGrids(const ImVec2& imageTopLeft, const ImVec2& tileSize)
{
	const bool hovered = ImGui::IsItemHovered();
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right))
	{
		m_PaintingSlots = false;
		m_IgnoreUntilRelease = false;
	}
	if (m_SelectedTerrainSet < 0 || m_SelectedTerrainSet >= (int)m_LocalTileset->GetTerrainSets().size())
		return;

	const size_t setIndex = (size_t)m_SelectedTerrainSet;
	const TerrainSet& set = m_LocalTileset->GetTerrainSets()[setIndex];
	const Ref<SubTexture2D> subTexture = m_LocalTileset->GetSubTexture();
	const uint32_t cellsWide = subTexture->GetCellsWide();
	const uint32_t cellsTall = subTexture->GetCellsTall();

	// Each tile's slots in the grid's space, mapped as a tilemap maps its cells; an isometric diamond sits at the image's bottom
	const bool isometric = set.grid == TerrainSet::Grid::Isometric;
	const TilemapComponent::Orientation orientation = isometric ? TilemapComponent::Orientation::isometric : TilemapComponent::Orientation::orthogonal;
	const float width = tileSize.x;
	const float groundHeight = isometric ? std::min(tileSize.y, tileSize.x * 0.5f) : tileSize.y;
	const float top = tileSize.y - groundHeight;
	const float cellHeight = groundHeight / width;
	const float shiftX = isometric ? 0.5f : 0.0f;
	auto gridToScreen = [&](ImVec2 origin, float gridX, float gridY)
		{
			const Vector2f local = TilemapComponent::GridToLocal(orientation, cellHeight, Vector2f(gridX, gridY));
			return ImVec2(origin.x + width * (shiftX + local.x), origin.y + top - local.y * width);
		};
	// The inverse of GridToLocal for the two layouts
	auto screenToGrid = [&](ImVec2 offset)
		{
			const float x = offset.x / width - shiftX;
			const float y = -(offset.y - top) / width;
			if (isometric)
				return Vector2f(x - y / cellHeight, -x - y / cellHeight);
			return Vector2f(x, -y / cellHeight);
		};

	// Regions of the unit grid square: a slot, the centre, or unused
	constexpr int s_Centre = -1;
	constexpr int s_Unused = -2;
	struct Region
	{
		float x0, y0, x1, y1;
		int slot;
	};
	std::vector<Region> regions;
	if (set.mode == TerrainSet::Mode::Corners)
	{
		const int quadrants[2][2] = { { TileTerrain::TopLeft, TileTerrain::TopRight }, { TileTerrain::BottomLeft, TileTerrain::BottomRight } };
		for (int row = 0; row < 2; row++)
			for (int column = 0; column < 2; column++)
				regions.push_back({ column * 0.5f, row * 0.5f, (column + 1) * 0.5f, (row + 1) * 0.5f, quadrants[row][column] });
	}
	else
	{
		const int cells[3][3] = {
			{ TileTerrain::TopLeft, TileTerrain::Top, TileTerrain::TopRight },
			{ TileTerrain::Left, s_Centre, TileTerrain::Right },
			{ TileTerrain::BottomLeft, TileTerrain::Bottom, TileTerrain::BottomRight } };
		for (int row = 0; row < 3; row++)
		{
			for (int column = 0; column < 3; column++)
			{
				const int slot = cells[row][column];
				const bool unused = slot != s_Centre && !set.UsesSlot((size_t)slot);
				regions.push_back({ column / 3.0f, row / 3.0f, (column + 1) / 3.0f, (row + 1) / 3.0f, unused ? s_Unused : slot });
			}
		}
	}

	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const ImU32 lineColour = ImColor(ImVec4(1.0f, 1.0f, 1.0f, 0.25f));
	const ImU32 tileLineColour = ImColor(ImVec4(0.05f, 0.05f, 0.05f, 0.9f));
	const ImU32 unusedColour = ImColor(ImVec4(0.1f, 0.1f, 0.1f, 0.6f));
	const ImU32 otherSetColour = ImColor(ImVec4(0.0f, 0.0f, 0.0f, 0.35f));
	const ImU32 frameColour = ImColor(ImVec4(0.0f, 0.0f, 0.0f, 0.6f));
	std::vector<bool> isFrame(m_LocalTileset->GetNumberOfTiles(), false);
	for (uint32_t i = 0; i < m_LocalTileset->GetNumberOfTiles(); i++)
	{
		for (const Tile::Frame& frame : m_LocalTileset->GetTile(i).GetFrames())
		{
			if (frame.tile != i && frame.tile < isFrame.size())
				isFrame[frame.tile] = true;
		}
	}
	const ImU32 halfPaintedColour = ImColor(s_HalfPaintedColour);

	for (uint32_t row = 0; row < cellsTall; row++)
	{
		for (uint32_t column = 0; column < cellsWide; column++)
		{
			const ImVec2 origin(imageTopLeft.x + column * tileSize.x, imageTopLeft.y + row * tileSize.y);
			const ImVec2 end(origin.x + tileSize.x, origin.y + tileSize.y);
			const size_t tileIndex = (size_t)row * cellsWide + column;
			if (tileIndex < isFrame.size() && isFrame[tileIndex])
			{
				drawList->AddRectFilled(origin, end, frameColour);
				continue;
			}
			const TileTerrain& terrain = m_LocalTileset->GetTile(column, row).GetTerrain();
			const bool inThisSet = terrain.set == (int32_t)setIndex;
			if (terrain.set != TileTerrain::s_None && !inThisSet)
				drawList->AddRectFilled(origin, end, otherSetColour);

			for (const Region& region : regions)
			{
				const ImVec2 a = gridToScreen(origin, region.x0, region.y0);
				const ImVec2 b = gridToScreen(origin, region.x1, region.y0);
				const ImVec2 c = gridToScreen(origin, region.x1, region.y1);
				const ImVec2 d = gridToScreen(origin, region.x0, region.y1);
				const int32_t value = !inThisSet || region.slot == s_Unused ? TileTerrain::s_None
					: region.slot == s_Centre ? terrain.centre : terrain.slots[(size_t)region.slot];
				if (region.slot == s_Unused)
					drawList->AddQuadFilled(a, b, c, d, unusedColour);
				else if (value >= 0 && (size_t)value < set.terrains.size())
					drawList->AddQuadFilled(a, b, c, d, ImGui::TerrainColour(set, value, 0.7f));
				drawList->AddQuad(a, b, c, d, lineColour);
			}
			drawList->AddRect(origin, end, tileLineColour);
			if (inThisSet && IsHalfPainted(set, terrain))
				drawList->AddRect(ImVec2(origin.x + 1.0f, origin.y + 1.0f), ImVec2(end.x - 1.0f, end.y - 1.0f), halfPaintedColour, 0.0f, 0, 2.0f);
		}
	}

	// A picked missing pattern goes on the tile clicked next; right-click cancels it
	if (m_PendingPattern && hovered)
	{
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
		{
			m_PendingPattern.reset();
			m_IgnoreUntilRelease = true;
			return;
		}
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			const ImVec2 mouse = ImGui::GetMousePos();
			const int column = (int)std::floor((mouse.x - imageTopLeft.x) / tileSize.x);
			const int row = (int)std::floor((mouse.y - imageTopLeft.y) / tileSize.y);
			m_IgnoreUntilRelease = true;
			if (column < 0 || row < 0 || column >= (int)cellsWide || row >= (int)cellsTall)
				return;
			const uint32_t tileIndex = (uint32_t)row * cellsWide + (uint32_t)column;
			if (m_LocalTileset->IsAnimationFrame(tileIndex))
				return;
			TileTerrain terrain;
			terrain.set = (int32_t)setIndex;
			terrain.centre = m_PendingPattern->centre == AutoTile::s_Any ? TileTerrain::s_None : m_PendingPattern->centre;
			for (size_t slot = 0; slot < TileTerrain::SlotCount; slot++)
			{
				int32_t value = m_PendingPattern->slots[slot];
				// A corner that matches any terrain takes the earlier of its two sides, as the pattern shows it
				if (value == AutoTile::s_Any)
					value = std::min(m_PendingPattern->slots[(slot + TileTerrain::SlotCount - 1) % TileTerrain::SlotCount], m_PendingPattern->slots[(slot + 1) % TileTerrain::SlotCount]);
				terrain.slots[slot] = set.UsesSlot(slot) ? value : TileTerrain::s_None;
			}
			m_PendingPattern.reset();
			if (terrain != m_LocalTileset->GetTile(tileIndex).GetTerrain())
			{
				m_LocalTileset->SetTileTerrain(tileIndex, terrain);
				m_History.Changed();
			}
			return;
		}
	}

	if (m_IgnoreUntilRelease)
		return;

	// Left paints the selected terrain, right clears; dragging paints each region it reaches
	const bool paint = ImGui::IsMouseDown(ImGuiMouseButton_Left) && m_SelectedTerrain >= 0 && m_SelectedTerrain < (int)set.terrains.size();
	const bool clear = ImGui::IsMouseDown(ImGuiMouseButton_Right);
	const bool starting = ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
	if (!(paint || clear) || !(hovered && (starting || m_PaintingSlots)))
		return;

	const ImVec2 mouse = ImGui::GetMousePos();
	const int column = (int)std::floor((mouse.x - imageTopLeft.x) / tileSize.x);
	const int row = (int)std::floor((mouse.y - imageTopLeft.y) / tileSize.y);
	if (column < 0 || row < 0 || column >= (int)cellsWide || row >= (int)cellsTall)
		return;
	const ImVec2 origin(imageTopLeft.x + column * tileSize.x, imageTopLeft.y + row * tileSize.y);
	const Vector2f grid = screenToGrid(ImVec2(mouse.x - origin.x, mouse.y - origin.y));
	const Region* hit = nullptr;
	for (const Region& region : regions)
	{
		if (grid.x >= region.x0 && grid.x < region.x1 && grid.y >= region.y0 && grid.y < region.y1)
		{
			hit = &region;
			break;
		}
	}
	m_PaintingSlots = true;
	if (!hit || hit->slot == s_Unused)
		return;

	const uint32_t tileIndex = (uint32_t)row * cellsWide + (uint32_t)column;
	if (m_LocalTileset->IsAnimationFrame(tileIndex))
		return;
	const TileTerrain old = m_LocalTileset->GetTile(tileIndex).GetTerrain();
	TileTerrain changed = old;
	if (paint)
	{
		// Painting a tile of another set moves it into this one
		if (changed.set != (int32_t)setIndex)
		{
			changed = TileTerrain();
			changed.set = (int32_t)setIndex;
		}
		if (hit->slot == s_Centre)
			changed.centre = m_SelectedTerrain;
		else
			changed.slots[(size_t)hit->slot] = m_SelectedTerrain;
	}
	else if (changed.set == (int32_t)setIndex)
	{
		// Clearing the centre takes the tile out of the set
		if (hit->slot == s_Centre)
			changed = TileTerrain();
		else
			changed.slots[(size_t)hit->slot] = TileTerrain::s_None;
		// A Corners tile with no corners left leaves the set
		if (set.mode == TerrainSet::Mode::Corners && TerrainSet::CornerCentre(changed.slots) == TileTerrain::s_None)
			changed = TileTerrain();
	}
	if (changed != old)
	{
		m_LocalTileset->SetTileTerrain(tileIndex, changed);
		m_History.Changed();
	}
}
