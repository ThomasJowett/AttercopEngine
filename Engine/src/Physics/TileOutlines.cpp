#include "TileOutlines.h"

#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace TileOutlines
{
	namespace
	{
		using Edge = std::pair<std::pair<int32_t, int32_t>, std::pair<int32_t, int32_t>>;

		Edge MakeEdge(const Point& from, const Point& to)
		{
			return { { from.x, from.y }, { to.x, to.y } };
		}

		Point To(const Edge& edge) { return { edge.second.first, edge.second.second }; }

		// The turn from one direction to the next in radians, positive anticlockwise
		double Turn(const Point& from, const Point& via, const Point& to)
		{
			const double inX = (double)via.x - from.x;
			const double inY = (double)via.y - from.y;
			const double outX = (double)to.x - via.x;
			const double outY = (double)to.y - via.y;
			return std::atan2(inX * outY - inY * outX, inX * outX + inY * outY);
		}

		// Drops corners that lie on a straight line between their neighbours
		Outline RemoveStraightCorners(const Outline& outline)
		{
			Outline result = outline;
			bool removed = true;
			while (removed && result.size() > 3)
			{
				removed = false;
				for (size_t i = 0; i < result.size(); ++i)
				{
					const Point& previous = result[(i + result.size() - 1) % result.size()];
					const Point& current = result[i];
					const Point& next = result[(i + 1) % result.size()];
					const int64_t cross = (int64_t)(current.x - previous.x) * (next.y - current.y) - (int64_t)(current.y - previous.y) * (next.x - current.x);
					if (cross == 0)
					{
						result.erase(result.begin() + (std::ptrdiff_t)i);
						removed = true;
						break;
					}
				}
			}
			return result;
		}
	}

	Cell Square(int32_t column, int32_t row)
	{
		return { { column, -row - 1 }, { column + 1, -row - 1 }, { column + 1, -row }, { column, -row } };
	}

	Cell Hex(int32_t column, int32_t row)
	{
		const int32_t x = 3 * column;
		const int32_t y = -(2 * row + (column & 1));
		return { { x + 2, y }, { x + 1, y + 1 }, { x - 1, y + 1 }, { x - 2, y }, { x - 1, y - 1 }, { x + 1, y - 1 } };
	}

	std::vector<Outline> Build(const std::vector<Cell>& cells)
	{
		// An edge two cells share runs both ways, and cancels
		std::set<Edge> edges;
		std::set<std::vector<std::pair<int32_t, int32_t>>> seen;
		for (const Cell& cell : cells)
		{
			std::vector<std::pair<int32_t, int32_t>> corners;
			for (const Point& corner : cell)
				corners.push_back({ corner.x, corner.y });
			if (!seen.insert(corners).second)
				continue;
			for (size_t i = 0; i < cell.size(); ++i)
			{
				const Edge edge = MakeEdge(cell[i], cell[(i + 1) % cell.size()]);
				const Edge reverse = MakeEdge(cell[(i + 1) % cell.size()], cell[i]);
				if (!edges.erase(reverse))
					edges.insert(edge);
			}
		}

		std::multimap<std::pair<int32_t, int32_t>, Point> outgoing;
		for (const Edge& edge : edges)
			outgoing.insert({ edge.first, To(edge) });

		std::vector<Outline> outlines;
		while (!outgoing.empty())
		{
			const Point start = { outgoing.begin()->first.first, outgoing.begin()->first.second };
			Point previous = start;
			Point current = outgoing.begin()->second;
			outgoing.erase(outgoing.begin());

			Outline outline = { start };
			while (current != start)
			{
				outline.push_back(current);
				// Turning as far left as possible keeps outlines that touch at a corner apart
				auto [first, last] = outgoing.equal_range({ current.x, current.y });
				if (first == last)
					break;
				auto chosen = first;
				double chosenTurn = Turn(previous, current, chosen->second);
				for (auto it = std::next(first); it != last; ++it)
				{
					const double turn = Turn(previous, current, it->second);
					if (turn > chosenTurn)
					{
						chosen = it;
						chosenTurn = turn;
					}
				}
				previous = current;
				current = chosen->second;
				outgoing.erase(chosen);
			}

			Outline simplified = RemoveStraightCorners(outline);
			if (simplified.size() >= 3)
				outlines.push_back(simplified);
		}
		return outlines;
	}

	int64_t DoubleArea(const Outline& outline)
	{
		int64_t area = 0;
		for (size_t i = 0; i < outline.size(); ++i)
		{
			const Point& a = outline[i];
			const Point& b = outline[(i + 1) % outline.size()];
			area += (int64_t)a.x * b.y - (int64_t)b.x * a.y;
		}
		return area;
	}
}
