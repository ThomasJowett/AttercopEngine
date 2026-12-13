#pragma once

#include <cstdint>
#include <vector>

// Merges tile shapes into outlines. Corners are on an integer lattice with y up, so the edges two tiles share match exactly
namespace TileOutlines
{
	struct Point
	{
		int32_t x = 0;
		int32_t y = 0;

		bool operator==(const Point& other) const { return x == other.x && y == other.y; }
		bool operator!=(const Point& other) const { return !(*this == other); }
	};

	// A tile's corners, anticlockwise
	using Cell = std::vector<Point>;
	using Outline = std::vector<Point>;

	// The tile at column, row (rows run down), one lattice unit per tile
	Cell Square(int32_t column, int32_t row);

	// The flat-top hex at column, row, odd columns half a hex lower; a lattice unit is a quarter of its width and half its height
	Cell Hex(int32_t column, int32_t row);

	// The outlines of the cells joined together: outer ones anticlockwise and holes clockwise, so the tiles are always
	// on the left. Cells that only touch at a corner get separate outlines, and straight runs are a single edge
	std::vector<Outline> Build(const std::vector<Cell>& cells);

	// Twice the outline's signed area: positive anticlockwise
	int64_t DoubleArea(const Outline& outline);
}
