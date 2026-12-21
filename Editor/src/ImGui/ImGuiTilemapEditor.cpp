#include "ImGuiTilemapEditor.h"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

#include "IconsFontAwesome6.h"
#include "Events/SceneEvent.h"

#include "Renderer/Renderer2D.h"
#include "Input/Input.h"
#include "Input/KeyCodes.h"
#include "Input/MouseButtonCodes.h"
#include "ImGui/ImGuiUtilities.h"
#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Events/MouseEvent.h"
#include "Logging/Instrumentor.h"
#include "Math/Random.h"
#include "math/Vector2f.h"
#include "History/SceneHistory.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "Events/Event.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <queue>
#include <utility>

TilemapEditor::TilemapEditor(bool* show, Ref<SceneHistory> history)
	:Layer("Tilemap Editor"), m_Show(show), m_History(history)
{
	m_HoveredCoords[0] = -1;
	m_HoveredCoords[1] = -1;
}

void TilemapEditor::OnImGuiRender()
{
	PROFILE_FUNCTION();

	if (!*m_Show)
	{
		m_TilemapComp = nullptr;
		return;
	}

	if (m_TilemapComp == nullptr)
		return;

	if (m_TilemapComp->tileset)
	{
		bool updateSelectedTiles = false;
		if (m_Rows != m_TilemapComp->tileset->GetSubTexture()->GetCellsTall())
			updateSelectedTiles = true;
		else if (m_Columns != m_TilemapComp->tileset->GetSubTexture()->GetCellsWide())
			updateSelectedTiles = true;

		if (updateSelectedTiles)
		{
			m_SelectedTiles.clear();
			m_SelectedTiles.resize((size_t)(m_TilemapComp->tileset->GetSubTexture()->GetCellsTall()));
			for (size_t i = 0; i < m_TilemapComp->tileset->GetSubTexture()->GetCellsTall(); i++)
			{
				m_SelectedTiles[i].resize((size_t)(m_TilemapComp->tileset->GetSubTexture()->GetCellsWide()));
			}
			m_Rows = m_TilemapComp->tileset->GetSubTexture()->GetCellsTall();
			m_Columns = m_TilemapComp->tileset->GetSubTexture()->GetCellsWide();
		}
	}

	// Big enough for the title bar, brush buttons, whole tileset and coords row
	ImVec2 windowSize(0, 0);
	if (m_TilemapComp->tileset && m_TilemapComp->tileset->GetSubTexture()->GetTexture())
	{
		Ref<Texture> texture = m_TilemapComp->tileset->GetSubTexture()->GetTexture();
		const ImGuiStyle& style = ImGui::GetStyle();
		windowSize.x = (float)texture->GetWidth() + style.WindowPadding.x * 2.0f + style.ScrollbarSize;
		windowSize.y = (float)texture->GetHeight() + 5.0f + ImGui::GetFrameHeight() + style.WindowPadding.y * 2.0f
			+ ImGui::GetFrameHeightWithSpacing() * 2.0f + style.ItemSpacing.y;
	}
	// Docked with the Hierarchy the first time, or centred if the Hierarchy isn't docked
	const ImGuiWindow* hierarchy = ImGui::FindWindowByName(ICON_FA_SITEMAP " Hierarchy");
	if (hierarchy && hierarchy->DockId != 0)
		ImGui::SetNextWindowDockID(hierarchy->DockId, ImGuiCond_FirstUseEver);
	else
		ImGui::CentreNextWindowOnFirstUse(windowSize);
	if (ImGui::Begin("Tilemap Editor", m_Show))
	{
		bool selected = false;

		// Stamp ---------------------------------
		selected = m_DrawMode == DrawMode::Stamp;
		if (!selected)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		if (ImGui::Button(ICON_FA_PEN))
			m_DrawMode = DrawMode::Stamp;
		ImGui::Tooltip("Stamp Brush");
		if (!selected)
			ImGui::PopStyleColor();
		// Random ---------------------------------
		ImGui::SameLine();
		selected = m_DrawMode == DrawMode::Random;
		if (!selected)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		if (ImGui::Button(ICON_FA_DICE))
			m_DrawMode = DrawMode::Random;
		ImGui::Tooltip("Random Brush");
		if (!selected)
			ImGui::PopStyleColor();
		// Fill ---------------------------------
		ImGui::SameLine();
		selected = m_DrawMode == DrawMode::Fill;
		if (!selected)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		if (ImGui::Button(ICON_FA_FILL_DRIP))
			m_DrawMode = DrawMode::Fill;
		ImGui::Tooltip("Bucket Fill Tool");
		if (!selected)
			ImGui::PopStyleColor();
		// Rect ---------------------------------
		ImGui::SameLine();
		selected = m_DrawMode == DrawMode::Rect;
		if (!selected)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		if (ImGui::Button(ICON_FA_SQUARE))
			m_DrawMode = DrawMode::Rect;
		ImGui::Tooltip("Shape Fill Tool");
		if (!selected)
			ImGui::PopStyleColor();

		// Flips ---------------------------------
		ImGui::SameLine();
		ImGui::TextDisabled("|");
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ARROWS_LEFT_RIGHT))
			m_BrushFlips ^= TilemapComponent::s_FlipHorizontal;
		ImGui::Tooltip("Flip Horizontally (X)");
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ARROWS_UP_DOWN))
			m_BrushFlips ^= TilemapComponent::s_FlipVertical;
		ImGui::Tooltip("Flip Vertically (Y)");
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ROTATE_LEFT))
			m_BrushFlips = TilemapComponent::RotateFlips(m_BrushFlips, false);
		ImGui::Tooltip("Rotate Left (Shift+Z)");
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_ROTATE_RIGHT))
			m_BrushFlips = TilemapComponent::RotateFlips(m_BrushFlips, true);
		ImGui::Tooltip("Rotate Right (Z)");
		ImGui::SameLine();
		const std::string flips = TilemapComponent::FlipsToText(m_BrushFlips);
		if (ImGui::Button(flips.empty() ? "Not flipped###Flips" : ("Flipped " + flips + "###Flips").c_str()))
			m_BrushFlips = 0;
		ImGui::Tooltip("h: horizontal, v: vertical, d: diagonal. Click to clear");

		if (m_TilemapComp->tileset)
		{
			ImVec2 displaySize;
			if (m_TilemapComp->tileset->GetSubTexture()->GetTexture())
			{
				displaySize = ImVec2((float)m_TilemapComp->tileset->GetSubTexture()->GetTexture()->GetWidth(),
					(float)m_TilemapComp->tileset->GetSubTexture()->GetTexture()->GetHeight());
			}
			else
			{
				displaySize = ImVec2(100, 100);
			}
			ImGuiWindowFlags window_flags_image = ImGuiWindowFlags_HorizontalScrollbar;
			ImGui::BeginChild("Tileset Texture",
				ImVec2(ImGui::GetContentRegionAvail().x, displaySize.y + 5.0f),
				false, window_flags_image);
			const ImVec2 p = ImGui::GetCursorScreenPos();

			ImGui::Image(m_TilemapComp->tileset->GetSubTexture()->GetTexture(), displaySize);

			ImDrawList* draw_list = ImGui::GetWindowDrawList();
			const ImU32 lineColour = ImColor(ImVec4(0.5f, 0.5f, 0.5f, 0.5f));
			const ImU32 selectionColour = ImColor(ImVec4(0.1f, 0.1f, 0.5f, 0.5f));
			const ImU32 selectionColourOutline = ImColor(ImVec4(0.2f, 0.2f, 0.7f, 0.7f));
			//Horizontal Lines
			for (uint32_t i = 0; i <= m_Rows; i++)
			{
				float y = (float)(m_TilemapComp->tileset->GetSubTexture()->GetSpriteHeight() * i);
				draw_list->AddLine(ImVec2(p.x, p.y + y), ImVec2(p.x + displaySize.x, p.y + y), lineColour);
			}
			//Vertical Lines
			for (uint32_t i = 0; i <= m_Columns; i++)
			{
				float x = (float)(m_TilemapComp->tileset->GetSubTexture()->GetSpriteWidth() * i);
				draw_list->AddLine(ImVec2(p.x + x, p.y), ImVec2(p.x + x, p.y + displaySize.y), lineColour);
			}

			ImVec2 spriteSize((float)m_TilemapComp->tileset->GetSubTexture()->GetSpriteWidth(), (float)m_TilemapComp->tileset->GetSubTexture()->GetSpriteHeight());

			if (ImGui::IsItemHovered())
			{
				static float s_BeginClickPosX;
				static float s_BeginClickPosY;
				if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				{
					s_BeginClickPosX = ImGui::GetMousePos().x - p.x;
					s_BeginClickPosY = ImGui::GetMousePos().y - p.y;
					// The image can be wider than its whole tiles
					const int cellX = (int)std::floor(s_BeginClickPosX / spriteSize.x);
					const int cellY = (int)std::floor(s_BeginClickPosY / spriteSize.y);
					if (cellX >= 0 && cellY >= 0 && cellX < (int)m_Columns && cellY < (int)m_Rows)
					{
						if (!ImGui::GetIO().KeyCtrl)
						{
							for (auto& row : m_SelectedTiles)
							{
								std::fill(row.begin(), row.end(), false);
							}
						}
						m_SelectedTiles[cellY][cellX] = !m_SelectedTiles[cellY][cellX];
					}
				}

				if (ImGui::IsMouseDragging(ImGuiMouseButton_Left))
				{
					float currentClickPosX = ImGui::GetMousePos().x - p.x;
					float currentClickPosY = ImGui::GetMousePos().y - p.y;

					size_t cellXMin = (size_t)std::max(0.0f, std::floor(std::min(s_BeginClickPosX, currentClickPosX) / spriteSize.x));
					size_t cellYMin = (size_t)std::max(0.0f, std::floor(std::min(s_BeginClickPosY, currentClickPosY) / spriteSize.y));

					size_t cellXMax = std::min((size_t)m_Columns, (size_t)std::max(0.0f, std::ceil(std::max(s_BeginClickPosX, currentClickPosX) / spriteSize.x)));
					size_t cellYMax = std::min((size_t)m_Rows, (size_t)std::max(0.0f, std::ceil(std::max(s_BeginClickPosY, currentClickPosY) / spriteSize.y)));

					if (!ImGui::GetIO().KeyCtrl)
					{
						for (auto& row : m_SelectedTiles)
						{
							std::fill(row.begin(), row.end(), false);
						}
					}

					for (size_t i = cellYMin; i < cellYMax; i++)
					{
						for (size_t j = cellXMin; j < cellXMax; j++)
						{
							m_SelectedTiles[i][j] = true;
						}
					}
				}
			}
			for (size_t i = 0; i < m_SelectedTiles.size(); i++)
			{
				for (size_t j = 0; j < m_SelectedTiles[i].size(); j++)
				{
					if (m_SelectedTiles[i][j])
					{
						ImVec2 topLeft(j * spriteSize.x + p.x, i * spriteSize.y + p.y);
						ImVec2 bottomRight(j * spriteSize.x + p.x + spriteSize.x, i * spriteSize.y + p.y + spriteSize.y);
						draw_list->AddRectFilled(topLeft, bottomRight, selectionColour);
						draw_list->AddRect(topLeft, bottomRight, selectionColourOutline);
					}
				}
			}

			ImGui::EndChild();

			ImGui::DragInt2("Coords", m_HoveredCoords);
		}
	}
	ImGui::End();
}

void TilemapEditor::OnEvent(Event& e)
{
	EventDispatcher dispatcher(e);
	dispatcher.Dispatch<SceneChangedEvent>([this](SceneChangedEvent& event) {
		Hide();
		return false;
		});

	dispatcher.Dispatch<MouseButtonPressedEvent>([](MouseButtonPressedEvent& event) {
		return false;
		});

	dispatcher.Dispatch<MouseButtonReleasedEvent>([](MouseButtonReleasedEvent& event) {
		return false;
		});
}

void TilemapEditor::OnRender(const Vector3f& mousePosition)
{
	if (!m_TilemapComp || !m_TransformComp || !m_TilemapComp->tileset)
		return;

	Vector3f localPosition = mousePosition * Matrix4x4::Inverse(m_TransformComp->GetWorldMatrix());
	Matrix4x4 tileTransform;

	// Set even off the map, so a rectangle can be dragged from outside it; a staggered map has no cells
	Astar::GridCoord hovered(-1, -1);
	m_TilemapComp->LocalToCell(Vector2f(localPosition.x, localPosition.y), hovered);
	m_HoveredCoords[0] = hovered.x;
	m_HoveredCoords[1] = hovered.y;

	HandleFlipKeys();

	if (IsHovered())
	{
		if (Input::IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !m_Painting && !Input::IsKeyPressed(KEY_LEFT_ALT))
		{
			m_History->Begin(*m_TilemapEntity.GetScene(), SetTilesCommand::KeyOf(m_TilemapEntity), CreateScope<SetTilesCommand>(m_TilemapEntity));
			m_Painting = true;
			m_RectStartCoords[0] = m_HoveredCoords[0];
			m_RectStartCoords[1] = m_HoveredCoords[1];
		}
		else if (Input::IsKeyPressed(KEY_LEFT_SHIFT) && !m_Painting && !Input::IsKeyPressed(KEY_LEFT_ALT))
		{
			m_RectStartCoords[0] = m_HoveredCoords[0];
			m_RectStartCoords[1] = m_HoveredCoords[1];
		}

		if (Input::IsKeyPressed(KEY_LEFT_SHIFT))
		{
			if (m_DrawMode == TilemapEditor::DrawMode::Rect)
			{
				int minX = std::max(0, std::min(m_RectStartCoords[0], m_HoveredCoords[0]));
				int maxX = std::min((int)m_TilemapComp->tilesWide - 1, std::max(m_RectStartCoords[0], m_HoveredCoords[0]));
				int minY = std::max(0, std::min(m_RectStartCoords[1], m_HoveredCoords[1]));
				int maxY = std::min((int)m_TilemapComp->tilesHigh - 1, std::max(m_RectStartCoords[1], m_HoveredCoords[1]));

				for (int y = minY; y <= maxY; y++)
				{
					for (int x = minX; x <= maxX; x++)
					{
						tileTransform = GetTileTransform(x, y);
						Renderer2D::DrawQuad(tileTransform, Colour(1.0f, 0.0f, 0.0f, 0.6f));
					}
				}
			}
			else
			{
				Renderer2D::DrawQuad(GetTileTransform(m_HoveredCoords[0], m_HoveredCoords[1]), Colour(1.0f, 0.0f, 0.0f, 0.6f));
			}
		}
		else if (HasSelection())
		{
			if (m_DrawMode == TilemapEditor::DrawMode::Stamp)
			{
				for (const StampCell& stampCell : GetStamp())
				{
					const int tileX = m_HoveredCoords[0] + stampCell.column;
					const int tileY = m_HoveredCoords[1] + stampCell.row;
					if (tileX < (int)m_TilemapComp->tilesWide && tileY < (int)m_TilemapComp->tilesHigh)
						DrawTile(tileX, tileY, stampCell.cell);
				}
			}
			else if (m_DrawMode == TilemapEditor::DrawMode::Rect && Input::IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
			{
				int minX = std::min(m_RectStartCoords[0], m_HoveredCoords[0]);
				int maxX = std::max(m_RectStartCoords[0], m_HoveredCoords[0]);
				int minY = std::min(m_RectStartCoords[1], m_HoveredCoords[1]);
				int maxY = std::max(m_RectStartCoords[1], m_HoveredCoords[1]);

				const uint32_t cell = GetFirstSelectedTile();
				for (int y = minY; y <= maxY; y++)
				{
					for (int x = minX; x <= maxX; x++)
						DrawTile(x, y, cell);
				}
			}
			else
			{
				DrawTile(m_HoveredCoords[0], m_HoveredCoords[1], GetFirstSelectedTile());
			}
		}

		if (Input::IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
		{
			if (Input::IsKeyPressed(KEY_LEFT_ALT))
			{
				// Picks up the cell's flips too
				const uint32_t pickedCell = m_TilemapComp->tiles[m_HoveredCoords[1]][m_HoveredCoords[0]];
				const uint32_t pickedTile = TilemapComponent::TileOf(pickedCell);

				if (pickedTile > 0 && m_Columns > 0 && pickedTile <= m_Rows * m_Columns)
				{
					div_t div = std::div((int)pickedTile - 1, (int)m_Columns);
					for (auto& row : m_SelectedTiles)
					{
						std::fill(row.begin(), row.end(), false);
					}
					m_SelectedTiles[div.quot][div.rem] = true;
					m_BrushFlips = TilemapComponent::FlipsOf(pickedCell);
				}
			}
			else if (Input::IsKeyPressed(KEY_LEFT_SHIFT))
			{
				switch (m_DrawMode)
				{
				case TilemapEditor::DrawMode::Stamp:
				case TilemapEditor::DrawMode::Random:
					m_TilemapComp->tiles[m_HoveredCoords[1]][m_HoveredCoords[0]] = 0;
					break;
				case TilemapEditor::DrawMode::Fill:
					FloodFillTile(m_HoveredCoords[0], m_HoveredCoords[1], true);
					break;
				case TilemapEditor::DrawMode::Rect:
					break;

				}
				m_TilemapComp->Rebuild();
			}
			else if (HasSelection())
			{
				switch (m_DrawMode)
				{
				case TilemapEditor::DrawMode::Stamp:
					ApplyStamp(m_HoveredCoords[0], m_HoveredCoords[1]);
					break;
				case TilemapEditor::DrawMode::Random:
					m_TilemapComp->tiles[m_HoveredCoords[1]][m_HoveredCoords[0]] = GetRandomSelectedTile();
					break;
				case TilemapEditor::DrawMode::Fill:
					FloodFillTile(m_HoveredCoords[0], m_HoveredCoords[1], false);
					break;
				case TilemapEditor::DrawMode::Rect:
					break;
				default:
					break;
				}
				m_TilemapComp->Rebuild();
			}
		}
	}

	if (!Input::IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && m_Painting)
	{
		if (m_DrawMode == DrawMode::Rect)
		{
			int minX = std::max(0, std::min(m_RectStartCoords[0], m_HoveredCoords[0]));
			int maxX = std::min((int)m_TilemapComp->tilesWide - 1, std::max(m_RectStartCoords[0], m_HoveredCoords[0]));
			int minY = std::max(0, std::min(m_RectStartCoords[1], m_HoveredCoords[1]));
			int maxY = std::min((int)m_TilemapComp->tilesHigh - 1, std::max(m_RectStartCoords[1], m_HoveredCoords[1]));

			if (Input::IsKeyPressed(KEY_LEFT_SHIFT))
			{
				for (int y = minY; y <= maxY; y++)
				{
					for (int x = minX; x <= maxX; x++)
					{
						m_TilemapComp->tiles[y][x] = 0;
					}
				}
			}
			else
			{
				for (int y = minY; y <= maxY; y++)
				{
					for (int x = minX; x <= maxX; x++)
					{
						m_TilemapComp->tiles[y][x] = GetRandomSelectedTile();
					}
				}
			}
			m_TilemapComp->Rebuild();
		}

		m_Painting = false;
		m_History->End(*m_TilemapEntity.GetScene());
	}
}

void TilemapEditor::Show()
{
	*m_Show = true;
}

void TilemapEditor::Hide()
{
	*m_Show = false;
	m_TilemapComp = nullptr;
}

void TilemapEditor::FloodFillTile(uint32_t x, uint32_t y, bool erase)
{
	uint32_t originalTileType = m_TilemapComp->tiles[y][x];
	if (erase && originalTileType == 0)
		return;

	// Use iterative approach to avoid stack overflow
	std::queue<std::pair<uint32_t, uint32_t>> queue;
	queue.push({ x, y });

	std::vector<bool> visited(m_TilemapComp->tilesWide * m_TilemapComp->tilesHigh, false);
	visited[y * m_TilemapComp->tilesWide + x] = true;

	while (!queue.empty())
	{
		auto [currX, currY] = queue.front();
		queue.pop();

		if (m_TilemapComp->tiles[currY][currX] != originalTileType)
			continue;

		m_TilemapComp->tiles[currY][currX] = erase ? 0 : GetRandomSelectedTile();

		// 4 neighbours, or 6 on hex maps
		for (const Astar::GridCoord& neighbour : m_TilemapComp->GetCellNeighbours(Astar::GridCoord((int)currX, (int)currY)))
		{
			const int nx = neighbour.x;
			const int ny = neighbour.y;
			if (nx >= 0 && nx < (int)m_TilemapComp->tilesWide && ny >= 0 && ny < (int)m_TilemapComp->tilesHigh)
			{
				if (!visited[ny * m_TilemapComp->tilesWide + nx] && m_TilemapComp->tiles[ny][nx] == originalTileType)
				{
					visited[ny * m_TilemapComp->tilesWide + nx] = true;
					queue.push({ (uint32_t)nx, (uint32_t)ny });
				}
			}
		}
	}
}

uint32_t TilemapEditor::GetRandomSelectedTile()
{
	std::vector<uint32_t> selection;
	for (size_t i = 0; i < m_SelectedTiles.size(); i++)
	{
		for (size_t j = 0; j < m_SelectedTiles[i].size(); j++)
		{
			if (m_SelectedTiles[i][j])
				selection.push_back((uint32_t)(i * m_SelectedTiles[i].size() + j));
		}
	}

	if (selection.empty())
		return 0;

	if (selection.size() == 1)
		return (selection.at(0) + 1) | m_BrushFlips;

	float totalProbabilites = 0.0f;

	for (uint32_t index : selection) {
		const Tile& tile = m_TilemapComp->tileset->GetTile(index);
		totalProbabilites += (float)tile.GetProbability();
	}

	float randomValue = Random::FloatInRange(0.0f, totalProbabilites);

	float cumulativeProbability = 0.0f;
	for (uint32_t index : selection) {
		const Tile& tile = m_TilemapComp->tileset->GetTile(index);
		cumulativeProbability += (float)tile.GetProbability();
		if (randomValue <= cumulativeProbability) {
			return (index + 1) | m_BrushFlips;
		}
	}

	return 0;
}

uint32_t TilemapEditor::GetFirstSelectedTile() const
{
	for (size_t i = 0; i < m_SelectedTiles.size(); i++)
	{
		for (size_t j = 0; j < m_SelectedTiles[i].size(); j++)
		{
			if (m_SelectedTiles[i][j])
				return (uint32_t)(i * m_SelectedTiles[i].size() + j + 1) | m_BrushFlips;
		}
	}
	return 0;
}

std::vector<TilemapEditor::StampCell> TilemapEditor::GetStamp() const
{
	int minColumn = std::numeric_limits<int>::max();
	int minRow = std::numeric_limits<int>::max();
	int maxColumn = -1;
	int maxRow = -1;
	for (size_t row = 0; row < m_SelectedTiles.size(); ++row)
	{
		for (size_t column = 0; column < m_SelectedTiles[row].size(); ++column)
		{
			if (!m_SelectedTiles[row][column])
				continue;
			minColumn = std::min(minColumn, (int)column);
			minRow = std::min(minRow, (int)row);
			maxColumn = std::max(maxColumn, (int)column);
			maxRow = std::max(maxRow, (int)row);
		}
	}

	std::vector<StampCell> stamp;
	if (maxColumn < 0)
		return stamp;

	// The layout turns with the tiles: diagonal first, then horizontal, then vertical
	const bool diagonal = m_BrushFlips & TilemapComponent::s_FlipDiagonal;
	const int width = diagonal ? maxRow - minRow + 1 : maxColumn - minColumn + 1;
	const int height = diagonal ? maxColumn - minColumn + 1 : maxRow - minRow + 1;
	for (int row = minRow; row <= maxRow; ++row)
	{
		for (int column = minColumn; column <= maxColumn; ++column)
		{
			if (!m_SelectedTiles[row][column])
				continue;
			int x = column - minColumn;
			int y = row - minRow;
			if (diagonal)
				std::swap(x, y);
			if (m_BrushFlips & TilemapComponent::s_FlipHorizontal)
				x = width - 1 - x;
			if (m_BrushFlips & TilemapComponent::s_FlipVertical)
				y = height - 1 - y;
			stamp.push_back({ x, y, (uint32_t)(row * (int)m_Columns + column + 1) | m_BrushFlips });
		}
	}
	return stamp;
}

void TilemapEditor::HandleFlipKeys()
{
	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantTextInput || io.KeyCtrl || io.KeySuper || io.KeyAlt)
		return;

	if (ImGui::IsKeyPressed(ImGuiKey_X, false))
		m_BrushFlips ^= TilemapComponent::s_FlipHorizontal;
	if (ImGui::IsKeyPressed(ImGuiKey_Y, false))
		m_BrushFlips ^= TilemapComponent::s_FlipVertical;
	if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
		m_BrushFlips = TilemapComponent::RotateFlips(m_BrushFlips, !io.KeyShift);
}

void TilemapEditor::ApplyStamp(int startX, int startY)
{
	for (const StampCell& stampCell : GetStamp())
	{
		const int tileX = startX + stampCell.column;
		const int tileY = startY + stampCell.row;
		if (tileX >= 0 && tileY >= 0 && tileX < (int)m_TilemapComp->tilesWide && tileY < (int)m_TilemapComp->tilesHigh)
			m_TilemapComp->tiles[tileY][tileX] = stampCell.cell;
	}
}

Matrix4x4 TilemapEditor::GetTileTransform(int x, int y, uint32_t flips)
{
	// The tile image's quad, a little in front of the map
	const Vector2f size = m_TilemapComp->GetTileImageSize(flips);
	const Vector2f origin = m_TilemapComp->GetTileImageOrigin(Astar::GridCoord(x, y));

	// Where the flips show the unit quad's x and y axes, which are y up
	const Vector2f centre(0.5f, 0.5f);
	const Vector2f right = TilemapComponent::FlipImagePoint(Vector2f(1.0f, 0.5f), flips) - centre;
	const Vector2f up = TilemapComponent::FlipImagePoint(Vector2f(0.5f, 0.0f), flips) - centre;
	const Matrix4x4 flip(
		right.x * 2.0f, up.x * 2.0f, 0.0f, 0.0f,
		-right.y * 2.0f, -up.y * 2.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);

	return m_TransformComp->GetWorldMatrix()
		* Matrix4x4::Translate(Vector3f(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f, 0.01f))
		* Matrix4x4::Scale(Vector3f(size.x, size.y, 1.0f))
		* flip;
}

void TilemapEditor::DrawTile(int x, int y, uint32_t cell)
{
	const uint32_t tile = TilemapComponent::TileOf(cell);
	if (tile == 0 || tile > m_TilemapComp->tileset->GetNumberOfTiles())
		return;
	m_TilemapComp->tileset->SetCurrentTile(tile - 1);
	Renderer2D::DrawQuad(GetTileTransform(x, y, TilemapComponent::FlipsOf(cell)), m_TilemapComp->tileset->GetSubTexture());
}

void TilemapEditor::SetTilemapEntity(Entity tilemapEntity)
{
	m_TilemapComp = &(tilemapEntity.GetComponent<TilemapComponent>());
	m_TransformComp = &(tilemapEntity.GetComponent<TransformComponent>());
	m_TilemapEntity = tilemapEntity;
}

bool TilemapEditor::HasSelection()
{
	for (size_t i = 0; i < m_SelectedTiles.size(); i++)
	{
		for (size_t j = 0; j < m_SelectedTiles[i].size(); j++)
		{
			if (m_SelectedTiles[i][j])
				return true;
		}
	}
	return false;
}

bool TilemapEditor::IsHovered() const
{
	return *m_Show
		&& m_HoveredCoords[0] >= 0
		&& m_HoveredCoords[0] < (int)m_TilemapComp->tilesWide
		&& m_HoveredCoords[1] >= 0
		&& m_HoveredCoords[1] < (int)m_TilemapComp->tilesHigh;
}