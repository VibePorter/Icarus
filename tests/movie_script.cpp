// Script features the retail menu needs, checked with scripts assembled here.
#include "game/ui/Movie/MenuHost.h"
#include "game/ui/Movie/ScalingGrid.h"
#include "movie_actions.h"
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
	// One section: the descriptor of movie 77 with its list of sounds at 0xa0.
	std::vector<char> drm;
	const auto word = [&](uint32_t value) { for (int i = 0; i < 4; ++i) drm.push_back(char(value >> (8 * i))); };
	const uint32_t relocations = 20 + 8 + 4, size = 0xac;
	for (uint32_t value : {21u, 0u, 0u, 0u, 0u, 0u, 1u, 0u}) word(value);
	for (uint32_t value : {size, 7u, relocations << 8, 5u, 0xffffffffu}) word(value);
	while (drm.size() % 16) drm.push_back(0);
	for (uint32_t value : {1u, 0u, 1u, 0u, 0u, 0xcu, 0xa0u, 7u << 25 | 0x94u / 4}) word(value);
	while (drm.size() % 16) drm.push_back(0);
	const size_t payload = drm.size();
	drm.resize(payload + size);
	const auto put = [&](size_t at, uint32_t value) { for (int i = 0; i < 4; ++i) drm[payload + at + i] = char(value >> (8 * i)); };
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
	for (size_t length = 0; length < drm.size(); ++length)
		CHECK(!readMenuSounds(std::vector<char>(drm.begin(), drm.begin() + length).data(), length, 77, ids, error));
}

int main() {
	values();
	errors();
	timers();
	loader();
	clips();
	scalingGrids();
	settings();
	host();
	sounds();
	std::cout << "movie script checks passed\n";
}
