# Importing from Tiled

The Editor imports maps (`.tmx`) and tilesets (`.tsx`) made in [Tiled](https://www.mapeditor.org/).
Each Tiled tileset becomes a `.tileset`, and each map becomes entities in the open scene, under one
root named after the map.

## Importing

- **Import Assets in the Content Explorer:** choose `.tmx` or `.tsx` files. Tilesets are written
  to the folder the Content Explorer is showing, and a map is added to the open scene.
- **Drag a `.tmx` onto the viewport:** the map is added to the scene as one undoable step, and its
  tilesets are written to a folder named after the map.

Importing a map also writes every tileset it uses, whether it's a `.tsx` or embedded in the map.
An embedded tileset is written as if it had been exported first, as `<tileset name>.tileset`. A
tileset image outside the project is copied into the same folder; an image already in the project
is used where it is.

Importing again overwrites the `.tileset` files and adds a second copy of the map to the scene.

Anything that can't be imported is logged once as a warning in the Console, starting with the
file's name. The rest of the file still imports.

## Maps

Supported orientations:

| Tiled | Imported as |
| --- | --- |
| Orthogonal | Orthographic tilemaps |
| Isometric | Isometric tilemaps |
| Hexagonal, Stagger Axis X, Stagger Index Odd | Flat-top hex tilemaps |

Staggered maps, pointy-top hex maps (Stagger Axis Y) and hex maps with even columns shifted are
refused, as are Automapping rules maps (layers named `input_`, `inputnot_`, `output_` or
`regions`). Infinite maps import with empty layers.

One unit is one map tile wide, and y points up. The map's top-left corner is at the root's origin.

## Layers

| Tiled layer | Imported as |
| --- | --- |
| Tile layer | One tilemap per tileset it uses |
| Object layer | An entity holding one entity per object |
| Image layer | A sprite the size of the image |
| Group | An entity holding its layers |

A tilemap uses one tileset, so a tile layer that mixes tilesets is split. The first part keeps the
layer's name and the others are named `<layer> (<tileset>)`. They sit 0.001 apart in Z, in the
order the tilesets are listed in the map.

Layers are drawn in Tiled's order: each layer is 0.01 further forward in Z than the one before.
Offsets, visibility, opacity and tint carry over, with a group's applied to everything in it.
Flipped tiles keep their flips.

Tile layer data can be CSV, XML, Base64, or Base64 compressed with zlib or gzip. zstd isn't
supported; set the map's tile layer format to CSV in Tiled.

Not imported: parallax, repeating image layers, hiding an image layer, the map's background
colour, and hex tiles rotated by 120 degrees.

## Objects

| Tiled object | Imported as |
| --- | --- |
| Rectangle | Box collider |
| Ellipse | Circle collider, or a 16-sided polygon if it isn't round |
| Polygon | Polygon collider |
| Polyline | Edge collider |
| Point | Empty entity |
| Tile object | A one-cell tilemap scaled to the object's size |
| Text | Empty entity |

Colliders are triggers on a static rigid body, so scripts can use them as areas with
`OnBeginContact`. Rotation carries over, except on isometric maps, where rectangles and ellipses
become polygons drawn along the map's axes. Objects from templates import with only what the map
itself says about them.

## Tilesets

| Tiled | Imported as |
| --- | --- |
| Tile probability | Tile probability |
| Animation | Tile frames |
| Whole-tile rectangle collision | Rect collision |
| Other rectangle, ellipse or polygon collision | Polygon collision |
| `OneWay` tile property set to `true` | One Way (Rect collision only) |
| Wang sets | Terrain sets |

A tile takes its first collision shape. Tilesets made from a collection of images, tilesets with
spacing or a margin, tile offsets and object alignment other than bottom-left aren't supported.

Custom properties other than `OneWay` aren't imported.

## Wang sets

Each Wang set becomes a terrain set, and its colours become its terrains in order. A set with one
unnamed colour names that terrain after the set; other unnamed colours are named `Terrain N`.

| Wang set | Terrain set mode |
| --- | --- |
| Corner | Corners |
| Mixed | Corners and Sides |
| Edge | Corners and Sides |

Terrain sets have no edge-only mode, so an edge set is imported as Corners and Sides. Each corner
takes the lower-numbered terrain of the two sides next to it, and the centre takes the terrain
most of its sides have. Painting gives the same results for most edge sets; check the ones that
rely on edges alone.

A tile can only belong to one terrain set, so a tile in more than one Wang set stays in the first.
The set's transformation options set the terrain set's flip options, and **Prefer Untransformed
Tiles** sets **Prefer Drawn Tiles**.

Terrains from before Tiled 1.5 aren't imported; open and save the tileset in a newer Tiled to turn
them into Wang sets.
