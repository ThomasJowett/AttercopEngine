#include "vendor/doctest.h"

#include "Physics/TileOutlines.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace TileOutlineTests
{
	using namespace TileOutlines;

	// Squares from rows of text, '#' solid
	std::vector<Cell> Squares(std::initializer_list<const char*> rows)
	{
		std::vector<Cell> cells;
		int32_t row = 0;
		for (const char* text : rows)
		{
			for (int32_t column = 0; text[column]; ++column)
			{
				if (text[column] == '#')
					cells.push_back(Square(column, row));
			}
			++row;
		}
		return cells;
	}

	bool Contains(const Outline& outline, Point point)
	{
		return std::find(outline.begin(), outline.end(), point) != outline.end();
	}

	// The outlines' corner counts, smallest first
	std::vector<size_t> CornerCounts(const std::vector<Outline>& outlines)
	{
		std::vector<size_t> counts;
		for (const Outline& outline : outlines)
			counts.push_back(outline.size());
		std::sort(counts.begin(), counts.end());
		return counts;
	}
}

using namespace TileOutlineTests;

TEST_CASE("Tile outlines: a row of tiles is one rectangle")
{
	const std::vector<Outline> outlines = Build(Squares({ "###" }));
	REQUIRE(outlines.size() == 1);
	CHECK(outlines[0].size() == 4);
	CHECK(DoubleArea(outlines[0]) == 6);
	CHECK(Contains(outlines[0], { 0, 0 }));
	CHECK(Contains(outlines[0], { 3, 0 }));
	CHECK(Contains(outlines[0], { 3, -1 }));
	CHECK(Contains(outlines[0], { 0, -1 }));
}

TEST_CASE("Tile outlines: an L shape has six corners")
{
	const std::vector<Outline> outlines = Build(Squares({ "#", "#", "##" }));
	REQUIRE(outlines.size() == 1);
	CHECK(outlines[0].size() == 6);
	CHECK(DoubleArea(outlines[0]) == 8);
}

TEST_CASE("Tile outlines: a ring has an outer outline and a clockwise hole")
{
	const std::vector<Outline> outlines = Build(Squares({ "###", "# #", "###" }));
	REQUIRE(outlines.size() == 2);
	const auto outer = std::max_element(outlines.begin(), outlines.end(),
		[](const Outline& a, const Outline& b) { return DoubleArea(a) < DoubleArea(b); });
	const auto hole = std::min_element(outlines.begin(), outlines.end(),
		[](const Outline& a, const Outline& b) { return DoubleArea(a) < DoubleArea(b); });
	CHECK(DoubleArea(*outer) == 18);
	CHECK(DoubleArea(*hole) == -2);
	CHECK(outer->size() == 4);
	CHECK(hole->size() == 4);
}

TEST_CASE("Tile outlines: tiles that touch at a corner keep separate outlines")
{
	const std::vector<Outline> outlines = Build(Squares({ "#.", ".#" }));
	REQUIRE(outlines.size() == 2);
	for (const Outline& outline : outlines)
	{
		CHECK(outline.size() == 4);
		CHECK(DoubleArea(outline) == 2);
	}
}

TEST_CASE("Tile outlines: a hole touching the outside at a corner")
{
	// The gap's corner meets the outer edge's corner, so the walk passes that corner twice
	const std::vector<Outline> outlines = Build(Squares({ "##", "#.", "###" }));
	int64_t total = 0;
	for (const Outline& outline : outlines)
		total += DoubleArea(outline);
	CHECK(total == 12);
	for (const Outline& outline : outlines)
		CHECK(outline.size() >= 4);
}

TEST_CASE("Tile outlines: a repeated tile adds nothing")
{
	std::vector<Cell> cells = Squares({ "##" });
	cells.push_back(Square(0, 0));
	const std::vector<Outline> outlines = Build(cells);
	REQUIRE(outlines.size() == 1);
	CHECK(CornerCounts(outlines) == std::vector<size_t>{ 4 });
}

TEST_CASE("Tile outlines: hexes share their edges")
{
	SUBCASE("Two hexes in the same column")
	{
		const std::vector<Outline> outlines = Build({ Hex(0, 0), Hex(0, 1) });
		REQUIRE(outlines.size() == 1);
		CHECK(outlines[0].size() == 10);
		CHECK(DoubleArea(outlines[0]) == 2 * DoubleArea(Hex(0, 0)));
	}

	SUBCASE("An even column and the odd column beside it")
	{
		const std::vector<Outline> outlines = Build({ Hex(0, 0), Hex(1, 0) });
		REQUIRE(outlines.size() == 1);
		CHECK(outlines[0].size() == 10);
	}

	SUBCASE("A hex on its own is anticlockwise")
	{
		CHECK(DoubleArea(Hex(3, 2)) > 0);
	}

	SUBCASE("Six hexes around an empty one leave a hole")
	{
		// Neighbours of the odd column 1, row 1
		const std::vector<Outline> outlines = Build({ Hex(1, 0), Hex(1, 2), Hex(0, 1), Hex(0, 2), Hex(2, 1), Hex(2, 2) });
		REQUIRE(outlines.size() == 2);
		CHECK(CornerCounts(outlines).front() == 6);
		const auto hole = std::min_element(outlines.begin(), outlines.end(),
			[](const Outline& a, const Outline& b) { return DoubleArea(a) < DoubleArea(b); });
		CHECK(DoubleArea(*hole) == -DoubleArea(Hex(1, 1)));
	}
}

TEST_CASE("Tile outlines: no tiles, no outlines")
{
	CHECK(Build({}).empty());
}
