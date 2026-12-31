#include <algorithm>
#include "Barks.h"

namespace {

using Node = BarkTable::Node;

bool isOver(const std::unordered_map<uint32_t, float>& times, uint32_t key, float interval, float now) {
	const auto it = times.find(key);
	return it == times.end() || !(now - it->second < interval);
}

}

struct BarkChooser::Search {
	const BarkTable& table;
	const BarkChooser::Speaker& speaker;
	const BarkChooser::Fits& fits;
	std::vector<uint32_t> found;

	bool Usable(const Node& node) const {
		if ((node.type != Node::List && node.type != Node::Single) || !node.numSounds || !table.sounds[node.firstSound])
			return false;
		for (uint32_t i = 0; i < node.numConditions; i++)
			if (!fits(table.conditions[node.firstCondition + i]))
				return false;
		return true;
	}

	void Visit(uint32_t index) { // the table has no circles
		const Node& node = table.nodes[index];
		if (node.type != Node::Group) {
			if (found.size() < 64 && Usable(node))
				found.push_back(index);
			return;
		}
		if ((node.voice != -1 && speaker.voice != -1 && node.voice != speaker.voice) ||
			(node.city != -1 && speaker.city != -1 && node.city != speaker.city))
			return;
		for (uint32_t i = 0; i < node.numChildren; i++)
			Visit(node.firstChild + i);
	}
};

// Whether the list that was begun continues. At its end it repeats the last sound until the line may be
// used again, then there is a new choice. 0x68FAA0
bool BarkChooser::GoesOn(const Search& search, const BarkHistory& history, float now) const {
	const BarkTable& table = search.table;
	if (lastNode >= table.nodes.size() || table.nodes[lastNode].type != Node::List || !table.nodes[lastNode].numSounds)
		return false;
	const Node& node = table.nodes[lastNode];
	const uint32_t *sounds = table.sounds.data() + node.firstSound;
	uint32_t last = node.numSounds - 1;
	while (last && !sounds[last])
		last--;
	return lastSound < last ? search.Usable(node) : !isOver(history.lines, sounds[0], node.interval, now);
}

uint32_t BarkChooser::Choose(const BarkTable& table, uint32_t event, const Speaker& speaker, BarkHistory& history, float now,
	const Fits& fits, const Random& random, const BarkTable::Bark *&bark)
{
	const auto it = std::find_if(table.barks.begin(), table.barks.end(), [=](auto& b) { return b.event == event; });
	if (it == table.barks.end() || (speaker.speaking && it->priority >= speaker.speaking->priority) ||
		!isOver(events, event, it->interval, now) || !isOver(history.events, event, it->commonInterval, now) ||
		int32_t(1 + random(100)) > it->chance)
		return 0;

	Search search {table, speaker, fits, {}};
	uint32_t chosen, sound = 0;
	if (lastEvent == event && GoesOn(search, history, now)) { // 0x690370
		chosen = lastNode;
		sound = lastSound + 1;
	} else {
		search.Visit(it->node);
		if (search.found.empty())
			return 0;
		uint32_t sum = 0;
		auto weigh = [&](uint32_t index) -> uint32_t {
			const Node& node = table.nodes[index];
			return isOver(history.lines, table.sounds[node.firstSound], node.interval, now) ? std::max<int32_t>(node.weight, 0) : 0;
		};
		for (uint32_t index : search.found)
			sum += weigh(index);
		if (sum) {
			uint32_t left = random(sum);
			chosen = search.found.back();
			for (uint32_t index : search.found) {
				const uint32_t weight = weigh(index);
				if (left < weight) {
					chosen = index;
					break;
				}
				left -= weight;
			}
		} else { // all were heard lately, so the one that is the longest ago
			auto when = [&](uint32_t index) {
				const auto time = history.lines.find(table.sounds[table.nodes[index].firstSound]);
				return time == history.lines.end() ? -1.f : time->second;
			};
			chosen = *std::min_element(search.found.begin(), search.found.end(), [&](uint32_t a, uint32_t b) { return when(a) < when(b); });
		}
	}

	const Node& node = table.nodes[chosen];
	const uint32_t *sounds = table.sounds.data() + node.firstSound;
	sound = std::min(sound, node.numSounds - 1); // it stays at the last one
	while (sound && !sounds[sound])
		sound--;
	lastEvent = event;
	lastNode = chosen;
	lastSound = sound;
	events[event] = history.events[event] = now;
	if (!sound) // 0x690130
		history.lines[sounds[0]] = now;
	bark = &*it;
	return sounds[sound];
}
