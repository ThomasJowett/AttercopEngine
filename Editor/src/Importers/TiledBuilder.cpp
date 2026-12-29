#include "TiledBuilder.h"

#include "Asset/Texture.h"
#include "Asset/Tileset.h"
#include "Core/Application.h"
#include "Renderer/SubTexture2D.h"
#include "Scene/AssetManager.h"
#include "Scene/Entity.h"
#include "Scene/Scene.h"
#include "Scene/Components/BoxCollider2DComponent.h"
#include "Scene/Components/CircleCollider2DComponent.h"
#include "Scene/Components/EdgeCollider2DComponent.h"
#include "Scene/Components/PolygonCollider2DComponent.h"
#include "Scene/Components/RigidBody2DComponent.h"
#include "Scene/Components/SpriteComponent.h"
#include "Scene/Components/TilemapComponent.h"
#include "Scene/Components/TransformComponent.h"
#include "math/Quaternion.h"
#include "math/Vector3f.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <system_error>
#include <utility>
#include <vector>

namespace Tiled
{
namespace
{
	constexpr float s_Pi = 3.14159265f;
	// Z between layers, so later layers draw above; a split layer's parts are a tenth of that apart
	constexpr float s_LayerStep = 0.01f;
	constexpr float s_SplitStep = 0.001f;
	constexpr int s_EllipsePoints = 16;

	using Orientation = TilemapComponent::Orientation;

	std::filesystem::path ProjectDirectory()
	{
		return Application::GetOpenDocumentDirectory();
	}

	// Project-relative, or empty if the path isn't in the project
	std::filesystem::path InProject(const std::filesystem::path& path)
	{
		std::error_code error;
		const std::filesystem::path full = std::filesystem::weakly_canonical(std::filesystem::absolute(path), error);
		const std::filesystem::path project = std::filesystem::weakly_canonical(std::filesystem::absolute(ProjectDirectory()), error);
		const std::filesystem::path relative = full.lexically_relative(project);
		if (relative.empty() || *relative.begin() == "..")
			return {};
		return relative;
	}

	// A destination in or relative to the project, as a project-relative folder
	std::filesystem::path ProjectFolder(const std::filesystem::path& destination)
	{
		if (destination.is_relative())
			return destination;
		return InProject(destination);
	}

	// The image's project-relative path, copied into destination first if it's outside the project
	std::filesystem::path ImportImage(const std::filesystem::path& image, const std::filesystem::path& destination, Warnings& warnings)
	{
		std::filesystem::path relative = InProject(image);
		if (!relative.empty())
			return relative;

		relative = destination / image.filename();
		std::error_code error;
		std::filesystem::create_directories(ProjectDirectory() / destination, error);
		std::filesystem::copy_file(image, ProjectDirectory() / relative, std::filesystem::copy_options::overwrite_existing, error);
		if (error)
			warnings.Add("The image " + image.filename().string() + " couldn't be copied into the project: " + error.message());
		return relative;
	}

	std::string SafeFileName(std::string name)
	{
		for (char& c : name)
			if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
				c = '_';
		return name.empty() ? std::string("Tileset") : name;
	}

	// Tiled's degrees clockwise, y down, about the origin
	Vector2f Rotate(Vector2f point, float degrees)
	{
		const float radians = degrees * s_Pi / 180.0f;
		const float c = std::cos(radians), s = std::sin(radians);
		return Vector2f(point.x * c - point.y * s, point.x * s + point.y * c);
	}

	// An object's outline in its own pixels, y down, before rotation; empty for points, polylines, tiles and text
	std::vector<Vector2f> Outline(const Object& object)
	{
		std::vector<Vector2f> points;
		switch (object.kind)
		{
		case Object::Kind::Rectangle:
			points = { Vector2f(0.0f, 0.0f), Vector2f(object.size.x, 0.0f), object.size, Vector2f(0.0f, object.size.y) };
			break;
		case Object::Kind::Ellipse:
			for (int i = 0; i < s_EllipsePoints; ++i)
			{
				const float angle = 2.0f * s_Pi * (float)i / (float)s_EllipsePoints;
				points.emplace_back(object.size.x * 0.5f * (1.0f + std::cos(angle)), object.size.y * 0.5f * (1.0f + std::sin(angle)));
			}
			break;
		case Object::Kind::Polygon:
			points = object.points;
			break;
		default:
			break;
		}
		return points;
	}

	void ConvertCollision(const Tileset& tiled, const Tile& tiledTile, ::Tile& tile, Warnings& warnings)
	{
		const std::string where = "tile " + std::to_string(tiledTile.id) + " of tileset \"" + tiled.name + "\"";
		bool converted = false;
		for (const Object& shape : tiledTile.collision)
		{
			const std::vector<Vector2f> outline = Outline(shape);
			if (outline.size() < 3)
			{
				warnings.Add("Collision on " + where + ": only rectangles, ellipses and polygons are imported");
				continue;
			}
			if (converted)
			{
				warnings.Add("Collision on " + where + ": tiles have one shape, so only the first is imported");
				break;
			}
			converted = true;

			const bool wholeTile = shape.kind == Object::Kind::Rectangle && shape.rotation == 0.0f
				&& std::abs(shape.position.x) < 0.5f && std::abs(shape.position.y) < 0.5f
				&& std::abs(shape.size.x - (float)tiled.tileWidth) < 0.5f && std::abs(shape.size.y - (float)tiled.tileHeight) < 0.5f;
			if (wholeTile)
			{
				tile.SetCollisionShape(::Tile::CollisionShape::Rect);
				continue;
			}

			std::vector<Vector2f> vertices;
			for (const Vector2f& point : outline)
			{
				const Vector2f pixel = shape.position + Rotate(point, shape.rotation);
				vertices.emplace_back(pixel.x / (float)tiled.tileWidth, pixel.y / (float)tiled.tileHeight);
			}
			tile.SetCollisionShape(::Tile::CollisionShape::Polygon);
			tile.SetVertices(vertices);
		}

		if (tiledTile.oneWay)
		{
			if (tile.GetCollisionShape() == ::Tile::CollisionShape::Rect)
				tile.SetOneWay(true);
			else
				warnings.Add("Tile " + std::to_string(tiledTile.id) + " of tileset \"" + tiled.name + "\": OneWay needs a rectangle covering the whole tile, so it's left off");
		}
	}

	// The terrain at a slot: Wang colour N is terrain N - 1, and 0 is none
	int32_t TerrainOf(uint32_t colour, size_t colourCount)
	{
		return colour == 0 || colour > colourCount ? TileTerrain::s_None : (int32_t)colour - 1;
	}

	// The most common terrain at the sides, the later on a tie; none if no side has one
	int32_t SideCentre(const std::array<int32_t, TileTerrain::SlotCount>& slots)
	{
		std::map<int32_t, int> counts;
		for (size_t slot = TileTerrain::Top; slot < TileTerrain::SlotCount; slot += 2)
			if (slots[slot] != TileTerrain::s_None)
				counts[slots[slot]]++;
		int32_t best = TileTerrain::s_None;
		int bestCount = 0;
		for (const auto& [terrain, count] : counts)
		{
			if (count >= bestCount)
			{
				best = terrain;
				bestCount = count;
			}
		}
		return best;
	}

	void ConvertWangSet(const Tileset& tiled, const WangSet& wang, ::Tileset& tileset, bool isometric, Warnings& warnings)
	{
		TerrainSet set;
		set.name = wang.name;
		set.mode = wang.type == WangSet::Type::Corner ? TerrainSet::Mode::Corners : TerrainSet::Mode::CornersAndSides;
		set.grid = isometric ? TerrainSet::Grid::Isometric : TerrainSet::Grid::Square;
		set.flipHorizontally = tiled.hFlip;
		set.flipVertically = tiled.vFlip;
		set.rotate = tiled.rotate;
		set.preferDrawnTiles = tiled.preferUntransformed;
		for (size_t i = 0; i < wang.colours.size(); ++i)
		{
			std::string name = wang.colours[i].name;
			if (name.empty())
				name = wang.colours.size() == 1 && !wang.name.empty() ? wang.name : "Terrain " + std::to_string(i + 1);
			set.terrains.push_back({ name, wang.colours[i].colour });
		}

		if (wang.type == WangSet::Type::Edge)
			warnings.Add("Wang set \"" + wang.name + "\" of tileset \"" + tiled.name + "\" is an edge set, so it's imported as Corners and Sides, each corner taking the lower terrain of its two sides");

		const size_t setIndex = tileset.GetTerrainSets().size();
		tileset.AddTerrainSet(set);

		for (const WangTile& wangTile : wang.tiles)
		{
			if (wangTile.tile >= tileset.GetNumberOfTiles())
				continue;
			if (static_cast<const ::Tileset&>(tileset).GetTile(wangTile.tile).GetTerrain().set != TileTerrain::s_None)
			{
				warnings.Add("Tile " + std::to_string(wangTile.tile) + " of tileset \"" + tiled.name + "\" is in more than one Wang set, but a tile can be in one terrain set, so it stays in the first");
				continue;
			}

			TileTerrain terrain;
			terrain.set = (int32_t)setIndex;
			for (size_t slot = 0; slot < TileTerrain::SlotCount; ++slot)
				terrain.slots[slot] = TerrainOf(wangTile.wangId[slot], wang.colours.size());

			switch (wang.type)
			{
			case WangSet::Type::Corner:
				for (size_t slot = TileTerrain::Top; slot < TileTerrain::SlotCount; slot += 2)
					terrain.slots[slot] = TileTerrain::s_None;
				terrain.centre = TerrainSet::CornerCentre(terrain.slots);
				break;
			case WangSet::Type::Edge:
				// The solver gives a corner the earliest terrain around it, and none is earliest of all
				for (size_t slot = TileTerrain::TopRight; slot < TileTerrain::SlotCount; slot += 2)
					terrain.slots[slot] = std::min(terrain.slots[slot - 1], terrain.slots[(slot + 1) % TileTerrain::SlotCount]);
				terrain.centre = SideCentre(terrain.slots);
				break;
			case WangSet::Type::Mixed:
				terrain.centre = SideCentre(terrain.slots);
				if (terrain.centre == TileTerrain::s_None)
					terrain.centre = TerrainSet::CornerCentre(terrain.slots);
				break;
			}
			if (terrain.centre != TileTerrain::s_None)
				tileset.SetTileTerrain(wangTile.tile, terrain);
		}
	}

	// Where Tiled's pixels go in the map's local space, and how tilemaps are placed to match
	struct Layout
	{
		Orientation orientation = Orientation::orthogonal;
		float unit = 1.0f;
		float cellHeight = 1.0f;
		float tileHeightPixels = 1.0f;
		// Screen pixels' x of the left of an isometric map, where Tiled starts its image layers
		float isometricLeft = 0.0f;

		// A screen position, as image layers and orthogonal or hexagonal objects use
		Vector2f Screen(Vector2f pixel) const
		{
			return Vector2f((pixel.x - isometricLeft) * unit, -pixel.y * unit);
		}

		// An object's position: on isometric maps Tiled measures objects along the map's axes, a tile height per tile
		Vector2f ObjectPoint(Vector2f pixel) const
		{
			if (orientation != Orientation::isometric)
				return Vector2f(pixel.x * unit, -pixel.y * unit);
			const float column = pixel.x / tileHeightPixels;
			const float row = pixel.y / tileHeightPixels;
			return Vector2f((column - row) * 0.5f, -(column + row) * 0.5f * cellHeight);
		}

		// A vector, such as a layer's offset
		Vector2f Offset(Vector2f pixel) const
		{
			return Vector2f(pixel.x * unit, -pixel.y * unit);
		}

		// Moves a hex tilemap so its cell (0, 0)'s bounds start at the origin, as Tiled's do
		Vector2f TilemapOrigin() const
		{
			return orientation == Orientation::hexagonal ? Vector2f(0.5f, -0.5f * cellHeight) : Vector2f();
		}
	};

	struct Inherited
	{
		bool visible = true;
		Colour tint{ 1.0f, 1.0f, 1.0f, 1.0f };
	};

	Colour Multiply(const Colour& a, const Colour& b)
	{
		return Colour(a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a);
	}

	class Builder
	{
	public:
		Builder(Scene& scene, const Map& map, const std::filesystem::path& destination, Warnings& warnings)
			: m_Scene(scene), m_Map(map), m_Warnings(warnings)
		{
			m_Layout.orientation = map.orientation == Map::Orientation::Isometric ? Orientation::isometric
				: (map.orientation == Map::Orientation::Hexagonal ? Orientation::hexagonal : Orientation::orthogonal);
			m_Layout.unit = map.tileWidth > 0 ? 1.0f / (float)map.tileWidth : 1.0f;
			m_Layout.cellHeight = map.tileWidth > 0 ? (float)map.tileHeight / (float)map.tileWidth : 1.0f;
			m_Layout.tileHeightPixels = (float)std::max(map.tileHeight, 1u);
			if (m_Layout.orientation == Orientation::isometric)
				m_Layout.isometricLeft = (float)map.height * (float)map.tileWidth * 0.5f;

			m_Destination = destination;
			for (const MapTileset& entry : map.tilesets)
				m_Tilesets.push_back(entry.tileset.unusable ? nullptr : WriteTileset(entry.tileset, destination, m_Layout.orientation == Orientation::isometric, warnings));
		}

		Entity Build()
		{
			Entity root = m_Scene.CreateEntity(m_Map.path.stem().string());
			root.GetOrAddComponent<TransformComponent>();
			BuildLayers(root, m_Map.layers, Inherited());
			return root;
		}

	private:
		// The tileset a GID is from, and the tile index in it; false if it's from no usable tileset
		bool Resolve(uint32_t gid, size_t& tileset, uint32_t& tile) const
		{
			const uint32_t id = gid & s_GidMask;
			if (id == 0)
				return false;
			bool found = false;
			for (size_t i = 0; i < m_Map.tilesets.size(); ++i)
			{
				if (m_Map.tilesets[i].firstGid <= id && (!found || m_Map.tilesets[i].firstGid > m_Map.tilesets[tileset].firstGid))
				{
					tileset = i;
					found = true;
				}
			}
			if (!found || !m_Tilesets[tileset])
				return false;
			tile = id - m_Map.tilesets[tileset].firstGid;
			return tile < m_Tilesets[tileset]->GetNumberOfTiles();
		}

		Entity CreateChild(Entity parent, const std::string& name)
		{
			Entity entity = m_Scene.CreateEntity(name);
			entity.GetOrAddComponent<TransformComponent>();
			parent.AddChild(entity);
			return entity;
		}

		float NextZ()
		{
			return s_LayerStep * (float)(++m_LayerCount);
		}

		void BuildLayers(Entity parent, const std::vector<Layer>& layers, const Inherited& inherited)
		{
			for (const Layer& layer : layers)
			{
				Inherited here{ inherited.visible && layer.visible, Multiply(inherited.tint, layer.tint) };
				here.tint.a *= layer.opacity;
				switch (layer.kind)
				{
				case Layer::Kind::Tiles: BuildTileLayer(parent, layer, here); break;
				case Layer::Kind::Objects: BuildObjectLayer(parent, layer, here); break;
				case Layer::Kind::Image: BuildImageLayer(parent, layer, here); break;
				case Layer::Kind::Group:
				{
					Entity group = CreateChild(parent, layer.name);
					const Vector2f offset = m_Layout.Offset(layer.offset);
					group.GetComponent<TransformComponent>().SetPosition(Vector3f(offset.x, offset.y, 0.0f));
					BuildLayers(group, layer.children, here);
					break;
				}
				}
			}
		}

		void SetUpTilemap(Entity entity, TilemapComponent& tilemap, const Ref<::Tileset>& tileset, const Inherited& inherited)
		{
			tilemap.tileWidth = m_Map.tileWidth;
			tilemap.tileHeight = m_Map.tileHeight;
			tilemap.tileset = tileset;
			tilemap.visible = inherited.visible;
			tilemap.tint = inherited.tint;
			// Under a parent, a body needs a Rigid Body 2D
			if (tileset && tileset->HasCollision())
				entity.AddComponent<RigidBody2DComponent>().type = RigidBody2DComponent::BodyType::STATIC;
		}

		void BuildTileLayer(Entity parent, const Layer& layer, const Inherited& inherited)
		{
			const float z = NextZ();
			const Vector2f position = m_Layout.Offset(layer.offset) + m_Layout.TilemapOrigin();

			// The tilesets the layer uses, in the map's order
			std::map<size_t, std::vector<uint32_t>> cellsByTileset;
			bool rotated = false;
			bool unknown = false;
			for (size_t i = 0; i < layer.gids.size(); ++i)
			{
				const uint32_t gid = layer.gids[i];
				if ((gid & s_GidMask) == 0)
					continue;
				rotated |= (gid & s_RotateHexBit) != 0;
				size_t tileset = 0;
				uint32_t tile = 0;
				if (!Resolve(gid, tileset, tile))
				{
					unknown = true;
					continue;
				}
				std::vector<uint32_t>& cells = cellsByTileset[tileset];
				if (cells.empty())
					cells.assign(layer.gids.size(), 0);
				cells[i] = (tile + 1) | (gid & s_FlipBits);
			}
			if (rotated)
				m_Warnings.Add("Layer \"" + layer.name + "\": hex tiles rotated by 120 degrees aren't supported, so they're shown unrotated");
			if (unknown)
				m_Warnings.Add("Layer \"" + layer.name + "\": some cells use a tileset that wasn't imported, so they're empty");

			if (cellsByTileset.empty())
			{
				// An empty layer, ready to paint with the map's first tileset
				Ref<::Tileset> first;
				for (const Ref<::Tileset>& tileset : m_Tilesets)
					if (tileset && !first)
						first = tileset;
				BuildTilemap(parent, layer.name, layer, {}, first, inherited, Vector3f(position.x, position.y, z));
				return;
			}

			size_t part = 0;
			for (const auto& [tileset, cells] : cellsByTileset)
			{
				const std::string name = part == 0 ? layer.name : layer.name + " (" + m_Map.tilesets[tileset].tileset.name + ")";
				BuildTilemap(parent, name, layer, cells, m_Tilesets[tileset], inherited, Vector3f(position.x, position.y, z + s_SplitStep * (float)part));
				part++;
			}
		}

		void BuildTilemap(Entity parent, const std::string& name, const Layer& layer, const std::vector<uint32_t>& cells,
			const Ref<::Tileset>& tileset, const Inherited& inherited, const Vector3f& position)
		{
			Entity entity = CreateChild(parent, name);
			entity.GetComponent<TransformComponent>().SetPosition(position);
			TilemapComponent& tilemap = entity.AddComponent<TilemapComponent>(m_Layout.orientation, layer.width, layer.height);
			SetUpTilemap(entity, tilemap, tileset, inherited);
			for (size_t i = 0; i < cells.size(); ++i)
				tilemap.tiles[i / layer.width][i % layer.width] = cells[i];
			tilemap.Rebuild();
		}

		void BuildImageLayer(Entity parent, const Layer& layer, const Inherited& inherited)
		{
			const float z = NextZ();
			if (!inherited.visible)
				m_Warnings.Add("Image layer \"" + layer.name + "\" is hidden in Tiled, but sprites can't be hidden, so it shows");

			Entity entity = CreateChild(parent, layer.name);
			SpriteComponent& sprite = entity.AddComponent<SpriteComponent>();
			sprite.tint = inherited.tint;
			Vector2f size((float)layer.imageWidth, (float)layer.imageHeight);
			if (!layer.image.empty())
			{
				sprite.texturePath = ImportImage(layer.image, m_Destination, m_Warnings);
				sprite.texture = AssetManager::GetTexture(sprite.texturePath);
				if (sprite.texture && (size.x == 0.0f || size.y == 0.0f))
					size = Vector2f((float)sprite.texture->GetWidth(), (float)sprite.texture->GetHeight());
			}

			// A sprite is a unit square about its position
			const Vector2f topLeft = m_Layout.Offset(layer.offset) + m_Layout.Screen(Vector2f());
			const Vector2f extent = size * m_Layout.unit;
			TransformComponent& transform = entity.GetComponent<TransformComponent>();
			transform.SetPosition(Vector3f(topLeft.x + extent.x * 0.5f, topLeft.y - extent.y * 0.5f, z));
			transform.SetScale(Vector3f(extent.x, extent.y, 1.0f));
		}

		void BuildObjectLayer(Entity parent, const Layer& layer, const Inherited& inherited)
		{
			const float z = NextZ();
			Entity group = CreateChild(parent, layer.name);
			const Vector2f offset = m_Layout.Offset(layer.offset);
			group.GetComponent<TransformComponent>().SetPosition(Vector3f(offset.x, offset.y, z));

			for (const Object& object : layer.objects)
				BuildObject(group, layer, object, inherited);
		}

		template<typename T>
		T& AddTriggerCollider(Entity entity)
		{
			T& collider = entity.AddComponent<T>();
			collider.isTrigger = true;
			// Under a parent, a body needs a Rigid Body 2D
			entity.GetOrAddComponent<RigidBody2DComponent>().type = RigidBody2DComponent::BodyType::STATIC;
			return collider;
		}

		void BuildObject(Entity parent, const Layer& layer, const Object& object, const Inherited& inherited)
		{
			const std::string where = "layer \"" + layer.name + "\"";
			if (object.fromTemplate)
				m_Warnings.Add("Objects from templates in " + where + " are imported only as far as the map itself describes them");

			Entity entity = CreateChild(parent, object.name.empty() ? std::string("Object") : object.name);
			TransformComponent& transform = entity.GetComponent<TransformComponent>();
			const Vector2f position = m_Layout.ObjectPoint(object.position);
			transform.SetPosition(Vector3f(position.x, position.y, 0.0f));

			const bool isometric = m_Layout.orientation == Orientation::isometric;
			if (isometric && object.rotation != 0.0f)
				m_Warnings.Add("Rotated objects on isometric maps keep their position but not their rotation, in " + where);
			if (!isometric)
				transform.SetRotation(Quaternion(Vector3f(0.0f, 0.0f, -object.rotation * s_Pi / 180.0f)));

			// Points relative to the entity, in its unrotated space
			auto local = [&](Vector2f point)
				{
					return isometric ? m_Layout.ObjectPoint(object.position + point) - position : Vector2f(point.x * m_Layout.unit, -point.y * m_Layout.unit);
				};

			switch (object.kind)
			{
			case Object::Kind::Point:
				break;
			case Object::Kind::Text:
				m_Warnings.Add("Text objects aren't imported, so they're empty entities, in " + where);
				break;
			case Object::Kind::Rectangle:
				if (object.size.x <= 0.0f || object.size.y <= 0.0f)
					break;
				if (!isometric)
				{
					BoxCollider2DComponent& box = AddTriggerCollider<BoxCollider2DComponent>(entity);
					box.size = object.size * (0.5f * m_Layout.unit);
					box.offset = local(object.size * 0.5f);
					break;
				}
				[[fallthrough]];
			case Object::Kind::Ellipse:
				if (!isometric && object.kind == Object::Kind::Ellipse && object.size.x == object.size.y)
				{
					CircleCollider2DComponent& circle = AddTriggerCollider<CircleCollider2DComponent>(entity);
					circle.radius = object.size.x * 0.5f * m_Layout.unit;
					circle.offset = local(object.size * 0.5f);
					break;
				}
				[[fallthrough]];
			case Object::Kind::Polygon:
			{
				PolygonCollider2DComponent& polygon = AddTriggerCollider<PolygonCollider2DComponent>(entity);
				polygon.vertices.clear();
				for (const Vector2f& point : Outline(object))
					polygon.vertices.push_back(local(point));
				break;
			}
			case Object::Kind::Polyline:
			{
				EdgeCollider2DComponent& edge = AddTriggerCollider<EdgeCollider2DComponent>(entity);
				edge.points.clear();
				for (const Vector2f& point : object.points)
					edge.points.push_back(local(point));
				break;
			}
			case Object::Kind::Tile:
				BuildTileObject(entity, object, inherited);
				break;
			}
		}

		// A one-cell tilemap: Tiled places the tile's bottom left at the object's position (bottom centre on isometric maps)
		void BuildTileObject(Entity entity, const Object& object, const Inherited& inherited)
		{
			size_t tilesetIndex = 0;
			uint32_t tile = 0;
			if (!Resolve(object.gid, tilesetIndex, tile))
			{
				m_Warnings.Add("A tile object uses a tileset that wasn't imported, so it's empty");
				return;
			}
			const Tileset& tiled = m_Map.tilesets[tilesetIndex].tileset;
			const Vector2f drawn = Vector2f(object.size.x > 0.0f ? object.size.x : (float)tiled.tileWidth,
				object.size.y > 0.0f ? object.size.y : (float)tiled.tileHeight) * m_Layout.unit;

			TilemapComponent& tilemap = entity.AddComponent<TilemapComponent>(Orientation::orthogonal, 1u, 1u);
			SetUpTilemap(entity, tilemap, m_Tilesets[tilesetIndex], inherited);
			tilemap.tileWidth = tiled.tileWidth;
			tilemap.tileHeight = tiled.tileHeight;
			tilemap.tiles[0][0] = (tile + 1) | (object.gid & s_FlipBits);
			tilemap.visible = inherited.visible && object.visible;
			tilemap.Rebuild();

			// The cell is 1 wide and TileHeight / TileWidth high, with its top left at the entity
			const float cellHeight = (float)tiled.tileHeight / (float)std::max(tiled.tileWidth, 1u);
			TransformComponent& transform = entity.GetComponent<TransformComponent>();
			transform.SetScale(Vector3f(drawn.x, drawn.y / cellHeight, 1.0f));
			Vector2f bottomLeft = Vector2f(transform.GetPosition().x, transform.GetPosition().y);
			if (m_Layout.orientation == Orientation::isometric)
				bottomLeft.x -= drawn.x * 0.5f;
			const float angle = m_Layout.orientation == Orientation::isometric ? 0.0f : -object.rotation * s_Pi / 180.0f;
			// Up the object's height, turned with it
			const Vector2f up(-std::sin(angle) * drawn.y, std::cos(angle) * drawn.y);
			transform.SetPosition(Vector3f(bottomLeft.x + up.x, bottomLeft.y + up.y, 0.0f));
		}

		Scene& m_Scene;
		const Map& m_Map;
		Warnings& m_Warnings;
		Layout m_Layout;
		std::filesystem::path m_Destination;
		std::vector<Ref<::Tileset>> m_Tilesets;
		int m_LayerCount = 0;
	};
}

std::string CheckMap(const Map& map, Warnings& warnings)
{
	if (IsRulesMap(map))
		return "It's a Tiled Automapping rules map (its layers are named input_, output_ or regions), so it isn't imported as a level.";
	if (map.orientation == Map::Orientation::Staggered)
		return "Staggered maps aren't supported. In Tiled, make the map isometric, orthogonal or hexagonal.";
	if (map.orientation == Map::Orientation::Hexagonal && (map.staggerAxis != "x" || map.staggerIndex != "odd"))
		return "Only flat-top hexagonal maps with odd columns shifted down are supported (Stagger Axis X, Stagger Index Odd in Tiled).";
	if (map.tileWidth == 0 || map.tileHeight == 0)
		return "The map has no tile size.";
	if (map.orientation == Map::Orientation::Hexagonal && map.hexSideLength * 2 != map.tileWidth)
		warnings.Add("The map's hex side length isn't half its tile width, which hexes here always are, so its hexes will be spaced differently");
	return {};
}

std::string TilesetFileName(const Tileset& tileset)
{
	if (!tileset.source.empty())
		return tileset.source.stem().string() + ".tileset";
	return SafeFileName(tileset.name) + ".tileset";
}

Ref<::Tileset> WriteTileset(const Tileset& tiled, const std::filesystem::path& destination, bool isometric, Warnings& warnings)
{
	if (tiled.unusable || tiled.tileWidth == 0 || tiled.tileHeight == 0)
		return nullptr;

	const std::filesystem::path folder = ProjectFolder(destination);
	const std::filesystem::path imagePath = ImportImage(tiled.image, folder, warnings);
	Ref<Texture2D> texture = AssetManager::GetTexture(imagePath);
	if (!texture)
	{
		warnings.Add("Tileset \"" + tiled.name + "\": its image couldn't be loaded");
		return nullptr;
	}
	if (tiled.spacing == 0 && tiled.margin == 0 && (texture->GetWidth() % tiled.tileWidth != 0 || texture->GetHeight() % tiled.tileHeight != 0))
		warnings.Add("Tileset \"" + tiled.name + "\": its image isn't a whole number of tiles across and down, so tiles after the first row may be shifted");

	Ref<::Tileset> tileset = CreateRef<::Tileset>();
	Ref<SubTexture2D> subTexture = CreateRef<SubTexture2D>(texture, tiled.tileWidth, tiled.tileHeight);
	tileset->SetSubTexture(subTexture);
	const uint32_t columns = std::max(subTexture->GetCellsWide(), 1u);

	bool collision = false;
	for (const Tile& tiledTile : tiled.tiles)
	{
		if (tiledTile.id >= tileset->GetNumberOfTiles())
			continue;
		if (tiledTile.probability != 1.0)
			tileset->SetTileProbability(tiledTile.id, tiledTile.probability);
		if (!tiledTile.frames.empty())
		{
			std::vector<::Tile::Frame> frames;
			for (const Frame& frame : tiledTile.frames)
				frames.push_back({ frame.tile, (float)frame.milliseconds / 1000.0f });
			tileset->SetTileFrames(tiledTile.id, frames);
		}
		::Tile& tile = tileset->GetTile(tiledTile.id % columns, tiledTile.id / columns);
		ConvertCollision(tiled, tiledTile, tile, warnings);
		collision |= tile.GetCollisionShape() != ::Tile::CollisionShape::None;
	}
	tileset->SetHasCollision(collision);

	for (const WangSet& wang : tiled.wangSets)
		ConvertWangSet(tiled, wang, *tileset, isometric || tiled.isometricGrid, warnings);
	tileset->TidyTerrains();

	const std::filesystem::path path = folder / TilesetFileName(tiled);
	const bool cached = AssetManager::Exists(path);
	std::error_code folderError;
	std::filesystem::create_directories(ProjectDirectory() / folder, folderError);
	if (!tileset->SaveAs(path))
	{
		warnings.Add("Tileset \"" + tiled.name + "\" couldn't be written to " + path.generic_string());
		return nullptr;
	}

	// Loaded from where it was written, replacing what an earlier import left
	Ref<::Tileset> written = AssetManager::GetAsset<::Tileset>(path);
	if (written && cached && !written->Reload())
		return nullptr;
	return written;
}

Entity BuildMap(Scene& scene, const Map& map, const std::filesystem::path& destination, Warnings& warnings)
{
	Builder builder(scene, map, ProjectFolder(destination), warnings);
	return builder.Build();
}
}
