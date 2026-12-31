#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "Cinematic.h"
#include "CinematicUpdate.h"
#include "SequencerUpdate.h"
#include "cdc/dtp/unitdata.h"
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileUserBufferReceiver.h"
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
		std::vector<char> start(CinematicHeader::bytes);
		CinematicHeader header;
		if (size == UINT32_MAX || size < start.size() || !Read(*files, path.c_str(), start) || !header.Read(start.data(), start.size())) {
			fprintf(stderr, "Cinematic: %s is missing or malformed\n", path.c_str());
			return false;
		}
		frames = header.frames;
		return true;
	}

	static bool Read(FileSystem& files, const char *path, std::vector<char>& start) {
		auto *receiver = FileUserBufferReceiver::create(start.data());
		FileRequest *request = files.createRequest(receiver, path, 0);
		if (!request) {
			delete receiver;
			return false;
		}
		request->setReadAmount(uint32_t(start.size()));
		request->submit(FileRequest::NORMAL);
		files.processUntil(request);
		const bool done = request->getCompletionStatus() == 3;
		request->decrRefCount();
		return done;
	}

	void Started(CinematicId id) override {
		const char *name = nameOf(id);
		fprintf(stderr, "Cinematic: %s takes %.1f s. Only its time runs, its people, camera and sound are not implemented\n",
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

void CINEMATIC_Update(float seconds) { cinematics.Update(seconds); }
void CINEMATIC_Destroy() { cinematics.Reset(); }
