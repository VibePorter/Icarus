#include "ScalingGrid.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace icarus::movie {
namespace {
Matrix compose(Matrix p, Matrix c) {
	return {p.a * c.a + p.c * c.b, p.b * c.a + p.d * c.b, p.a * c.c + p.c * c.d, p.b * c.c + p.d * c.d,
		p.a * c.x + p.c * c.y + p.x, p.b * c.x + p.d * c.y + p.y};
}
bool rectangle(const Shape &shape) {
	if (shape.edges.size() != 4 || !shape.strokes.empty()) return false;
	const auto &b = shape.edgeBounds;
	for (const auto &edge : shape.edges) {
		if (edge.curved || (edge.start.x != edge.end.x && edge.start.y != edge.end.y)) return false;
		for (const auto &p : {edge.start, edge.end})
			if ((p.x != b[0] && p.x != b[1]) || (p.y != b[2] && p.y != b[3])) return false;
	}
	return b[0] < b[1] && b[2] < b[3];
}
struct Part { double from, to, scale, offset; }; // in clip coordinates, before the clip's own scale
// Splits one axis. The clip's scale is undone outside the grid.
std::vector<Part> split(double low, double high, double gridLow, double gridHigh, double scale) {
	const double before = gridLow - low, after = high - gridHigh, room = (high - low) * scale - before - after;
	if (before < 0 || after < 0 || gridLow >= gridHigh || !(scale > 0) || room <= 0) return {};
	const double middle = room / scale / (gridHigh - gridLow), start = low + before / scale;
	return {{low, gridLow, 1 / scale, low - low / scale},
		{gridLow, gridHigh, middle, start - gridLow * middle},
		{gridHigh, high, 1 / scale, high - high / scale}};
}
}

bool expandScalingGrids(Dictionary &dictionary, StaticFrame &frame, std::string &error) {
	error.clear();
	std::map<std::pair<uint16_t, uint16_t>, std::vector<uint16_t>> made; // shape and grid to its parts
	std::set<uint16_t> used;
	unsigned candidate = 1;
	std::vector<DrawCommand> commands;
	for (const auto &command : frame.commands) {
		const auto grid = command.grid ? dictionary.grids.find(command.grid) : dictionary.grids.end();
		const auto source = dictionary.shapes.find(command.object.character);
		if (command.kind != DrawCommand::ShapeDraw || grid == dictionary.grids.end() || source == dictionary.shapes.end()) {
			commands.push_back(command);
			continue;
		}
		const Matrix &local = command.gridShape;
		const auto &b = source->second.edgeBounds;
		const auto &g = grid->second;
		if (!rectangle(source->second) || local.b || local.c || local.a <= 0 || local.d <= 0) {
			frame.diagnostics.push_back("scaling grid on a shape that is not a rectangle: " + std::to_string(command.object.character));
			commands.push_back(command);
			continue;
		}
		const auto columns = split(b[0] * local.a + local.x, b[1] * local.a + local.x, g[0], g[1], command.gridScale[0]);
		const auto rows = split(b[2] * local.d + local.y, b[3] * local.d + local.y, g[2], g[3], command.gridScale[1]);
		if (columns.empty() || rows.empty()) { // no room for the corners
			commands.push_back(command);
			continue;
		}
		if (commands.size() > 100000) { error = "scaling grid draw budget"; return false; }
		auto &parts = made[{command.object.character, command.grid}];
		if (parts.empty()) {
			if (used.empty()) {
				for (const auto &item : dictionary.shapes) used.insert(item.first);
				for (const auto &item : dictionary.sprites) used.insert(item.first);
				for (const auto &item : dictionary.other) used.insert(item.first);
				for (const auto &item : dictionary.texts) used.insert(item.first);
			}
			const Shape original = source->second;
			for (const auto &row : rows) for (const auto &column : columns) {
				while (candidate <= 65535 && used.count(uint16_t(candidate))) ++candidate;
				if (candidate > 65535) { error = "scaling grid character budget"; return false; }
				Shape part = original;
				part.id = uint16_t(candidate++);
				const auto x = [&](double v) { return int32_t(std::lround((v - local.x) / local.a)); };
				const auto y = [&](double v) { return int32_t(std::lround((v - local.y) / local.d)); };
				const std::array<int32_t, 4> box{x(column.from), x(column.to), y(row.from), y(row.to)};
				for (auto &edge : part.edges) for (auto *p : {&edge.start, &edge.control, &edge.end})
					*p = {p->x == b[0] ? box[0] : box[1], p->y == b[2] ? box[2] : box[3]};
				part.bounds = part.edgeBounds = box;
				parts.push_back(part.id);
				used.insert(part.id);
				dictionary.shapes.emplace(part.id, std::move(part));
			}
		}
		size_t next = 0;
		for (const auto &row : rows) for (const auto &column : columns) {
			DrawCommand part = command;
			part.grid = 0;
			part.object.character = parts[next++];
			part.world = compose(command.gridClip, compose({column.scale, 0, 0, row.scale, column.offset, row.offset}, local));
			commands.push_back(std::move(part));
		}
	}
	frame.commands = std::move(commands);
	return true;
}
}
