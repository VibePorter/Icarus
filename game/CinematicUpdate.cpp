#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "Cinematic.h"
#include "CinematicUpdate.h"
#include "SequencerUpdate.h"
#include "cdc/dtp/objectproperties/intro.h"
#include "cdc/dtp/unitdata.h"
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileUserBufferReceiver.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/ResolveObject.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"

using namespace cdc;

extern char pathPrefix[36];

namespace {

const char *nameOf(CinematicId id) { // 0x6DA200
	const StreamUnit *unit = STREAM_GetStreamUnitWithID(id.unit);
	const auto *data = unit && unit->used == 2 && unit->level ? unit->level->unitData : nullptr;
	return data && data->cinematics && id.index < data->numCinematics ? data->cinematics[id.index] : nullptr;
}

struct Playing final : CinematicSource {
	CinematicId id;
	std::string path;
	ResolveObject *resource = nullptr; // with the ids of the objects, and later their models and animations
	CinematicStream stream;
	std::vector<uint32_t> ids;
	bool placed = false, reported = false;

	~Playing() { Resolve::Release(resource); }

	bool Read(uint32_t offset, char *data, uint32_t size) override {
		FileSystem *files = archiveFileSystem_default;
		auto *receiver = FileUserBufferReceiver::create(data);
		FileRequest *request = files->createRequest(receiver, path.c_str(), offset);
		if (!request) {
			delete receiver;
			return false;
		}
		request->setReadAmount(size);
		request->submit(FileRequest::NORMAL);
		files->processUntil(request);
		const bool done = request->getCompletionStatus() == 3;
		request->decrRefCount();
		return done;
	}

	void Report(const char *problem) {
		if (!reported)
			fprintf(stderr, "Cinematic: %s %s\n", path.c_str(), problem);
		reported = true;
	}

	int32_t Id(int32_t index) const { // 0x481820
		return index < 0 ? index : size_t(index) < ids.size() ? int32_t(ids[index]) : 0;
	}

	// In the coordinates of the file until the object of the level is there, like retail
	void Place() {
		if (placed || !resource)
			return;
		if (ids.empty()) {
			std::vector<uint32_t> root;
			if (!isLoaded(resource) && !resource->failed)
				return;
			if (!resource->readRootWords(root) || !CinematicIds(root, ids) || ids.empty()) {
				Report("has no usable list of objects, so it isn't moved to its place in the level");
				Resolve::Release(resource);
				resource = nullptr;
				return;
			}
		}
		for (auto& anchor : stream.anchors) {
			const StreamUnit *unit = STREAM_GetStreamUnitWithID(Id(anchor.unit));
			if (!unit || unit->used != 2 || !unit->level)
				continue;
			const int32_t object = Id(anchor.object);
			const dtp::Intro *intro = IntroManager::FindIntro(unit->level, object);
			if (!intro)
				intro = IntroManager::FindIntroUniqueID(object, nullptr);
			if (!intro)
				continue;
			stream.Place(anchor, {{intro->rotation[0], intro->rotation[1], intro->rotation[2]},
				{intro->position[0], intro->position[1], intro->position[2]}});
			placed = true;
			return;
		}
	}
};

std::vector<std::unique_ptr<Playing>> playing; // in the order in which they were loaded
CinematicView view;
bool hasView = false;

class Host final : public CinematicHost {
	bool Open(CinematicId id, uint32_t& frames) override {
		const char *name = nameOf(id);
		if (!name) {
			fprintf(stderr, "Cinematic: level %u has no cinematic %u\n", id.unit, id.index);
			return false;
		}
		const std::string path = std::string(pathPrefix) + "art\\cinematics\\cinstream\\" + name + ".mul";
		FileSystem *files = archiveFileSystem_default;
		const uint32_t size = files->getSize(path.c_str());
		auto cinematic = std::make_unique<Playing>();
		cinematic->id = id;
		cinematic->path = path;
		if (size == UINT32_MAX || !cinematic->stream.Open(*cinematic, size)) {
			fprintf(stderr, "Cinematic: %s is missing or malformed\n", path.c_str());
			return false;
		}
		frames = cinematic->stream.frames;
		if (!cinematic->stream.cameras.empty()) { // TODO: people and objects need it as well
			const std::string resource = std::string(pathPrefix) + "art\\cinematics\\cinstream\\" + name + ".drm";
			if (getDefaultFileSystem()->FileExists(resource.c_str()))
				cinematic->resource = ResolveObject::create(resource.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, FileRequest::NORMAL);
			else
				cinematic->Report("has no resource, so it isn't moved to its place in the level");
		}
		std::erase_if(playing, [&](auto& p) { return p->id == id; });
		playing.push_back(std::move(cinematic));
		return true;
	}

	void Started(CinematicId id) override {
		const char *name = nameOf(id);
		fprintf(stderr, "Cinematic: %s takes %.1f s. Its people, objects and sound are not implemented\n",
			name ? name : "?", float(g_cinematics->Length(id) - 1) / Cinematics::framesPerSecond);
	}

	bool UnitLoaded(uint16_t unit) override {
		const StreamUnit *found = STREAM_GetStreamUnitWithID(unit);
		return found && found->used == 2;
	}

	void Happened(CinematicId id, uint32_t event, uint32_t frame) override { SEQUENCER_Cinematic(id.index, id.unit, event, frame); }
};

Host host;
Cinematics cinematics(host);
const bool registered = (g_cinematics = &cinematics, true);

}

void CINEMATIC_Update(float seconds) {
	cinematics.Update(seconds);
	std::erase_if(playing, [](auto& p) { return !cinematics.IsLoaded(p->id); });
	hasView = false;
	for (auto& p : playing) { // the last one with a camera wins, 0x47D300
		if (p->stream.cameras.empty())
			continue;
		p->Place(); // its resource can arrive before the start
		if (!cinematics.IsPlaying(p->id))
			continue;
		const float time = cinematics.Time(p->id);
		const uint32_t frame = std::min(uint32_t(time), p->stream.frames - 2);
		if (!p->stream.Advance(frame + 1)) {
			p->Report("is malformed, so its camera stops");
			continue;
		}
		CinematicView found;
		if (p->stream.View(std::min(time - float(frame), 1.f), found)) {
			view = found;
			hasView = true;
		}
	}
}

const CinematicView *CINEMATIC_GetView() { return hasView ? &view : nullptr; }

void CINEMATIC_Destroy() {
	cinematics.Reset();
	playing.clear();
	hasView = false;
}
