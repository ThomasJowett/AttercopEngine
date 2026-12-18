#include "TilemapComponent.h"

#include "Reflection/Describe.h"
#include "Scripting/Lua/LuaBindings.h"
#include "TinyXml2/tinyxml2.h"
#include "Utilities/GeometryGenerator.h"
#include "Reflection/Reflection.h"
#include "Utilities/StringUtils.h"
#include "Asset/Tileset.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <string>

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
}

Vector2f TilemapComponent::GetCellSize() const
{
	return Vector2f(1.0f, CellLayoutOf(*this).cellHeight);
}

Vector2f TilemapComponent::GetTileImageSize() const
{
	return CellLayoutOf(*this).imageSize;
}

Vector2f TilemapComponent::GetTileImageOrigin(Astar::GridCoord cell) const
{
	return CellOrigin(CellLayoutOf(*this), cell.x, cell.y);
}

Vector2f TilemapComponent::TileImageToLocal(Astar::GridCoord cell, Vector2f point) const
{
	const CellLayout layout = CellLayoutOf(*this);
	const Vector2f origin = CellOrigin(layout, cell.x, cell.y);
	return Vector2f(origin.x + point.x * layout.imageSize.x, origin.y + (1.0f - point.y) * layout.imageSize.y);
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

/* ------------------------------------------------------------------------------------------------------------------ */

void TilemapComponent::Rebuild()
{
	TilesChanged();
	meshChanged = false;

	if (!tileset || !tileset->GetSubTexture())
	{
		mesh.reset();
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

	size_t maxTileIndex = tileset->GetNumberOfTiles();
	std::vector<std::array<Vector2f, 4>> tileCoords(maxTileIndex);
	for (size_t i = 0; i < maxTileIndex; i++)
	{
		tileset->SetCurrentTile(static_cast<uint32_t>(i));
		const Vector2f* texCoords = tileset->GetSubTexture()->GetTextureCoordinates();
		for (size_t v = 0; v < 4; v++)
		{
			tileCoords[i][v] = texCoords[v];
		}
	}

	Ref<Texture2D> tilesetTex = tileset->GetSubTexture()->GetTexture();

	std::weak_ptr<RebuildState> weakState = rebuildState;

	auto rebuildJob = [
		weakState, rid, tilesCopy, tw, th, layout, col, maxTileIndex, tileCoords, tilesetTex
	]() {
		std::vector<Vertex> verticesList;
		std::vector<uint32_t> indicesList;

		// The texture's corners, bottom-left first and anticlockwise
		const Vector2f positions[4] = {
				{ 0.0f, 0.0f },
				{ 1.0f, 0.0f },
				{ 1.0f, 1.0f },
				{ 0.0f, 1.0f }
		};

		auto addTile = [&](uint32_t column, uint32_t row, float z)
			{
				if (row >= tilesCopy.size() || column >= tilesCopy[row].size() || tilesCopy[row][column] == 0 || tilesCopy[row][column] > maxTileIndex)
					return;

				const auto& texCoords = tileCoords[tilesCopy[row][column] - 1];
				const Vector2f origin = CellOrigin(layout, (int)column, (int)row);
				for (size_t v = 0; v < 4; v++)
				{
					Vertex vertex;
					vertex.position = Vector3f(origin.x + positions[v].x * layout.imageSize.x, origin.y + positions[v].y * layout.imageSize.y, z);
					vertex.normal.z = 1.0f;
					vertex.tangent.x = 1.0f;
					vertex.texcoord = texCoords[v];
					verticesList.push_back(vertex);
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
			for (uint32_t row = 0; row < th; row++)
				for (uint32_t column = 0; column < tw; column++)
					addTile(column, row, (float)(row + column) * 0.0001f);
		}
		else if (layout.orientation == Orientation::hexagonal)
		{
			// Odd columns are half a hex lower, so they're first in their row
			for (uint32_t row = 0; row < th; row++)
				for (uint32_t parity : { 1u, 0u })
					for (uint32_t column = parity; column < tw; column += 2)
						addTile(column, row, (float)row * 0.0001f);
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
	bool hasNewResult = false;

	{
		std::lock_guard<std::mutex> lock(rebuildState->mutex);
		if (rebuildState->hasResult)
		{
			vertices = std::move(rebuildState->result.vertices);
			indices = std::move(rebuildState->result.indices);
			texture = std::move(rebuildState->result.texture);
			tintColor = rebuildState->result.tint;
			rebuildState->hasResult = false;
			hasNewResult = true;
		}
	}

	if (hasNewResult)
	{
		if (vertices.empty())
		{
			mesh.reset();
			return;
		}

		Ref<Material> material = CreateRef<Material>("Standard", tintColor);
		material->AddTexture(texture, 0);
		material->SetTwoSided(true);
		material->SetTransparency(true);

		mesh = CreateRef<Mesh>(GeometryGenerator::FlattenVertices(vertices), indices, material, s_StaticMeshLayout);
	}
}

const Astar::AstarGrid& TilemapComponent::GetPathfindingGrid()
{
	if (m_PathfindingGrid)
		return *m_PathfindingGrid;

	m_PathfindingGrid = CreateRef<Astar::AstarGrid>((int)tilesWide, (int)tilesHigh);
	if (orientation == Orientation::hexagonal)
		m_PathfindingGrid->topology = Astar::Topology::Hex;

	if (tileset && tileset->HasCollision() && !isTrigger)
	{
		for (uint32_t row = 0; row < tilesHigh && row < tiles.size(); row++)
		{
			for (uint32_t column = 0; column < tilesWide && column < tiles[row].size(); column++)
			{
				uint32_t index = tiles[row][column];
				if (index == 0 || index - 1 >= tileset->GetNumberOfTiles())
					continue;

				if (tileset->GetTile(index - 1).GetCollisionShape() != Tile::CollisionShape::None)
					m_PathfindingGrid->SetBlocked({ (int)column, (int)row }, true);
			}
		}
	}

	m_PathfindingGrid->LabelRegions();
	return *m_PathfindingGrid;
}

bool TilemapComponent::LocalToCell(Vector2f local, Astar::GridCoord& cell) const
{
	const float cellHeight = GetCellSize().y;
	Vector2f coords;
	switch (orientation)
	{
	case Orientation::orthogonal:
		coords = Vector2f(local.x, -local.y / cellHeight);
		break;
	case Orientation::isometric:
		// Inverse of GridToLocal
		coords = Vector2f(local.x - local.y / cellHeight, -local.x - local.y / cellHeight);
		break;
	case Orientation::hexagonal:
		coords = LocalToHex(local, cellHeight);
		break;
	default:
		return false;
	}

	cell = { (int)std::floor(coords.x), (int)std::floor(coords.y) };
	return cell.x >= 0 && cell.y >= 0 && cell.x < (int)tilesWide && cell.y < (int)tilesHigh;
}

Vector2f TilemapComponent::CellToLocal(Astar::GridCoord cell) const
{
	return CellCentre(CellLayoutOf(*this), cell.x, cell.y);
}

namespace TilemapComponentReflection
{
	// Rows of comma-separated tile indices, as the element's text
	void SaveTiles(const TilemapComponent& c, tinyxml2::XMLElement* element)
	{
		std::string csv = "\n";
		for (size_t y = 0; y < c.tiles.size(); ++y)
		{
			for (size_t x = 0; x < c.tiles[y].size(); ++x)
			{
				csv += std::to_string(c.tiles[y][x]);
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
		for (size_t i = 0; i < values.size() && i < (size_t)c.tilesWide * c.tilesHigh; ++i)
			c.tiles[i / c.tilesWide][i % c.tilesWide] = (uint32_t)std::strtoul(values[i].c_str(), nullptr, 10);
	}

	// Keeps the tile grid the size TilesWide and TilesHigh say
	void ResizeTiles(Entity, TilemapComponent& c)
	{
		c.tiles.resize(c.tilesHigh);
		for (std::vector<uint32_t>& row : c.tiles)
			row.resize(c.tilesWide);
	}

	void RebuildMesh(Entity, TilemapComponent& c) { c.Rebuild(); }
}

namespace TilemapComponentReflection
{
	REFLECT_LUA_BEGIN(TilemapComponent)
		REFLECT_LUA_COLLISION_FILTER()
		REFLECT_LUA_FUNCTION(Rebuild, "Regenerate the tilemap's mesh from the current tile grid (runs in the background; call UpdateRebuild to pick up the result)")
		REFLECT_LUA_FUNCTION_CUSTOM("SetTile", "Set the tile index at the given column/row, if within bounds; the mesh is rebuilt when the scene is next drawn", [](Self& c, uint32_t x, uint32_t y, uint32_t tileId) {
			if (y < c.tiles.size() && x < c.tiles[y].size()) {
				c.tiles[y][x] = tileId;
				c.TilesChanged();
				c.meshChanged = true;
			}
		});
		REFLECT_LUA_FUNCTION_CUSTOM("GetTile", "Get the tile index at the given column/row, or 0 if out of bounds", [](Self& c, uint32_t x, uint32_t y) -> uint32_t {
			if (y < c.tiles.size() && x < c.tiles[y].size()) {
				return c.tiles[y][x];
			}
			return 0;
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
	c.Field<&TilemapComponent::orientation>("Orientation", "How tiles are laid out: orthogonal, isometric, staggered or hexagonal");
	c.Field<&TilemapComponent::isTrigger>("IsTrigger", "Whether this tilemap's collision only reports overlaps instead of physically blocking");
	c.Layer<&TilemapComponent::layer>("Layer", "The collision layer this tilemap is on");
	c.Mask<&TilemapComponent::mask>("Mask", "The collision layers this tilemap collides with");
	c.Custom<&SaveTiles, &LoadTiles>("Tiles", "The tile index of each cell, row by row");

	c.OnChanged(&RebuildMesh);
}
