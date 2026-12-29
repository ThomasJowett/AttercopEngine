#include "TilemapComponent.h"

#include "Reflection/Describe.h"
#include "Scripting/Lua/LuaBindings.h"
#include "TinyXml2/tinyxml2.h"
#include "Utilities/GeometryGenerator.h"
#include "Reflection/Reflection.h"
#include "Utilities/StringUtils.h"
#include "Asset/Tileset.h"
#include "Logging/Logger.h"
#include "Scene/AutoTile.h"
#include "Scene/YSort.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <memory>
#include <set>
#include <string>
#include <string_view>

namespace
{
	// The cell mapping, copied into the mesh's background rebuild
	struct CellLayout
	{
		TilemapComponent::Orientation orientation = TilemapComponent::Orientation::orthogonal;
		// Cells are 1 unit wide
		float cellHeight = 1.0f;
		Vector2f imageSize = Vector2f(1.0f, 1.0f);
	};

	CellLayout CellLayoutOf(const TilemapComponent& c)
	{
		CellLayout layout;
		layout.orientation = c.orientation;
		layout.cellHeight = c.tileWidth > 0 ? (float)c.tileHeight / (float)c.tileWidth : 1.0f;
		layout.imageSize = Vector2f(1.0f, layout.cellHeight);
		if (c.tileset && c.tileset->GetSubTexture())
		{
			const float spriteWidth = (float)c.tileset->GetSubTexture()->GetSpriteWidth();
			const float spriteHeight = (float)c.tileset->GetSubTexture()->GetSpriteHeight();
			const float unitsPerPixel = c.tileWidth > 0 ? 1.0f / (float)c.tileWidth : (spriteWidth > 0.0f ? 1.0f / spriteWidth : 1.0f);
			layout.imageSize = Vector2f(spriteWidth * unitsPerPixel, spriteHeight * unitsPerPixel);
		}
		return layout;
	}

	// Flat-top, odd columns shifted down half a hex
	Vector2f HexCentre(int q, int r, float hexHeight)
	{
		float y = hexHeight * ((float)r + ((q & 1) ? 0.5f : 0.0f));
		return Vector2f(0.75f * (float)q, -y);
	}

	// Column and row of the hex containing a local-space point
	Vector2f LocalToHex(Vector2f v, float hexHeight)
	{
		// Stretch to a regular hex (circumradius 0.5), rows running down, then cube-round the axial coordinates
		float x = v.x;
		float y = -v.y * (0.8660254f / hexHeight);

		float q = x / 0.75f;
		float r = (-x / 3.0f + 0.57735027f * y) / 0.5f;
		float s = -q - r;

		float roundedQ = std::round(q);
		float roundedR = std::round(r);
		float roundedS = std::round(s);

		float dq = std::abs(roundedQ - q);
		float dr = std::abs(roundedR - r);
		float ds = std::abs(roundedS - s);

		if (dq > dr && dq > ds)
			roundedQ = -roundedR - roundedS;
		else if (dr > ds)
			roundedR = -roundedQ - roundedS;

		// Axial to odd-column offset
		int column = (int)roundedQ;
		int row = (int)roundedR + (column - (column & 1)) / 2;
		return Vector2f((float)column, (float)row);
	}

	// Grid space (column, row, rows down) to local space, for orthogonal and isometric maps
	Vector2f GridToLocal(const CellLayout& layout, float column, float row)
	{
		if (layout.orientation == TilemapComponent::Orientation::isometric)
			return Vector2f((column - row) * 0.5f, -(column + row) * 0.5f * layout.cellHeight);
		return Vector2f(column, -row * layout.cellHeight);
	}

	Vector2f LatticeToLocal(const CellLayout& layout, const TileOutlines::Point& point)
	{
		// A hex lattice unit is a quarter of the hex's width and half its height
		if (layout.orientation == TilemapComponent::Orientation::hexagonal)
			return Vector2f((float)point.x * 0.25f, (float)point.y * 0.5f * layout.cellHeight);
		return GridToLocal(layout, (float)point.x, -(float)point.y);
	}

	Vector2f CellCentre(const CellLayout& layout, int column, int row)
	{
		if (layout.orientation == TilemapComponent::Orientation::hexagonal)
			return HexCentre(column, row, layout.cellHeight);
		return GridToLocal(layout, (float)column + 0.5f, (float)row + 0.5f);
	}

	// Bottom-left of the cell's bounding box
	Vector2f CellOrigin(const CellLayout& layout, int column, int row)
	{
		const Vector2f centre = CellCentre(layout, column, row);
		return Vector2f(centre.x - 0.5f, centre.y - 0.5f * layout.cellHeight);
	}

	// A diagonal flip turns the image on its side, keeping its bottom-left corner, as in Tiled
	Vector2f FlippedImageSize(const CellLayout& layout, uint32_t flips)
	{
		if (flips & TilemapComponent::s_FlipDiagonal)
			return Vector2f(layout.imageSize.y, layout.imageSize.x);
		return layout.imageSize;
	}
}

std::string TilemapComponent::FlipsToText(uint32_t flips)
{
	std::string text;
	if (flips & s_FlipHorizontal)
		text += 'h';
	if (flips & s_FlipVertical)
		text += 'v';
	if (flips & s_FlipDiagonal)
		text += 'd';
	return text;
}

bool TilemapComponent::FlipsFromText(std::string_view text, uint32_t& flips)
{
	flips = 0;
	for (char letter : text)
	{
		switch (letter)
		{
		case 'h': flips |= s_FlipHorizontal; break;
		case 'v': flips |= s_FlipVertical; break;
		case 'd': flips |= s_FlipDiagonal; break;
		default: flips = 0; return false;
		}
	}
	return true;
}

std::string TilemapComponent::CellToText(uint32_t cell)
{
	if (TileOf(cell) == 0)
		return "0";
	return std::to_string(TileOf(cell)) + FlipsToText(FlipsOf(cell));
}

bool TilemapComponent::CellFromText(std::string_view text, uint32_t& cell)
{
	cell = 0;
	while (!text.empty() && std::isspace((unsigned char)text.front()))
		text.remove_prefix(1);
	while (!text.empty() && std::isspace((unsigned char)text.back()))
		text.remove_suffix(1);

	size_t digits = 0;
	uint64_t value = 0;
	while (digits < text.size() && std::isdigit((unsigned char)text[digits]))
	{
		value = value * 10 + (uint64_t)(text[digits] - '0');
		if (value > 0xFFFFFFFFu)
			return false;
		++digits;
	}
	if (digits == 0)
		return false;

	// A number with the flip bits set, as Tiled writes, keeps them
	uint32_t flips = 0;
	if (!FlipsFromText(text.substr(digits), flips))
		return false;
	cell = (uint32_t)value | flips;
	return true;
}

Vector2f TilemapComponent::FlipImagePoint(Vector2f point, uint32_t flips)
{
	if (flips & s_FlipDiagonal)
		point = Vector2f(point.y, point.x);
	if (flips & s_FlipHorizontal)
		point.x = 1.0f - point.x;
	if (flips & s_FlipVertical)
		point.y = 1.0f - point.y;
	return point;
}

Vector2f TilemapComponent::UnflipImagePoint(Vector2f point, uint32_t flips)
{
	if (flips & s_FlipVertical)
		point.y = 1.0f - point.y;
	if (flips & s_FlipHorizontal)
		point.x = 1.0f - point.x;
	if (flips & s_FlipDiagonal)
		point = Vector2f(point.y, point.x);
	return point;
}

uint32_t TilemapComponent::RotateFlips(uint32_t flips, bool clockwise)
{
	const bool horizontal = flips & s_FlipHorizontal;
	const bool vertical = flips & s_FlipVertical;
	const bool rotatedHorizontal = clockwise ? !vertical : vertical;
	const bool rotatedVertical = clockwise ? horizontal : !horizontal;
	return (rotatedHorizontal ? s_FlipHorizontal : 0u) | (rotatedVertical ? s_FlipVertical : 0u)
		| ((flips & s_FlipDiagonal) ? 0u : s_FlipDiagonal);
}

Vector2f TilemapComponent::GridToLocal(Orientation orientation, float cellHeight, Vector2f grid)
{
	CellLayout layout;
	layout.orientation = orientation;
	layout.cellHeight = cellHeight;
	return ::GridToLocal(layout, grid.x, grid.y);
}

Vector2f TilemapComponent::GetCellSize() const
{
	return Vector2f(1.0f, CellLayoutOf(*this).cellHeight);
}

Vector2f TilemapComponent::GetTileImageSize(uint32_t flips) const
{
	return FlippedImageSize(CellLayoutOf(*this), flips);
}

Vector2f TilemapComponent::GetTileImageOrigin(Astar::GridCoord cell) const
{
	return CellOrigin(CellLayoutOf(*this), cell.x, cell.y);
}

Vector2f TilemapComponent::TileImageToLocal(Astar::GridCoord cell, Vector2f point, uint32_t flips) const
{
	const CellLayout layout = CellLayoutOf(*this);
	const Vector2f origin = CellOrigin(layout, cell.x, cell.y);
	const Vector2f size = FlippedImageSize(layout, flips);
	const Vector2f shown = FlipImagePoint(point, flips);
	return Vector2f(origin.x + shown.x * size.x, origin.y + (1.0f - shown.y) * size.y);
}

TileOutlines::Cell TilemapComponent::GetCellLattice(Astar::GridCoord cell) const
{
	if (orientation == Orientation::hexagonal)
		return TileOutlines::Hex(cell.x, cell.y);
	return TileOutlines::Square(cell.x, cell.y);
}

Vector2f TilemapComponent::LatticeToLocal(const TileOutlines::Point& point) const
{
	return ::LatticeToLocal(CellLayoutOf(*this), point);
}

std::vector<Vector2f> TilemapComponent::GetCellOutline(Astar::GridCoord cell) const
{
	const CellLayout layout = CellLayoutOf(*this);
	std::vector<Vector2f> corners;
	for (const TileOutlines::Point& point : GetCellLattice(cell))
		corners.push_back(::LatticeToLocal(layout, point));
	return corners;
}

std::vector<Astar::GridCoord> TilemapComponent::GetCellNeighbours(Astar::GridCoord cell) const
{
	return Astar::Neighbours(orientation == Orientation::hexagonal ? Astar::Topology::Hex : Astar::Topology::Square, cell);
}

/* ------------------------------------------------------------------------------------------------------------------ */

void TilemapComponent::Rebuild()
{
	TilesChanged();
	meshChanged = false;

	if (!tileset || !tileset->GetSubTexture())
	{
		mesh.reset();
		animation.reset();
		return;
	}

	if (!rebuildState)
	{
		rebuildState = CreateRef<RebuildState>();
	}

	// currentRebuildId is also read (under the same lock) by an in-flight background thread's
	// own supersession check below - incrementing it here without the lock would be a data
	// race against that read.
	uint32_t rid;
	{
		std::lock_guard<std::mutex> lock(rebuildState->mutex);
		rid = ++rebuildState->currentRebuildId;
	}

	std::vector<std::vector<uint32_t>> tilesCopy = tiles;
	uint32_t tw = tilesWide;
	uint32_t th = tilesHigh;
	CellLayout layout = CellLayoutOf(*this);
	Colour col = tint;
	const bool sorted = ySort;
	// One tile pixel in local units, as cells are 1 unit wide
	const float pixel = tileWidth > 0 ? 1.0f / (float)tileWidth : 0.0f;

	size_t maxTileIndex = tileset->GetNumberOfTiles();
	std::vector<std::array<Vector2f, 4>> tileCoords(maxTileIndex);
	// Each tile's frames, empty for tiles that don't animate
	std::vector<std::vector<Tile::Frame>> tileFrames(maxTileIndex);
	std::vector<float> sortOffsets(maxTileIndex);
	for (size_t i = 0; i < maxTileIndex; i++)
	{
		sortOffsets[i] = (float)tileset->GetTile(static_cast<uint32_t>(i)).GetSortOffset() * pixel;
		tileset->SetCurrentTile(static_cast<uint32_t>(i));
		const Vector2f* texCoords = tileset->GetSubTexture()->GetTextureCoordinates();
		for (size_t v = 0; v < 4; v++)
		{
			tileCoords[i][v] = texCoords[v];
		}
		tileFrames[i] = tileset->GetTile(static_cast<uint32_t>(i)).GetFrames();
	}

	Ref<Texture2D> tilesetTex = tileset->GetSubTexture()->GetTexture();

	std::weak_ptr<RebuildState> weakState = rebuildState;

	auto rebuildJob = [
		weakState, rid, tilesCopy, tw, th, layout, col, sorted, maxTileIndex, tileCoords, tileFrames, sortOffsets, tilesetTex
	]() {
		std::vector<Vertex> verticesList;
		std::vector<uint32_t> indicesList;
		TileAnimation animated;
		// Each tile's place in animated.tiles, once one of its cells is drawn
		std::vector<int32_t> animatedSlot(maxTileIndex, -1);

		// The texture's corners, bottom-left first and anticlockwise
		const Vector2f positions[4] = {
				{ 0.0f, 0.0f },
				{ 1.0f, 0.0f },
				{ 1.0f, 1.0f },
				{ 0.0f, 1.0f }
		};

		auto addTile = [&](uint32_t column, uint32_t row, float z)
			{
				if (row >= tilesCopy.size() || column >= tilesCopy[row].size())
					return;
				const uint32_t tile = TileOf(tilesCopy[row][column]);
				if (tile == 0 || tile > maxTileIndex)
					return;

				const uint32_t flips = FlipsOf(tilesCopy[row][column]);
				const auto& texCoords = tileCoords[tile - 1];
				const Vector2f origin = CellOrigin(layout, (int)column, (int)row);
				const Vector2f size = FlippedImageSize(layout, flips);
				// Y-sorted, z holds the cell's sort point: its bottom, moved down by the tile's offset
				if (sorted)
					z = -(origin.y - sortOffsets[tile - 1]) * YSort::s_MeshScale;

				AnimatedQuad* animatedQuad = nullptr;
				if (!tileFrames[tile - 1].empty())
				{
					int32_t& slot = animatedSlot[tile - 1];
					if (slot < 0)
					{
						slot = (int32_t)animated.tiles.size();
						animated.tiles.push_back({ tile - 1, tileFrames[tile - 1], {} });
					}
					animatedQuad = &animated.tiles[(size_t)slot].quads.emplace_back();
					animatedQuad->firstVertex = (uint32_t)verticesList.size();
				}

				for (size_t v = 0; v < 4; v++)
				{
					// The image corner shown at this one, y down
					const Vector2f source = UnflipImagePoint(Vector2f(positions[v].x, 1.0f - positions[v].y), flips);
					const size_t corner = source.y < 0.5f ? (source.x < 0.5f ? 3 : 2) : (source.x < 0.5f ? 0 : 1);

					Vertex vertex;
					vertex.position = Vector3f(origin.x + positions[v].x * size.x, origin.y + positions[v].y * size.y, z);
					vertex.normal.z = 1.0f;
					vertex.tangent.x = 1.0f;
					vertex.texcoord = texCoords[corner];
					verticesList.push_back(vertex);
					if (animatedQuad)
						animatedQuad->corners[v] = (uint8_t)corner;
				}
			};

		if (layout.orientation == Orientation::orthogonal)
		{
			// Bottom-right first: at equal depth the first drawn wins, so tiles further right and down are on top, as in Tiled
			for (uint32_t row = th; row-- > 0;)
				for (uint32_t column = tw; column-- > 0;)
					addTile(column, row, 0.0f);
		}
		else if (layout.orientation == Orientation::isometric)
		{
			// Lower cells a little nearer, within the Y sort band so they never pass another layer
			const float step = YSort::s_Band / (float)std::max(tw + th, 1u);
			for (uint32_t row = 0; row < th; row++)
				for (uint32_t column = 0; column < tw; column++)
					addTile(column, row, (float)(row + column) * step);
		}
		else if (layout.orientation == Orientation::hexagonal)
		{
			const float step = YSort::s_Band / (float)std::max(th, 1u);
			// Odd columns are half a hex lower, so they're first in their row
			for (uint32_t row = 0; row < th; row++)
				for (uint32_t parity : { 1u, 0u })
					for (uint32_t column = parity; column < tw; column += 2)
						addTile(column, row, (float)row * step);
		}

		// One quad (4 vertices) per non-empty tile actually pushed above - looping over the tile
		// grid again here (instead of verticesList.size()) would drift out of sync whenever any
		// tile was skipped (empty, or an out-of-range index reset to 0), producing indices past
		// the end of the vertex buffer.
		indicesList.reserve((verticesList.size() / 4) * 6);
		for (uint32_t index = 0; index < (uint32_t)verticesList.size(); index += 4)
		{
			indicesList.push_back(index);
			indicesList.push_back(index + 1);
			indicesList.push_back(index + 2);

			indicesList.push_back(index);
			indicesList.push_back(index + 2);
			indicesList.push_back(index + 3);
		}

		if (auto state = weakState.lock())
		{
			std::lock_guard<std::mutex> lock(state->mutex);
			if (rid >= state->currentRebuildId)
			{
				state->result.vertices = std::move(verticesList);
				state->result.indices = std::move(indicesList);
				state->result.texture = tilesetTex;
				state->result.tint = col;
				state->result.animation = std::move(animated);
				state->result.ySorted = sorted;
				state->result.animation.tileCoords = tileCoords;
				state->result.rebuildId = rid;
				state->hasResult = true;
			}
		}
	};

#ifdef __EMSCRIPTEN__
	// No threads in the web build; the result is still picked up by UpdateRebuild
	rebuildJob();
#else
	std::thread(std::move(rebuildJob)).detach();
#endif
}

void TilemapComponent::UpdateRebuild()
{
	if (!rebuildState)
		return;

	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
	Ref<Texture2D> texture;
	Colour tintColor;
	Ref<TileAnimation> animated;
	bool ySorted = false;
	bool hasNewResult = false;

	{
		std::lock_guard<std::mutex> lock(rebuildState->mutex);
		if (rebuildState->hasResult)
		{
			vertices = std::move(rebuildState->result.vertices);
			indices = std::move(rebuildState->result.indices);
			texture = std::move(rebuildState->result.texture);
			tintColor = rebuildState->result.tint;
			ySorted = rebuildState->result.ySorted;
			animated = CreateRef<TileAnimation>(std::move(rebuildState->result.animation));
			rebuildState->hasResult = false;
			hasNewResult = true;
		}
	}

	if (hasNewResult)
	{
		if (vertices.empty())
		{
			mesh.reset();
			animation.reset();
			return;
		}

		// Once animating, a new mesh starts on the frames shown now, not the tiles themselves
		if (animationTime > 0.0)
		{
			for (AnimatedTile& animatedTile : animated->tiles)
			{
				animatedTile.shownFrame = Tile::GetFrameAt(animatedTile.frames, animationTime);
				const uint32_t frameTile = animatedTile.frames[animatedTile.shownFrame].tile;
				if (frameTile >= animated->tileCoords.size())
					continue;
				for (const AnimatedQuad& quad : animatedTile.quads)
					for (size_t v = 0; v < 4; v++)
						vertices[quad.firstVertex + v].texcoord = animated->tileCoords[frameTile][quad.corners[v]];
			}
		}
		animation = animated;

		Ref<Material> material = CreateRef<Material>("Standard", tintColor);
		material->AddTexture(texture, 0);
		material->SetTwoSided(true);
		material->SetTransparency(true);

		mesh = CreateRef<Mesh>(GeometryGenerator::FlattenVertices(vertices), indices, material, s_StaticMeshLayout);
		meshYSorted = ySorted;
	}
}

size_t TilemapComponent::Animate(float deltaTime)
{
	if (!visible || !mesh)
		return 0;

	// A copy shares its original's mesh: build its own before writing to it, animating nothing until it's made
	if (!animation)
	{
		animation = CreateRef<TileAnimation>();
		meshChanged = true;
		return 0;
	}
	if (animation->tiles.empty())
		return 0;

	animationTime += (double)deltaTime;

	// The UVs are a vertex's last two floats
	const uint32_t floatsPerVertex = mesh->GetVertexLayout().GetStride() / (uint32_t)sizeof(float);
	std::vector<float>& vertexData = mesh->GetVertexList();
	size_t written = 0;
	for (AnimatedTile& animatedTile : animation->tiles)
	{
		const size_t frame = Tile::GetFrameAt(animatedTile.frames, animationTime);
		if (frame == animatedTile.shownFrame)
			continue;
		animatedTile.shownFrame = frame;

		const uint32_t frameTile = animatedTile.frames[frame].tile;
		if (frameTile >= animation->tileCoords.size())
			continue;
		const std::array<Vector2f, 4>& coords = animation->tileCoords[frameTile];
		for (const AnimatedQuad& quad : animatedTile.quads)
		{
			for (uint32_t v = 0; v < 4; v++)
			{
				const size_t uv = (size_t)(quad.firstVertex + v + 1) * floatsPerVertex - 2;
				if (uv + 1 >= vertexData.size())
					break;
				vertexData[uv] = coords[quad.corners[v]].x;
				vertexData[uv + 1] = coords[quad.corners[v]].y;
			}
			mesh->UpdateVertices(quad.firstVertex, 4);
			++written;
		}
	}
	return written;
}

const Astar::AstarGrid& TilemapComponent::GetPathfindingGrid()
{
	return *SharePathfindingGrid();
}

Ref<const Astar::AstarGrid> TilemapComponent::SharePathfindingGrid()
{
	if (m_PathfindingGrid)
		return m_PathfindingGrid;

	m_PathfindingGrid = CreateRef<Astar::AstarGrid>((int)tilesWide, (int)tilesHigh);
	if (orientation == Orientation::hexagonal)
		m_PathfindingGrid->topology = Astar::Topology::Hex;

	if (tileset && tileset->HasCollision() && !isTrigger)
	{
		for (uint32_t row = 0; row < tilesHigh && row < tiles.size(); row++)
		{
			for (uint32_t column = 0; column < tilesWide && column < tiles[row].size(); column++)
			{
				const uint32_t index = TileOf(tiles[row][column]);
				if (index == 0 || index - 1 >= tileset->GetNumberOfTiles())
					continue;

				if (tileset->GetTile(index - 1).GetCollisionShape() != Tile::CollisionShape::None)
					m_PathfindingGrid->SetBlocked({ (int)column, (int)row }, true);
			}
		}
	}

	m_PathfindingGrid->LabelRegions();
	return m_PathfindingGrid;
}

Vector2f TilemapComponent::LocalToGrid(Vector2f local) const
{
	const float cellHeight = GetCellSize().y;
	switch (orientation)
	{
	case Orientation::isometric:
		// Inverse of GridToLocal
		return Vector2f(local.x - local.y / cellHeight, -local.x - local.y / cellHeight);
	case Orientation::hexagonal:
		return LocalToHex(local, cellHeight);
	default:
		return Vector2f(local.x, -local.y / cellHeight);
	}
}

bool TilemapComponent::LocalToCell(Vector2f local, Astar::GridCoord& cell) const
{
	if (!SupportsPathfinding())
		return false;

	const Vector2f coords = LocalToGrid(local);
	cell = { (int)std::floor(coords.x), (int)std::floor(coords.y) };
	return cell.x >= 0 && cell.y >= 0 && cell.x < (int)tilesWide && cell.y < (int)tilesHigh;
}

Vector2f TilemapComponent::CellToLocal(Astar::GridCoord cell) const
{
	return CellCentre(CellLayoutOf(*this), cell.x, cell.y);
}

namespace TilemapComponentReflection
{
	// Rows of comma-separated cells, as the element's text: each tile index + 1, then its flips' letters
	void SaveTiles(const TilemapComponent& c, tinyxml2::XMLElement* element)
	{
		std::string csv = "\n";
		for (size_t y = 0; y < c.tiles.size(); ++y)
		{
			for (size_t x = 0; x < c.tiles[y].size(); ++x)
			{
				csv += TilemapComponent::CellToText(c.tiles[y][x]);
				if (x + 1 < c.tiles[y].size() || y + 1 < c.tiles.size())
					csv += ',';
			}
			csv += '\n';
		}
		element->SetText(csv.c_str());
	}

	// Sized by TilesWide and TilesHigh, which are restored first; missing tiles are 0
	void LoadTiles(TilemapComponent& c, const tinyxml2::XMLElement* element)
	{
		c.tiles.assign(c.tilesHigh, std::vector<uint32_t>(c.tilesWide, 0));
		const char* text = element->GetText();
		if (!text)
			return;

		std::vector<std::string> values = SplitString(text, ',');
		size_t unreadable = 0;
		std::string firstUnreadable;
		for (size_t i = 0; i < values.size() && i < (size_t)c.tilesWide * c.tilesHigh; ++i)
		{
			uint32_t cell = 0;
			if (!TilemapComponent::CellFromText(values[i], cell) && unreadable++ == 0)
				firstUnreadable = values[i];
			c.tiles[i / c.tilesWide][i % c.tilesWide] = cell;
		}
		if (unreadable > 0)
			ENGINE_WARN("Tilemap: {0} cell(s) such as \"{1}\" aren't a tile number with flips h, v or d, so they're empty", unreadable, firstUnreadable);
	}

	// Keeps the tile grid the size TilesWide and TilesHigh say
	void ResizeTiles(Entity, TilemapComponent& c)
	{
		c.tiles.resize(c.tilesHigh);
		for (std::vector<uint32_t>& row : c.tiles)
			row.resize(c.tilesWide);
	}

	void RebuildMesh(Entity, TilemapComponent& c) { c.Rebuild(); }

	// A terrain set by name, warning if there isn't one
	bool FindTerrainSet(const TilemapComponent& c, const char* function, const std::string& setName, int32_t& set)
	{
		if (!c.tileset)
		{
			ENGINE_WARN("{0}: the tilemap has no tileset", function);
			return false;
		}
		if (!AutoTile::Supports(c))
		{
			ENGINE_WARN("{0}: auto tiling works on orthogonal and isometric maps", function);
			return false;
		}
		set = c.tileset->FindTerrainSet(setName);
		if (set == TileTerrain::s_None)
		{
			ENGINE_WARN("{0}: the tileset has no terrain set \"{1}\"", function, setName);
			return false;
		}
		return true;
	}
}

namespace TilemapComponentReflection
{
	REFLECT_LUA_BEGIN(TilemapComponent)
		REFLECT_LUA_COLLISION_FILTER()
		REFLECT_LUA_FUNCTION(Rebuild, "Regenerate the tilemap's mesh from the current tile grid (runs in the background; call UpdateRebuild to pick up the result)")
		REFLECT_LUA_FUNCTION_CUSTOM_PARAMS("SetTile", "column, row, tile, [flips]", "Set the tile at the given column/row, if within bounds, with optional flips as letters: \"h\", \"v\" and \"d\" (diagonal), e.g. \"hv\"; the mesh is rebuilt when the scene is next drawn", [](Self& c, uint32_t x, uint32_t y, uint32_t tileId, sol::optional<std::string> flipsText) {
			if (y < c.tiles.size() && x < c.tiles[y].size()) {
				uint32_t flips = 0;
				if (flipsText && !Self::FlipsFromText(*flipsText, flips))
					ENGINE_WARN("SetTile: \"{0}\" isn't flips, which are the letters h, v and d, so the tile isn't flipped", *flipsText);
				c.tiles[y][x] = Self::TileOf(tileId) == 0 ? 0 : (Self::TileOf(tileId) | flips);
				c.TilesChanged();
				c.meshChanged = true;
			}
		});
		REFLECT_LUA_FUNCTION_CUSTOM("GetTile", "Get the tile at the given column/row without its flips, or 0 if empty or out of bounds", [](Self& c, uint32_t x, uint32_t y) -> uint32_t {
			if (y < c.tiles.size() && x < c.tiles[y].size()) {
				return Self::TileOf(c.tiles[y][x]);
			}
			return 0;
		});
		REFLECT_LUA_FUNCTION_CUSTOM("GetTileFlips", "Get the flips of the tile at the given column/row as letters, e.g. \"hv\", or \"\" if it has none or is out of bounds", [](Self& c, uint32_t x, uint32_t y) -> std::string {
			if (y < c.tiles.size() && x < c.tiles[y].size() && Self::TileOf(c.tiles[y][x]) != 0) {
				return Self::FlipsToText(Self::FlipsOf(c.tiles[y][x]));
			}
			return "";
		});
		REFLECT_LUA_FUNCTION_CUSTOM_PARAMS("PaintTerrain", "column, row, set, terrain", "Paint a terrain from the tileset's terrain set into a cell, choosing it and its neighbours' tiles to fit; \"\" for the terrain erases the cell. The mesh is rebuilt when the scene is next drawn", [](Self& c, uint32_t x, uint32_t y, const std::string& setName, const std::string& terrainName) {
			int32_t set = TileTerrain::s_None;
			if (!FindTerrainSet(c, "PaintTerrain", setName, set))
				return;
			const TerrainSet& terrainSet = c.tileset->GetTerrainSets()[(size_t)set];
			int32_t terrain = TileTerrain::s_None;
			if (!terrainName.empty())
			{
				terrain = terrainSet.FindTerrain(terrainName);
				if (terrain == TileTerrain::s_None)
				{
					ENGINE_WARN("PaintTerrain: terrain set \"{0}\" has no terrain \"{1}\"", setName, terrainName);
					return;
				}
			}
			const AutoTile::Result result = AutoTile::Paint(c, (size_t)set, { Astar::GridCoord((int)x, (int)y) }, terrain, c.terrainStroke++);
			for (const AutoTile::Change& change : result.changes)
				c.tiles[(size_t)change.cell.y][(size_t)change.cell.x] = change.value;
			if (!result.changes.empty())
			{
				c.TilesChanged();
				c.meshChanged = true;
			}
			// Each missing tile once, so filling a map doesn't flood the console
			static std::set<std::string> s_Reported;
			for (const AutoTile::Missing& missing : result.missing)
			{
				const std::string description = AutoTile::Describe(terrainSet, missing);
				if (s_Reported.insert(c.tileset->GetFilepath().string() + "|" + description).second)
					ENGINE_WARN("PaintTerrain: {0} in {1}, first at ({2}, {3}), so the cell keeps its tile", description, c.tileset->GetFilepath(), missing.cell.x, missing.cell.y);
			}
		});
		REFLECT_LUA_FUNCTION_CUSTOM("GetTerrain", "Get the name of a cell's terrain in the tileset's terrain set, or \"\" if it has none", [](Self& c, uint32_t x, uint32_t y, const std::string& setName) -> std::string {
			int32_t set = TileTerrain::s_None;
			if (!FindTerrainSet(c, "GetTerrain", setName, set))
				return "";
			const int32_t terrain = AutoTile::TerrainAt(c, (size_t)set, Astar::GridCoord((int)x, (int)y));
			const TerrainSet& terrainSet = c.tileset->GetTerrainSets()[(size_t)set];
			return terrain >= 0 && (size_t)terrain < terrainSet.terrains.size() ? terrainSet.terrains[(size_t)terrain].name : "";
		});
		REFLECT_LUA_FUNCTION_CUSTOM("Resize", "Resize the tile grid to the given width/height in tiles, preserving existing tile data; the mesh is rebuilt when the scene is next drawn", [](Self& c, uint32_t width, uint32_t height) {
			c.tilesWide = width;
			c.tilesHigh = height;
			c.tiles.resize(height);
			for (auto& row : c.tiles) {
				row.resize(width);
			}
			c.TilesChanged();
			c.meshChanged = true;
		});
	REFLECT_LUA_END()
}

void TilemapComponent::Describe(Reflection::Builder<TilemapComponent>& c)
{
	c.LuaFunctions(&TilemapComponentReflection::RegisterLuaFunctions);
	using namespace TilemapComponentReflection;

	Reflection::Enum<Orientation>("TilemapOrientation", "Tile layouts, for TilemapComponent.Orientation", {
		{ "Orthogonal", Orientation::orthogonal },
		{ "Isometric", Orientation::isometric },
		{ "Staggered", Orientation::staggered },
		{ "Hexagonal", Orientation::hexagonal },
	});

	c.Name("Tilemap").Category("Rendering 2D")
		.Description("A grid of tiles from a tileset, with collision from the tileset's shapes");

	c.Field<&TilemapComponent::tileset>("Tileset", "The tileset this map draws its tiles from").MainAsset();
	c.Field<&TilemapComponent::tilesWide>("TilesWide", "Number of tile columns").Label("Width").Range(0.0f, 1000.0f).Speed(1.0f).EditFromStart().OnChanged(&ResizeTiles);
	c.Field<&TilemapComponent::tilesHigh>("TilesHigh", "Number of tile rows").Label("Height").Range(0.0f, 1000.0f).Speed(1.0f).EditFromStart().OnChanged(&ResizeTiles);
	c.Field<&TilemapComponent::tileWidth>("TileWidth", "Width of a single tile, in pixels");
	c.Field<&TilemapComponent::tileHeight>("TileHeight", "Height of a single tile, in pixels");
	c.Field<&TilemapComponent::tint>("Tint", "Colour multiplied over every tile");
	c.Field<&TilemapComponent::visible>("Visible", "Whether the tiles are drawn; a hidden tilemap still collides and finds paths");
	c.Field<&TilemapComponent::ySort>("YSort", "Draws each cell in front of Y-sorted things at the same Z whose bottom is higher on screen");
	c.Field<&TilemapComponent::orientation>("Orientation", "How tiles are laid out: orthogonal, isometric, staggered or hexagonal");
	c.Field<&TilemapComponent::isTrigger>("IsTrigger", "Whether this tilemap's collision only reports overlaps instead of physically blocking");
	c.Layer<&TilemapComponent::layer>("Layer", "The collision layer this tilemap is on");
	c.Mask<&TilemapComponent::mask>("Mask", "The collision layers this tilemap collides with");
	c.Custom<&SaveTiles, &LoadTiles>("Tiles", "Each cell's tile index + 1 (0 for none), row by row, with its flips as letters h, v and d, e.g. 12hv");

	c.OnChanged(&RebuildMesh);
}
