// Script features the retail menu needs, checked with scripts assembled here.
#include "game/ui/Movie/MenuHost.h"
#include "game/ui/Movie/SettingsStore.h"
#include <fstream>
#include <chrono>
#include "game/ui/Movie/PauseSession.h"
#include "game/ui/Movie/ScalingGrid.h"
#include "game/ui/Movie/ComputerScreens.h"
#include "game/ui/Movie/SelectionBox.h"
#include "game/ui/Movie/Tutorial.h"
#include "movie_actions.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace icarus::movie;
using Lines = std::vector<std::string>;

static void check(bool valid, int line) {
	if (!valid) {
		std::cerr << "script check line " << line << '\n';
		std::exit(1);
	}
}
#define CHECK(x) check(bool(x), __LINE__)

struct Script : Actions {
	void trace() { op(0x26); }
	void trace(const std::string &text) { str(text); trace(); }
	void pop() { op(0x17); }
	// The arguments are on the stack, the last one first.
	void call(const std::string &function, int32_t count) { number(count); str(function); op(0x3d); }
	void method(const std::string &object, const std::string &name, int32_t count) { number(count); variable(object); str(name); op(0x52); }
	void word16(size_t value) { word(bytes, value); }
	// try, catch and finally. An empty part is absent.
	void guarded(const Script &body, const Script *handler, const Script *last) {
		std::vector<uint8_t> head{uint8_t((handler ? 1 : 0) | (last ? 2 : 0))};
		word(head, body.bytes.size());
		word(head, handler ? handler->bytes.size() : 0);
		word(head, last ? last->bytes.size() : 0);
		text(head, "e");
		record(0x8f, head);
		for (const auto *part : {&body, handler, last})
			if (part) bytes.insert(bytes.end(), part->bytes.begin(), part->bytes.end());
	}
};

static MovieFile movieOf(const Script &code) {
	MovieFile movie;
	movie.version = 8;
	movie.frameCount = 1;
	movie.bytes = code.bytes;
	movie.tags.push_back({12, 0, movie.bytes.size(), 0});
	return movie;
}
static StartupReport run(const Script &code) {
	StartupReport report;
	CHECK(runStartup(movieOf(code), report));
	return report;
}

static void values() {
	Script code;
	// A boxed false is still false.
	code.boolean(false); code.call("Object", 1); code.store(1);
	code.reg(1); code.call("Boolean", 1); code.trace();
	code.reg(1); code.trace();
	// The second value wins when either is not a number.
	code.number(3); code.undefined(); code.method("Math", "min", 2); code.trace();
	code.undefined(); code.number(3); code.method("Math", "max", 2); code.trace();
	code.number(3); code.number(5); code.method("Math", "min", 2); code.trace();
	code.number(3); code.number(5); code.method("Math", "max", 2); code.trace();
	CHECK(run(code).traces == Lines({"false", "false", "3", "NaN", "3", "5"}));
	Script lengths;
	lengths.str("A"); lengths.op(0x14); lengths.trace();
	lengths.str("\xC3\xA9"); lengths.op(0x14); lengths.trace();
	lengths.str("\xF0\x9F\x98\x80"); lengths.op(0x14); lengths.trace();
	CHECK(run(lengths).traces == Lines({"1", "1", "2"}));

	// Unknown functions, methods and classes give undefined and are named once.
	Script unknown;
	for (int i = 0; i < 2; ++i) { unknown.call("Nowhere", 0); unknown.trace(); }
	unknown.method("Math", "nothing", 0); unknown.trace();
	unknown.number(0); unknown.str("NoClass"); unknown.op(0x40); unknown.trace();
	const auto report = run(unknown);
	CHECK(report.traces == Lines(4, "undefined"));
	CHECK(report.missingCallables.size() == 3 && report.missingCallables[0] == "Nowhere");
}

static void errors() {
	Script body, handler, last, code;
	body.trace("try"); body.str("problem"); body.op(0x2a); body.trace("unreachable");
	handler.variable("e"); handler.trace();
	last.trace("finally");
	code.guarded(body, &handler, &last);
	code.trace("after");
	auto report = run(code);
	CHECK(report.traces == Lines({"try", "problem", "finally", "after"}) && !report.uncaughtErrors);

	// Through a function call, which the error leaves early.
	Script thrower, outer, whole;
	thrower.str("deep"); thrower.op(0x2a); thrower.trace("unreachable");
	whole.function("fail", {}, thrower);
	outer.call("fail", 0); outer.pop(); outer.trace("unreachable");
	whole.guarded(outer, &handler, nullptr);
	CHECK(run(whole).traces == Lines{"deep"});

	// Nobody catches this one. The rest of the movie goes on.
	Script uncaught, block;
	block.str("lost"); block.op(0x2a);
	uncaught.guarded(block, nullptr, &last);
	uncaught.trace("unreachable");
	report = run(uncaught);
	CHECK(report.traces == Lines{"finally"} && report.uncaughtErrors == 1);

	// Every damaged length must end in a report, not in a read outside the script.
	for (size_t at = 3; at < 10; ++at) for (int value : {1, 0x7f, 0xff}) {
		auto damaged = movieOf(code);
		damaged.bytes[at] = uint8_t(value);
		StartupReport ignored;
		runStartup(damaged, ignored);
	}
}

static Lines take(StartupReport &report, size_t &seen) {
	Lines result(report.traces.begin() + seen, report.traces.end());
	seen = report.traces.size();
	return result;
}

static void timers() {
	Script tick, code;
	tick.variable("what"); tick.trace();
	code.function("tick", {"what"}, tick);
	code.str("again"); code.number(100); code.variable("tick"); code.call("setInterval", 3); code.store(1);
	code.str("id"); code.reg(1); code.op(0x1d);
	code.str("once"); code.number(50); code.variable("tick"); code.call("setTimeout", 3); code.pop();
	code.str("never"); code.number(50); code.variable("tick"); code.call("setTimeout", 3); code.store(2);
	code.reg(2); code.call("clearTimeout", 1); code.pop();
	Script stop;
	stop.variable("id"); stop.call("clearInterval", 1); stop.pop();
	code.function("stop", {}, stop);

	MovieRuntime runtime;
	StartupReport report;
	std::string error;
	size_t seen = 0;
	CHECK(runtime.load(movieOf(code), error) && runtime.start(report));
	CHECK(runtime.advance(0.04, report) && take(report, seen).empty());
	CHECK(runtime.advance(0.02, report) && take(report, seen) == Lines{"once"});
	CHECK(runtime.advance(0.05, report) && take(report, seen) == Lines{"again"});
	CHECK(runtime.advance(0.1, report) && take(report, seen) == Lines{"again"});
	MovieValue result;
	CHECK(runtime.invokeMethod("_root.stop", {}, result, report));
	CHECK(runtime.advance(1, report) && take(report, seen).empty());
}

static void loader() {
	Script failed, code;
	failed.variable("code"); failed.trace();
	code.instance("Object", 1);
	code.function("failed", {"target", "code"}, failed);
	code.reg(1); code.str("onLoadError"); code.variable("failed"); code.op(0x4f);
	code.instance("MovieClipLoader", 2);
	code.reg(1); code.number(1); code.reg(2); code.str("addListener"); code.op(0x52); code.pop();
	for (int i = 0; i < 2; ++i) {
		code.variable("_root"); code.str("other.swf"); code.number(2); code.reg(2); code.str("loadClip"); code.op(0x52); code.pop();
	}
	MovieRuntime runtime;
	StartupReport report;
	std::string error;
	CHECK(runtime.load(movieOf(code), error) && runtime.start(report));
	CHECK(report.traces.empty()); // the listener hears of it later
	CHECK(runtime.advance(0.01, report));
	CHECK(report.traces == Lines({"URLNotFound", "URLNotFound"}) && report.missingMovies == Lines{"other.swf"});
}

// Pictures of the host by name
static void pictures() {
	Script told, code;
	told.variable("target"); told.op(0x45); told.trace();
	code.instance("Object", 1);
	code.function("told", {"target"}, told);
	for (const char *event : {"onLoadInit", "onLoadError"}) { code.reg(1); code.str(event); code.variable("told"); code.op(0x4f); }
	code.instance("MovieClipLoader", 2);
	code.reg(1); code.number(1); code.reg(2); code.str("addListener"); code.op(0x52); code.pop();
	for (int i = 0; i < 2; ++i) {
		const std::string name = i ? "gone" : "shown";
		code.number(1 + i); code.str(name); code.method("_root", "createEmptyMovieClip", 2); code.pop();
		code.variable(name); code.str(i ? "img://unknown" : "img://picture"); code.number(2); code.reg(2); code.str("loadClip"); code.op(0x52); code.pop();
	}
	Shape shape;
	shape.id = 900;
	shape.bounds = shape.edgeBounds = {0, 200, 0, 100};
	MovieRuntime runtime;
	StartupReport report;
	std::string error;
	CHECK(!runtime.addPicture("picture", 900, shape, error)); // nothing is loaded
	CHECK(runtime.load(movieOf(code), error));
	CHECK(runtime.addPicture("picture", 900, shape, error));
	CHECK(!runtime.addPicture("picture", 901, shape, error) && !runtime.addPicture("other", 900, shape, error) && !runtime.addPicture("", 902, shape, error));
	CHECK(runtime.start(report) && report.traces.empty());
	CHECK(!runtime.addPicture("late", 903, shape, error));
	CHECK(runtime.advance(0.01, report));
	Lines traces = report.traces;
	std::sort(traces.begin(), traces.end());
	CHECK(traces == Lines({"_level0.gone", "_level0.shown"}) && report.missingMovies == Lines{"img://unknown"});
}

// With its third argument, hitTest asks for what is drawn and not only for the box. Without it a corner counts
static void hitShapes() {
	Script probe, code;
	for (bool drawn : {true, false}) {
		probe.boolean(drawn); probe.variable("y"); probe.variable("x"); probe.method("shown", "hitTest", 3); probe.trace();
	}
	code.function("probe", {"x", "y"}, probe);
	code.instance("MovieClipLoader", 2);
	code.number(1); code.str("shown"); code.method("_root", "createEmptyMovieClip", 2); code.pop();
	code.variable("shown"); code.str("img://picture"); code.number(2); code.reg(2); code.str("loadClip"); code.op(0x52); code.pop();
	Shape triangle; // of 10 by 10 pixels, without the upper right half
	triangle.id = 900;
	triangle.bounds = triangle.edgeBounds = {0, 200, 0, 200};
	triangle.fills.push_back({});
	const Point corners[]{{0, 0}, {200, 200}, {0, 200}};
	for (int i = 0; i < 3; ++i) {
		Edge edge;
		edge.start = edge.control = corners[i];
		edge.end = corners[(i + 1) % 3];
		edge.fillRight = 1;
		triangle.edges.push_back(edge);
	}
	MovieRuntime runtime;
	StartupReport report;
	std::string error;
	size_t seen = 0;
	CHECK(runtime.load(movieOf(code), error) && runtime.addPicture("picture", 900, triangle, error));
	CHECK(runtime.start(report) && runtime.advance(0.01, report));
	take(report, seen);
	auto at = [&](double x, double y) {
		MovieValue ignored;
		CHECK(runtime.invokeMethod("_root.probe", {MovieValue(x), MovieValue(y)}, ignored, report));
		return take(report, seen);
	};
	CHECK(at(2, 8) == Lines({"true", "true"}));
	CHECK(at(8, 2) == Lines({"false", "true"}));
	CHECK(at(12, 8) == Lines({"false", "false"}));
}

static void passwords() {
	TypedPassword password;
	for (unsigned key : {unsigned('A'), unsigned('B'), 0x61u, unsigned('9')}) CHECK(password.press(key));
	CHECK(password.text == "ab19" && password.press(8) && password.text == "ab1");
	CHECK(!password.press(13) && !password.press(27) && !password.press(0x10) && password.text == "ab1");
	password.answered = true; // wrong, so the next key starts again
	CHECK(password.press('X') && password.text == "x" && password.press(8) && !password.press(8));
	for (int i = 0; i < 20; ++i) password.press('E');
	CHECK(password.text.size() == 15);
}

// Parameters of a component are set as it is placed. Other events are only reported.
static void parameters() {
	const auto movieWith = [](uint32_t event, size_t cut) {
		Script set, late;
		set.str("label"); set.str("Close"); set.op(0x1d);
		set.variable("label"); set.trace();
		std::vector<uint8_t> placed{0x82 | 0x20}, sprite;
		const auto dword = [&](size_t value) { Actions::word(placed, value & 0xffff); Actions::word(placed, value >> 16); };
		Actions::word(placed, 1); Actions::word(placed, 5);
		Actions::text(placed, "button");
		Actions::word(placed, 0); dword(event); dword(event); dword(set.bytes.size());
		placed.insert(placed.end(), set.bytes.begin(), set.bytes.end());
		dword(0);
		placed.resize(placed.size() - cut);
		Actions::word(sprite, 5); Actions::word(sprite, 1); Actions::word(sprite, 1 << 6); Actions::word(sprite, 0);
		late.variable("button"); late.member("label"); late.trace();
		MovieFile movie;
		movie.version = 8;
		movie.frameCount = 1;
		for (const auto &[tag, body] : {std::pair<uint16_t, std::vector<uint8_t>>{39, sprite}, {26, placed}, {12, late.bytes}}) {
			movie.tags.push_back({tag, movie.bytes.size(), body.size(), 0});
			movie.bytes.insert(movie.bytes.end(), body.begin(), body.end());
			if (tag == 39) { // what it contains
				movie.tags.push_back({1, movie.bytes.size() - 2, 0, 1});
				movie.tags.push_back({0, movie.bytes.size(), 0, 1});
			}
		}
		return movie;
	};
	std::string error;
	for (bool construct : {true, false}) {
		MovieRuntime runtime;
		StartupReport report;
		CHECK(runtime.load(movieWith(construct ? 0x40000 : 0x200, 0), error) && runtime.start(report));
		CHECK(report.traces == (construct ? Lines{"Close", "Close"} : Lines{"undefined"}));
	}
	for (size_t cut : {1, 4, 5, 12, 30}) {
		MovieRuntime runtime;
		CHECK(!runtime.load(movieWith(0x40000, cut), error));
	}
}

static void clips() {
	Script code;
	const auto create = [&](const char *name, int depth) {
		code.number(depth); code.str(name); code.method("_root", "createEmptyMovieClip", 2); code.pop();
	};
	create("low", 1); create("high", 2);
	// SetProperty: 0 is _x. Values that are not numbers change nothing.
	code.str("low"); code.number(0); code.number(12); code.op(0x23);
	code.str("low"); code.number(0); code.undefined(); code.op(0x23);
	code.variable("high"); code.str("_x"); code.real(std::numeric_limits<double>::quiet_NaN()); code.op(0x4f);
	code.variable("low"); code.op(0x45); code.trace();
	code.variable("high"); code.number(1); code.variable("low"); code.str("swapDepths"); code.op(0x52); code.pop();
	MovieRuntime runtime;
	StartupReport report;
	std::string error;
	CHECK(runtime.load(movieOf(code), error) && runtime.start(report));
	CHECK(report.traces == Lines{"_level0.low"});
	auto &scene = *runtime.scene();
	const auto *low = scene.get(scene.child(1, "low")), *high = scene.get(scene.child(1, "high"));
	CHECK(low && high && low->placement.matrix.x == 240 && high->placement.matrix.x == 0);
	CHECK(low->placement.depth > high->placement.depth);
	const auto depth = low->placement.depth;
	CHECK(scene.swapDepths(low->id, depth, error) && low->placement.depth == depth);
	CHECK(!scene.swapDepths(1, 5, error) && !scene.swapDepths(999, 5, error));
}

static Shape box(uint16_t id, int32_t width, int32_t height) {
	Shape shape;
	shape.id = id;
	shape.bounds = shape.edgeBounds = {0, width, 0, height};
	shape.fills.push_back({});
	const Point corners[]{{0, 0}, {width, 0}, {width, height}, {0, height}};
	for (int i = 0; i < 4; ++i) {
		Edge edge;
		edge.start = edge.control = corners[i];
		edge.end = corners[(i + 1) % 4];
		edge.fillRight = 1;
		shape.edges.push_back(edge);
	}
	return shape;
}

static void scalingGrids() {
	Dictionary dictionary;
	dictionary.shapes.emplace(uint16_t(1), box(1, 100, 100));
	dictionary.grids[2] = {20, 80, 30, 90};
	DrawCommand command{DrawCommand::ShapeDraw, {}, {}, {}};
	command.object.character = 1;
	command.grid = 2;
	command.gridScale = {3, 2};
	command.gridClip = command.world = {3, 0, 0, 2, 7, 0};
	StaticFrame frame;
	frame.commands.push_back(command);
	std::string error;
	CHECK(expandScalingGrids(dictionary, frame, error) && frame.commands.size() == 9 && frame.diagnostics.empty());
	// Corners keep their size, and the parts cover the box without gaps.
	const double x[]{7, 27, 287, 307}, y[]{0, 30, 190, 200};
	for (int i = 0; i < 9; ++i) {
		const auto &part = frame.commands[i];
		const auto &b = dictionary.shapes.at(part.object.character).edgeBounds;
		CHECK(std::abs(part.world.a * b[0] + part.world.x - x[i % 3]) < 1e-9);
		CHECK(std::abs(part.world.a * b[1] + part.world.x - x[i % 3 + 1]) < 1e-9);
		CHECK(std::abs(part.world.d * b[2] + part.world.y - y[i / 3]) < 1e-9);
		CHECK(std::abs(part.world.d * b[3] + part.world.y - y[i / 3 + 1]) < 1e-9);
	}
	// Too small for its corners: drawn as before. Not a rectangle: also reported.
	command.gridScale = {0.1, 1};
	frame.commands = {command};
	CHECK(expandScalingGrids(dictionary, frame, error) && frame.commands.size() == 1 && frame.diagnostics.empty());
	dictionary.shapes.at(1).edges[0].curved = true;
	command.gridScale = {3, 2};
	frame.commands = {command};
	CHECK(expandScalingGrids(dictionary, frame, error) && frame.commands.size() == 1 && frame.diagnostics.size() == 1);
}

static void settings() {
	MenuSettings settings;
	MovieValue value;
	std::string error;
	const auto get = [&](const char *name) { CHECK(settings.call(name, {}, value, error)); return value.number; };
	const auto set = [&](const char *name, double number) { return settings.call(name, {MovieValue(number)}, value, error); };
	CHECK(get("GetInvertYAxis") == 0 && value.type == MovieValue::Boolean);
	CHECK(set("SetInvertYAxis", 1) && get("GetInvertYAxis") == 1);
	CHECK(get("GetMusicVolume") == 128 && set("SetMusicVolume", 300) && get("GetMusicVolume") == 128);
	CHECK(set("SetMusicVolume", 40) && get("GetMusicVolume") == 40);
	CHECK(set("SetMusicVolume", std::nan("")) && get("GetMusicVolume") == 40);
	CHECK(get("GetFOV") == 0 && set("SetFOV", 3) && get("GetFOV") == 3 && set("SetFOV", 9) && get("GetFOV") == 5);
	CHECK(get("getDifficultyLevel") == 2 && set("setDifficultyLevel", 3) && get("getDifficultyLevel") == 3);
	CHECK(!set("setDifficultyLevel", 4) && !error.empty());
	error.clear();
	CHECK(!settings.call("GetNothing", {}, value, error) && error.empty());
	CHECK(!settings.call("SetFOV", {}, value, error) && !error.empty());
}

// The arguments of a call are an array. Listeners made by a proxy add to them.
static void argumentsAreAnArray() {
	Script joined, code;
	joined.str("extra"); joined.number(1); joined.variable("arguments"); joined.str("concat"); joined.op(0x52); joined.trace();
	joined.variable("arguments"); joined.member("length"); joined.trace();
	joined.variable("arguments"); joined.variable("Array"); joined.op(0x54); joined.trace();
	code.function("joined", {}, joined);
	code.str("b"); code.str("a"); code.call("joined", 2); code.pop();
	CHECK(run(code).traces == Lines({"a,b,extra", "2", "true"}));
}

static void host() {
	Script list, code;
	list.variable("arguments"); list.member("length"); list.trace();
	code.function("list", {}, list);
	// The list arrives while the request for it still runs.
	const auto external = [&] { code.variable("flash"); code.member("external"); code.member("ExternalInterface"); };
	code.variable("list"); code.variable("_root"); code.str("Config_setFOVValues"); code.number(3); external(); code.str("addCallback"); code.op(0x52); code.pop();
	code.str("Config_GetFOVValues"); code.number(1); external(); code.str("call"); code.op(0x52); code.trace();
	for (int i = 0; i < 2; ++i) { code.str("Config_Unheard"); code.number(1); external(); code.str("call"); code.op(0x52); code.trace(); }
	MovieRuntime runtime;
	MenuHost host;
	StartupReport report;
	std::string error;
	CHECK(runtime.load(movieOf(code), error) && host.bind(runtime, error) && runtime.start(report));
	CHECK(report.traces == Lines({"6", "6", "undefined", "undefined"}));
	CHECK(host.unsupported == std::set<std::string>{"Config_Unheard"});
}

static void sounds() {
	for(uint32_t base : {0u, 0x100u}) {
	// One section: the descriptor of movie 77 with its list of sounds at 0xa0.
	std::vector<char> drm;
	const auto word = [&](uint32_t value) { for (int i = 0; i < 4; ++i) drm.push_back(char(value >> (8 * i))); };
	const uint32_t relocations = 20 + 8 + 4, size = base + 0xac;
	for (uint32_t value : {21u, 0u, 0u, 0u, 0u, 0u, 1u, 0u}) word(value);
	for (uint32_t value : {size, 7u, relocations << 8, 5u, 0xffffffffu}) word(value);
	while (drm.size() % 16) drm.push_back(0);
	for (uint32_t value : {1u, 0u, 1u, 0u, 0u, base + 0xcu, base + 0xa0u, 7u << 25 | (base + 0x94u) / 4}) word(value);
	while (drm.size() % 16) drm.push_back(0);
	const size_t payload = drm.size();
	drm.resize(payload + size);
	const auto put = [&](size_t at, uint32_t value) { for (int i = 0; i < 4; ++i) drm[payload + base + at + i] = char(value >> (8 * i)); };
	put(8, 3); put(0x94, 77); put(0xa0, 11); put(0xa8, 33);
	std::vector<uint32_t> ids;
	std::string error;
	CHECK(readMenuSounds(drm.data(), drm.size(), 77, ids, error) && ids == std::vector<uint32_t>({11, 0, 33}));
	CHECK(!readMenuSounds(drm.data(), drm.size(), 78, ids, error) && ids.size() == 3);
	put(8, 4); // one more than there is room for
	CHECK(!readMenuSounds(drm.data(), drm.size(), 77, ids, error));
	put(8, 0xffffffff);
	CHECK(!readMenuSounds(drm.data(), drm.size(), 77, ids, error));
	put(8, 3);
	// Placed twice, as the subtitles are, with room for a second list
	const auto placedTwice = [&](uint32_t last) {
		std::vector<char> two;
		const auto add = [&](uint32_t value) { for (int i = 0; i < 4; ++i) two.push_back(char(value >> (8 * i))); };
		const uint32_t half = base + 0xac, whole = half * 2, relocs = 20 + 2 * 8 + 2 * 4;
		for (uint32_t value : {21u, 0u, 0u, 0u, 0u, 0u, 1u, 0u}) add(value);
		for (uint32_t value : {whole, 7u, relocs << 8, 5u, 0xffffffffu}) add(value);
		while (two.size() % 16) two.push_back(0);
		for (uint32_t value : {2u, 0u, 2u, 0u, 0u, base + 0xcu, base + 0xa0u, half + base + 0xcu, half + base + 0xa0u,
			7u << 25 | (base + 0x94u) / 4, 7u << 25 | (half + base + 0x94u) / 4}) add(value);
		while (two.size() % 16) two.push_back(0);
		const size_t start = two.size();
		two.resize(start + whole);
		for (uint32_t at : {0u, half})
			for (auto [field, value] : {std::pair{8u, 3u}, {0x94u, 77u}, {0xa0u, 11u}, {0xa8u, at ? last : 33u}})
				for (int i = 0; i < 4; ++i) two[start + at + base + field + i] = char(value >> (8 * i));
		return two;
	};
	const auto same = placedTwice(33), different = placedTwice(34);
	CHECK(readMenuSounds(same.data(), same.size(), 77, ids, error) && ids == std::vector<uint32_t>({11, 0, 33}));
	CHECK(!readMenuSounds(different.data(), different.size(), 77, ids, error) && error == "ambiguous movie descriptor");
	for (size_t length = 0; length < drm.size(); ++length)
		CHECK(!readMenuSounds(std::vector<char>(drm.begin(), drm.begin() + length).data(), length, 77, ids, error));
}
}

static void pauseConfirmation() {
    Script load,code,released,clicked;clicked.trace("popup clicked");code.function("clicked",{},clicked);released.trace("under clicked");code.function("released",{},released);
    load.variable("id");load.trace();load.variable("params");load.member("actionIdOnConfirm");load.trace();
    load.number(2);load.str("dialog");load.method("this","createEmptyMovieClip",2);load.store(2);
    load.reg(2);load.str("doHitTestClick");load.variable("clicked");load.op(0x4f);
    load.number(1);load.str("popup_mc");load.number(2);load.reg(2);load.str("createEmptyMovieClip");load.op(0x52);load.pop();
    code.function("load",{"id","params"},load);
    code.number(1);code.str("mainPauseMenu_mc");code.method("_root","createEmptyMovieClip",2);code.store(1);
    code.reg(1);code.str("loadWindowId");code.variable("load");code.op(0x4f);
    code.number(1);code.str("underlying");code.number(2);code.reg(1);code.str("createEmptyMovieClip");code.op(0x52);code.store(3);
    code.reg(3);code.str("onRelease");code.variable("released");code.op(0x4f);
    MovieFile movie=movieOf(code);movie.bounds={0,25600,0,14400};
    MovieRuntime runtime;StartupReport report;std::string error;CHECK(runtime.load(movie,error)&&runtime.start(report));
    auto* scene=runtime.scene();size_t menu=scene->child(scene->root(),"mainPauseMenu_mc"),under=scene->child(menu,"underlying");
    CHECK(scene->setMatrix(menu,Matrix{2,0,0,1,200,0},error));
    PauseSession pause(runtime,movie);
    CHECK(!pause.request("Unrelated")&&!pause.showing());
    MovieInput accept;accept.kind=MovieInput::KeyDown;accept.code=13;CHECK(pause.allowInput(accept));
    CHECK(pause.request("PauseMenu_ExitGame")&&pause.takeConfirmed()==PauseSession::Action::None);
    CHECK(pause.pump(report)&&pause.showing()&&report.traces==Lines({"10","0"}));
    CHECK(!pause.allowInput(accept));accept.kind=MovieInput::KeyUp;CHECK(pause.allowInput(accept));accept.kind=MovieInput::KeyDown;CHECK(pause.allowInput(accept));pause.releaseInput();
    size_t dialog=scene->child(menu,"dialog");CHECK(dialog&&std::abs(scene->get(dialog)->placement.matrix.x-6300)<1e-8);
    CHECK(std::abs(scene->get(under)->placement.color.multiply[3]-.15)<1e-8);
    MovieInput pointer;pointer.kind=MovieInput::MouseDown;pointer.x=10;pointer.y=0;
    CHECK(runtime.input(pointer,report));pointer.kind=MovieInput::MouseUp;CHECK(runtime.input(pointer,report));
    CHECK(report.traces==Lines({"10","0"})); // the covered button receives neither press nor release

    pointer.kind=MovieInput::MouseDown;CHECK(pause.pointer(pointer,report));CHECK(report.traces.back()=="popup clicked");
    // Cancel by removing the window, as its authored outro does. No exit is delivered.
    CHECK(scene->remove(dialog,error)&&pause.pump(report)&&!pause.showing());
    CHECK(pause.takeConfirmed()==PauseSession::Action::None&&scene->get(under)->placement.color.multiply[3]==1);
    pointer.kind=MovieInput::MouseDown;CHECK(runtime.input(pointer,report));pointer.kind=MovieInput::MouseUp;CHECK(runtime.input(pointer,report));
    CHECK(report.traces==Lines({"10","0","popup clicked","under clicked"}));

    CHECK(pause.request("PauseMenu_ExitToMainMenu")&&pause.pump(report)&&pause.showing());
    CHECK(report.traces==Lines({"10","0","popup clicked","under clicked","10","1"}));
    CHECK(pause.request("PauseMenu_ExitGame")&&pause.takeConfirmed()==PauseSession::Action::None);
    CHECK(pause.request("PauseMenu_ExitToMainMenu")&&pause.takeConfirmed()==PauseSession::Action::ReturnToTitle);
    CHECK(pause.request("PauseMenu_ExitToMainMenu")&&pause.takeConfirmed()==PauseSession::Action::None);
}

static void persistence(){
    const auto directory=std::filesystem::temp_directory_path()/("icarus-settings-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(directory);const auto file=directory/"profile.cfg";
    auto set=[](MenuSettings& model,const char* key,double number){MovieValue result;std::string error;CHECK(model.call(key,{MovieValue(number)},result,error)&&error.empty());};
    SettingsStore first;CHECK(first.load(file)&&!std::filesystem::exists(file));
    MenuHost title,pause;title.sharedSettings=pause.sharedSettings=&first.values;MovieValue sharedResult;std::string sharedError;
    CHECK(title.external("Config_SetFOV",{MovieValue(3.)},sharedResult,sharedError));
    CHECK(pause.external("Config_GetFOV",{},sharedResult,sharedError)&&sharedResult.number==3);
    CHECK(pause.external("Config_SetFOV",{MovieValue(0.)},sharedResult,sharedError));
    CHECK(std::abs(first.values.mouseGain(false)-1)<1e-6);
    set(first.values,"SetFOV",3);set(first.values,"SetMusicVolume",32);set(first.values,"SetSubtitle",0);set(first.values,"SetInvertYAxis",1);
    CHECK(first.values.value("FOV")==90&&first.values.mouseGain(true)==-1);
    CHECK(std::abs(first.values.verticalFov(16.f/9)-2*std::atan(9./16))<1e-6);
    first.tick(.4);CHECK(!std::filesystem::exists(file));first.tick(.4);CHECK(std::filesystem::exists(file));
    SettingsStore second;CHECK(second.load(file));CHECK(second.values.encode()==first.values.encode());
    std::ofstream(directory/"profile.cfg.tmp.interrupted")<<"partial";
    CHECK(second.load(file)&&second.values.value("MusicVolume")==32);
    auto before=second.values.encode();std::string error;
    for(auto invalid:{"", "icarus-settings 2\n", "icarus-settings 1\nFOV=nan\n", "icarus-settings 1\nFOV=101\n", "icarus-settings 1\nFOV=75\nFOV=80\n", "icarus-settings 1\nSubtitle=2\n", "icarus-settings 1\nUnknown=3\n"}){
        CHECK(!second.values.decode(invalid,error)&&!error.empty()&&second.values.encode()==before);
    }
    {std::ofstream broken(file,std::ios::trunc);broken<<"damaged";}
    SettingsStore recovered;CHECK(!recovered.load(file));set(recovered.values,"SetSFXVolume",64);CHECK(recovered.flush());
    std::ifstream backup(directory/"profile.cfg.invalid");std::string bytes;backup>>bytes;CHECK(bytes=="damaged");backup.close();
    SettingsStore reread;CHECK(reread.load(file)&&reread.values.value("SFXVolume")==64);
    {std::ofstream obstruction(directory/"obstruction");obstruction<<"keep";}
    SettingsStore blocked;blocked.load(directory/"obstruction"/"profile.cfg");set(blocked.values,"SetMusicVolume",0);CHECK(!blocked.flush());
    CHECK(std::filesystem::file_size(directory/"obstruction")==4);
    // Every removed path is inside the unique test directory created above.
    std::filesystem::remove_all(directory);
}

static void keyNames() {
	MenuHost host;
	host.globalStrings = {{"JUMP", "to jump"}};
	host.menuStrings = {{"SKIP_IT", "Skip"}, {"JUMP", "not this"}};
	CHECK(host.textWithKeys("#V:9 $SKIP_IT") == "[9] Skip");
	host.keyName = [](const std::string &code, bool isAction) { return isAction ? code == "Jump" ? "Space" : std::string() : "Tab"; };
	CHECK(host.textWithKeys("#V:9 $SKIP_IT, $JUMP") == "[Tab] Skip, to jump");
	CHECK(host.textWithKeys("#A:Jump#A:Fly") == "[Space][Fly]");
	CHECK(host.textWithKeys("$NOWHERE #1 $") == "$NOWHERE #1 $" && host.textWithKeys("").empty());
}

// A stand-in for the movie of tutorials
static void tutorials() {
	const auto request = [](Script &code, const std::string &name) {
		code.str(name); code.number(1); code.variable("flash"); code.member("external"); code.member("ExternalInterface"); code.str("call"); code.op(0x52); code.pop();
	};
	Script code, add, ready, start, status, subtitle, cue, close;
	add.variable("title"); add.variable("file"); add.op(0x47); add.trace();
	request(ready, "Tutorials_OnPromptReady");
	status.variable("info"); status.member("code"); status.trace();
	start.instance("NetStream", 1);
	start.str("video"); start.reg(1); start.op(0x1d);
	start.reg(1); start.str("onStatus"); start.function("", {"info"}, status); start.op(0x4f);
	start.str("file"); start.method("video", "play", 1); start.pop();
	subtitle.variable("text"); subtitle.trace();
	for (const char *name : {"action", "other", "console", "pc"}) cue.variable(name);
	for (int i = 0; i < 3; ++i) cue.op(0x47);
	cue.trace();
	close.method("video", "close", 0); close.pop();
	request(close, "Tutorials_Close");
	code.instance("Object", 1);
	const auto method = [&](const char *name, std::initializer_list<std::string> params, const Script &body) {
		code.reg(1); code.str(name); code.function("", params, body); code.op(0x4f);
	};
	method("AddTutorial", {"file", "title"}, add);
	method("IScaleformInterface_onControllerReady", {}, ready);
	method("StartTutorial", {}, start);
	method("setSubtitleText", {"text"}, subtitle);
	method("onCuePoint", {"action", "other", "console", "pc"}, cue);
	method("Close", {}, close);
	code.str("Main"); code.reg(1); code.op(0x1d);

	enum Way { ToTheEnd, Skipped, Missing };
	for (Way way : {ToTheEnd, Skipped, Missing}) {
		MovieRuntime runtime;
		StartupReport report;
		std::string error, calls;
		size_t seen = 0;
		Tutorial tutorial(runtime, {"title", "file", {{1, "add", "#A:Jump", "#V:9"}, {1, "add", "#A:Jump", ""}, {2, "tap", "1", ""}}, {{0.5, 1, "one"}, {1, 3, "two"}}},
			{[&] { calls += "play "; return way != Missing; }, [&] { calls += "stop "; }});
		const auto traces = [&] {
			CHECK(runtime.advance(1. / 30, report));
			return take(report, seen);
		};
		CHECK(runtime.load(movieOf(code), error));
		runtime.setHost([&](const std::string &name, const std::vector<MovieValue> &args, MovieValue &result, std::string &) { return tutorial.service(name, args, result); });
		CHECK(runtime.start(report));
		CHECK(tutorial.watch(error) && tutorial.state() == Tutorial::Prompt); // not there yet
		CHECK(tutorial.open(error) && tutorial.skip(error) && tutorial.update(false, false, 0, error));
		CHECK(traces() == Lines{"titlefile"} && calls.empty());
		CHECK(tutorial.watch(error) && tutorial.state() == Tutorial::Watching && calls == "play ");
		if (way == Skipped) CHECK(tutorial.skip(error));
		CHECK(tutorial.update(false, false, 0, error)); // no picture yet
		if (way == Missing) {
			CHECK(traces() == Lines{"NetStream.Play.StreamNotFound"} && tutorial.state() == Tutorial::Closed && calls == "play ");
			continue;
		}
		CHECK(traces().empty() && tutorial.state() == Tutorial::Watching);
		CHECK(tutorial.update(true, false, 0, error) && traces() == Lines{"NetStream.Play.Start"});
		if (way == Skipped) {
			CHECK(tutorial.state() == Tutorial::Closed && calls == "play stop ");
			continue;
		}
		CHECK(tutorial.update(true, false, 0.6, error) && traces() == Lines{"one"});
		CHECK(tutorial.update(true, false, 0.7, error) && traces().empty());
		CHECK(tutorial.update(true, false, 1.2, error) && traces() == Lines({"", "two", "add#A:Jump#V:9"}));
		CHECK(tutorial.update(true, false, 2.5, error) && traces() == Lines{"tap1"});
		CHECK(tutorial.update(false, true, 3.5, error) && traces() == Lines({"", "NetStream.Play.Stop"}));
		CHECK(tutorial.update(false, true, 3.6, error) && traces().empty() && calls == "play ");
		MovieValue ignored;
		CHECK(runtime.invokeMethod("_root.Main.Close", {}, ignored, report) && tutorial.state() == Tutorial::Closed && calls == "play stop ");
		// What belongs to a closed stream is for nobody
		CHECK(runtime.streamEvent("onStatus", {ignored}, report) && traces().empty());
	}
}

// A stand-in for the movie of the selection box. It has nothing on its stage, only parts to attach
struct Bits {
	std::vector<uint8_t> bytes;
	size_t bit = 0;
	void bits(uint32_t value, unsigned n) {
		for (unsigned i = n; i; --i, ++bit) {
			if (bit % 8 == 0) bytes.push_back(0);
			bytes.back() |= ((value >> (i - 1)) & 1) << (7 - bit % 8);
		}
	}
	void align() { bit = bytes.size() * 8; }
};

static void selectionBox() {
	struct Part { uint16_t character; const char *name; int x, y; int scale; };
	const auto movieWith = [](const std::string &without) {
		MovieFile movie;
		movie.version = 8;
		movie.frameCount = 1;
		const auto add = [&](uint16_t code, const std::vector<uint8_t> &body, unsigned depth = 0) {
			movie.tags.push_back({code, movie.bytes.size(), body.size(), depth});
			movie.bytes.insert(movie.bytes.end(), body.begin(), body.end());
		};
		Bits square; // character 1, 5 pixels wide and high
		square.bytes = {1, 0}; square.align();
		square.bits(8, 5); for (uint32_t side : {0, 100, 0, 100}) square.bits(side, 8);
		square.align(); square.bytes.insert(square.bytes.end(), {1, 0, 255, 0, 0, 0}); square.align();
		square.bits(1, 4); square.bits(0, 4); square.bits(0, 1); square.bits(4, 5); square.bits(1, 1);
		for (auto delta : {std::pair<int, int>{100, 0}, {0, 100}, {-100, 0}, {0, -100}}) {
			square.bits(1, 1); square.bits(1, 1); square.bits(6, 4); square.bits(1, 1);
			square.bits(uint32_t(delta.first), 8); square.bits(uint32_t(delta.second), 8);
		}
		square.bits(0, 6);
		add(2, square.bytes);
		const auto sprite = [&](uint16_t id, const std::vector<Part> &parts, const Script &code) {
			std::vector<uint8_t> head;
			Actions::word(head, id); Actions::word(head, 1);
			add(39, head);
			uint16_t depth = 0;
			for (const auto &part : parts) {
				if (*part.name && without == part.name) continue;
				std::vector<uint8_t> body{uint8_t(*part.name ? 0x26 : 6)};
				Actions::word(body, ++depth); Actions::word(body, part.character);
				Bits matrix;
				matrix.bits(1, 1); matrix.bits(24, 5); matrix.bits(uint32_t(part.scale) << 16, 24); matrix.bits(1 << 16, 24);
				matrix.bits(0, 1); matrix.bits(16, 5); matrix.bits(uint32_t(part.x * 20), 16); matrix.bits(uint32_t(part.y * 20), 16);
				body.insert(body.end(), matrix.bytes.begin(), matrix.bytes.end());
				if (*part.name) Actions::text(body, part.name);
				add(26, body, 1);
			}
			if (!code.bytes.empty()) add(12, code.bytes, 1);
			add(1, {}, 1); add(0, {}, 1);
		};
		Script label, body, none; // the class of labels is a package of the movie
		body.variable("text"); body.trace();
		label.variable("this"); label.str("SetLocalizedText"); label.function("", {"text"}, body); label.op(0x4f);
		sprite(2, {{1, "", 0, 0, 1}}, none);
		sprite(3, {{1, "", 0, 0, 1}}, label);
		sprite(4, {{2, "text_txt", 0, 0, 1}}, none);
		sprite(5, {{2, "background_mc", 22, -152, 1}, {2, "outline_mc", 22, -152, 1}, {2, "animation1_mc", 0, 0, 1}, {3, "title_mc", 47, -144, 40}, {2, "techno_mc", 0, 0, 1}}, none);
		sprite(6, {{2, "icon_mc", 0, 0, 2}, {3, "status_text_mc", 12, 40, 1}, {4, "button_text_mc", 50, 13, 1}, {2, "button_mc", 15, 8, 1}, {2, "progress_bar_mc", 6, 67, 1}}, none);
		std::vector<uint8_t> exports;
		Actions::word(exports, 2);
		Actions::word(exports, 5); Actions::text(exports, "Dialog");
		Actions::word(exports, 6); Actions::text(exports, "Action");
		add(56, exports);
		Script tell, code;
		tell.variable("_root"); tell.member("Dialog_mc"); tell.member("Action0_mc"); tell.member("button_text_mc"); tell.member("text_txt"); tell.member("htmlText"); tell.trace();
		code.variable("this"); code.str("tell"); code.function("", {}, tell); code.op(0x4f);
		add(12, code.bytes);
		return movie;
	};
	std::string error;
	{
		MovieRuntime runtime;
		StartupReport report;
		SelectionBox box(runtime, report);
		size_t seen = 0;
		double value = 0;
		const auto at = [&](const char *path) {
			CHECK(runtime.getNumber(std::string("_root.Dialog_mc") + path, value, error));
			return std::round(value * 100) / 100;
		};
		const auto line = [&] {
			MovieValue ignored;
			CHECK(runtime.invokeMethod("_root.tell", {}, ignored, report));
			return take(report, seen);
		};
		CHECK(runtime.load(movieWith(""), error));
		CHECK(!box.show("Door", "E", "Use", 0.5, 0.5, error) && !runtime.getNumber("_root._x", value, error)); // not yet
		CHECK(runtime.start(report) && box.open(error));
		CHECK(take(report, seen) == Lines{""});
		const auto &scene = *runtime.scene();
		const auto shown = [&](const char *path) { return scene.get(scene.find(path))->placement.visible; };
		CHECK(!shown("_root.Dialog_mc") && !shown("_root.Dialog_mc.Action0_mc.icon_mc") && !shown("_root.Dialog_mc.Action0_mc.button_mc"));
		CHECK(box.show("Door", "E", "Use", 0.5, 0.5, error) && shown("_root.Dialog_mc"));
		CHECK(line() == Lines({"Door", "<font color=\"#CC841B\"><b>E</b></font> Use"}));
		CHECK(at("._xscale") == 85 && at(".Action0_mc._x") == 47 && at(".Action0_mc._y") == -121);
		CHECK(at(".Action0_mc.button_text_mc._x") == 5); // where the key would be, without the icon
		CHECK(at(".background_mc._width") == 252 && at(".background_mc._height") == 111 && at(".outline_mc._width") == 252);
		CHECK(at(".techno_mc._x") == 278 && at(".animation1_mc._x") == 2 && at(".animation1_mc._y") == -21);
		CHECK(at("._x") == 640 && at("._y") == 381);
		// It stays in the picture, and only what changes is sent
		CHECK(box.show("Door", "E", "Use", 1.5, -1, error) && at("._x") == 900 && at("._y") == 301);
		CHECK(box.show("Door", "E", "Use", -1, 2, error) && at("._x") == 0 && at("._y") == 621);
		CHECK(line() == Lines{"<font color=\"#CC841B\"><b>E</b></font> Use"});
		CHECK(box.show("", "", "<Look> & \"see\"", 0.5, 0.5, error) && line() == Lines({"", "&lt;Look&gt; &amp; \"see\""}));
		CHECK(!box.show("Door", "E", "Use", std::numeric_limits<double>::quiet_NaN(), 0.5, error));
		CHECK(!runtime.getNumber("_root.Dialog_mc.nothing", value, error) && !runtime.getNumber("_root.nobody._x", value, error));
		CHECK(!runtime.attachClip("_root", "Nothing", "other", 2, error) && !runtime.attachClip("_root.nobody", "Dialog", "other", 2, error));
	}
	for (const char *without : {"title_mc", "icon_mc", "status_text_mc", "button_mc", "progress_bar_mc", "background_mc"}) {
		MovieRuntime runtime;
		StartupReport report;
		SelectionBox box(runtime, report);
		CHECK(runtime.load(movieWith(without), error) && runtime.start(report));
		error.clear();
		CHECK((!box.open(error) || !box.show("Door", "E", "Use", 0.5, 0.5, error)) && !error.empty());
	}
}

int main() {
    persistence();
	pauseConfirmation();
	values();
	errors();
	timers();
	loader();
	argumentsAreAnArray();
	pictures();
	hitShapes();
	passwords();
	parameters();
	clips();
	scalingGrids();
	settings();
	host();
	sounds();
	keyNames();
	tutorials();
	selectionBox();
	std::cout << "movie script checks passed\n";
}
