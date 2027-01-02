// Plays the retail main menu without the engine, with scripted input.
#include "game/ui/Movie/Player.h"
#include "game/ui/Movie/SettingsStore.h"
#include "game/ui/Movie/PauseSession.h"
#include "game/ui/Movie/SelectionBox.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
extern "C" {
#include "miniz/miniz.h"
}
using namespace icarus::movie;

static std::vector<char> file(const char *name) {
	std::ifstream stream(name, std::ios::binary | std::ios::ate);
	const auto size = stream.tellg();
	if (!stream || size < 0 || size > 256 * 1024 * 1024) return {};
	std::vector<char> bytes(static_cast<size_t>(size));
	stream.seekg(0);
	if (!stream.read(bytes.data(), bytes.size())) return {};
	return bytes;
}

static bool point(const std::string &text, MovieInput &input) {
	const auto comma = text.find(',');
	if (comma == std::string::npos) return false;
	input.x = std::stod(text.substr(0, comma));
	input.y = std::stod(text.substr(comma + 1));
	return true;
}

static void tree(MoviePlayer &player, size_t id, unsigned indent) {
	const auto *node = player.runtime.scene()->get(id);
	if (!node || indent > 32) return;
	const auto &p = node->placement;
	std::cout << std::string(indent * 2, ' ') << (p.name.empty() ? "-" : p.name) << " #" << p.character << " depth " << p.depth
		<< " at " << p.matrix.x / 20 << ',' << p.matrix.y / 20 << " scale " << p.matrix.a << ',' << p.matrix.d
		<< " alpha " << p.color.multiply[3] << (p.visible ? "" : " hidden");
	if (node->sprite) std::cout << " frame " << node->currentFrame << '/' << node->totalFrames;
	std::array<double, 4> box{};
	std::string error;
	static Dictionary shapes;
	if (shapes.shapes.empty()) buildDictionary(player.file(), shapes, error);
	if (player.runtime.scene()->bounds(shapes, id, box, error)) std::cout << " covers " << box[0] / 20 << ".." << box[1] / 20;
	const auto styles = player.runtime.textStyles();
	const auto style = styles.find(id);
	if (node->textField && style != styles.end()) {
		const auto &field = style->second;
		std::cout << " text '" << node->text << "' box " << field.bounds[0] / 20. << ".." << field.bounds[1] / 20. << " x "
			<< field.bounds[2] / 20. << ".." << field.bounds[3] / 20. << " align " << unsigned(field.align) << " flags " << std::hex << field.flags << std::dec;
	}
	std::cout << '\n';
	for (const auto &child : node->children) tree(player, child.second, indent + 1);
}

int main(int argc, char **argv) {
	if (argc < 5) {
		std::cerr << "Usage: movie_menu raw-outershell.drm raw-globaldatabase.drm locals.bin output.png [option value ...]\n"
			"  --settings path  load and save an explicit diagnostic preferences file\n"
			"  --movie id       select a movie from the supplied UI DRM before loading\n"
			"  --key code       press and release a virtual key, then play 30 frames\n"
			"  --click x,y      move there and click, then play 30 frames\n"
			"  --move x,y       move the pointer, then play 5 frames\n"
			"  --wheel steps    turn the wheel, then play 5 frames\n"
			"  --wait frames    play so many frames\n"
			"  --shot file.png  save the picture at this point\n"
			"  --tree path      print the clips below a path, such as _root\n"
            "  --catalog text   print localization keys containing text, or matching values\n"
			"  --use name|key|action|right|top  fill the box of movie 87501, right and top from 0 to 1\n"
			"  --ebook title|body  open the supplied iReader movie with synthetic text\n";
		return 2;
	}
	MoviePlayer player;
	std::string error;
	auto fail = [&](const std::string &what) { std::cerr << what << " at byte " << player.report.offset << " opcode " << unsigned(player.report.opcode) << ": " << error << '\n'; return 1; };
	const auto outer = file(argv[1]), database = file(argv[2]), locals = file(argv[3]);
	const auto began = std::chrono::steady_clock::now();
	SettingsStore settingsStore;bool persist=false;
    for(int i=5;i+1<argc;i+=2)if(std::string(argv[i])=="--settings"){persist=true;if(!settingsStore.load(argv[i+1])){error=settingsStore.error;return fail("settings load");}}
	uint32_t movieId=87220;for(int i=5;i+1<argc;i+=2)if(std::string(argv[i])=="--movie")movieId=uint32_t(std::stoul(argv[i+1]));
	if (!player.load(outer, database, locals, error,movieId)) return fail("load");
	if(persist)player.host.sharedSettings=&settingsStore.values;
	PauseSession pause(player.runtime,player.file());
    player.host.service = [&](const std::string& name,const std::vector<MovieValue>&,MovieValue&,std::string&){
        if(movieId==87518&&pause.request(name))return true;
        if(name=="IReader_StopInteracting"){std::cout<<"reader closed\n";return true;}
        if(name!="MainMenu_StartNewGame"&&name!="MainMenu_ExitGame")return false;
        std::cout<<"requested action: "<<name<<'\n';return true;
    };
	if (!player.start(error)) return fail("start");
	const auto started = std::chrono::steady_clock::now();

	unsigned frames = 0;
	double slowest = 0;
	auto play = [&](unsigned count) {
		for (unsigned i = 0; i < count; ++i, ++frames) {
			const auto before = std::chrono::steady_clock::now();
			if (!player.advance(1. / 30, error)) return false;
            if(movieId==87518&&!pause.pump(player.report)){error=player.report.status;return false;}
            auto action=pause.takeConfirmed();if(action!=PauseSession::Action::None)std::cout<<"confirmed pause action: "<<(action==PauseSession::Action::ExitGame?"ExitGame":"ReturnToTitle")<<'\n';
			slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count());
			player.host.soundRequests.clear(); // no sound here
		}
		return true;
	};
	auto shot = [&](const char *name) {
		RasterImage image;
		if (!player.render(1280, 720, image, error)) return false;
		size_t size = 0;
		void *encoded = tdefl_write_image_to_png_file_in_memory(image.rgba.data(), int(image.width), int(image.height), 4, &size);
		std::ofstream output(name, std::ios::binary);
		if (encoded) output.write(static_cast<const char *>(encoded), size);
		mz_free(encoded);
		if (!encoded || !output) { error = "picture not written"; return false; }
		for (const auto &message : image.diagnostics) std::cout << name << " pending: " << message << '\n';
		return true;
	};
	if (!play(60)) return fail("play");

	for (int option = 5; option < argc; option += 2) {
		if (option + 1 >= argc) return 2;
		const std::string mode = argv[option], value = argv[option + 1];
		const std::string what = mode + ' ' + value + " at frame " + std::to_string(frames);
		std::vector<MovieInput> inputs;
		unsigned wait = 0;
		MovieInput input;
		if (mode == "--movie"||mode=="--settings") { continue; } else if (mode == "--key") {
			input.code = unsigned(std::stoul(value));
			input.kind = MovieInput::KeyDown; inputs.push_back(input);
			input.kind = MovieInput::KeyUp; inputs.push_back(input);
			wait = 30;
		} else if (mode == "--click" || mode == "--move") {
			if (!point(value, input)) return 2;
			input.kind = MovieInput::MouseMove; inputs.push_back(input);
			wait = 5;
			if (mode == "--click") {
				input.kind = MovieInput::MouseDown; inputs.push_back(input);
				input.kind = MovieInput::MouseUp; inputs.push_back(input);
				wait = 30;
			}
		} else if (mode == "--wheel") {
			input.kind = MovieInput::MouseWheel;
			input.wheel = std::stoi(value);
			inputs.push_back(input);
			wait = 5;
		} else if (mode == "--wait") wait = unsigned(std::stoul(value));
		else if(mode=="--catalog") {for(const auto* catalog:{&player.host.globalStrings,&player.host.menuStrings})for(const auto& item:*catalog)if(item.first.find(value)!=std::string::npos||item.second==value)std::cout<<item.first<<" = "<<item.second<<'\n';}
		else if(mode=="--use") {
			static SelectionBox box(player.runtime,player.report);static bool opened=false;
			std::vector<std::string> parts;std::istringstream in(value);for(std::string part;std::getline(in,part,'|');)parts.push_back(part);
			if(parts.size()!=5)return 2;
			if((!opened&&!box.open(error))||!box.show(parts[0],parts[1],parts[2],std::stod(parts[3]),std::stod(parts[4]),error))return fail(what);
			opened=true;
		}
		else if(mode=="--ebook") {
			const auto split=value.find('|');if(split==std::string::npos)return 2;
			MovieValue ignored;
			if(!player.runtime.invokeMethod("_root.IReader_mc.SetReadableData",{MovieValue(value.substr(0,split)),MovieValue(value.substr(split+1))},ignored,player.report)){
				error=player.report.status;return fail(what);
			}
			if(!player.runtime.invokeMethod("_root.IReader_mc.IScaleformInterface_onControllerStatusChanged",{},ignored,player.report)){
				error=player.report.status;return fail(what);
			}
		}
        else if (mode != "--shot" && mode != "--tree") return 2;
		for (const auto &item : inputs) {
            if(movieId==87518&&!pause.allowInput(item))continue;
            bool wasModal=movieId==87518&&pause.showing();
            if(!player.input(item,error))return fail(what);
            if(wasModal&&!pause.pointer(item,player.report)){error=player.report.status;return fail(what);}
        }
		if (!play(wait)) return fail(what);
		if (mode == "--shot" && !shot(value.c_str())) return fail(what);
		if (mode == "--tree") tree(player, player.runtime.scene()->find(value), 0);
		if (mode == "--wait") std::cout << "frame " << frames << ": " << player.report.objects << " objects, "
			<< player.report.instructions << " instructions\n";
	}
	if(persist&&!settingsStore.flush()){error=settingsStore.error;return fail("settings save");}
	const auto advanced = std::chrono::steady_clock::now();
	if (!shot(argv[4])) return fail("render");
	const auto rendered = std::chrono::steady_clock::now();

	auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
	std::cout << "CPU ms: load/start=" << ms(began, started) << " advance=" << ms(started, advanced) << " slowest frame=" << slowest << " render=" << ms(advanced, rendered) << '\n'
		<< "Menu frames=" << frames << " initializers=" << player.report.initBlocks << " instructions=" << player.report.instructions
		<< " objects=" << player.report.objects << '\n';
	if (std::getenv("MOVIE_TRACE")) for (const auto &line : player.report.traces) std::cout << "trace: " << line << '\n';
	for (const auto &name : player.host.unsupported) std::cout << "no such service: " << name << '\n';
	for (const auto &name : player.report.missingCallables) std::cout << "no such function: " << name << '\n';
	for (const auto &name : player.report.missingMovies) std::cout << "movie not loaded: " << name << '\n';
	for (const auto &name : player.report.missingLabels) std::cout << "no such frame label: " << name << '\n';
	for (const auto &name : player.report.absentScriptCallbacks) std::cout << "absent script callback: " << name << '\n';
}
