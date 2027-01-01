#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "Cinematic.h"
#include "CinematicUpdate.h"
#include "GameState.h"
#include "Actor/Barks.h"
#include "SequencerUpdate.h"
#include "cdc/dtp/objectproperties/intro.h"
#include "cdc/dtp/unitdata.h"
#include "cdcFile/ArchiveFileSystem.h"
#include "cdcFile/FileHelpers.h"
#include "cdcFile/FileUserBufferReceiver.h"
#include "cdcResource/Resolve.h"
#include "cdcResource/DTPDataSection.h"
#include "cdcResource/ResolveSection.h"
#include "cdcResource/ScriptSection.h"
#include "cdcAnim/AnimComponentV2.h"
#include "cdcAnim/FaceFx.h"
#include "cdcResource/CharacterData.h"
#include "cdcScript/ScriptObject.h"
#include "cdcScript/ScriptType.h"
#include "cdcNative/game/NsInstance.h"
#include "cdcSound/CinematicCues.h"
#include "cdcSound/CinematicSound.h"
#include "cdcSound/SoundOwner.h"
#include "cdcSound/SoundPlex.h"
#include "cdcSound/Speech.h"
#include "cdcResource/SequencerData.h"
#include "cdcResource/ResolveObject.h"
#include "cdcObjects/UberObject.h"
#include "cdcWorld/CollisionWorld.h"
#include "cdcWorld/cdcWorldTypes.h"
#include "cdcWorld/InstanceDrawable.h"
#include "cdcWorld/InstncG2.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/Intro.h"
#include "cdcWorld/Object.h"
#include "cdcWorld/stream.h"
#include "cdcWorld/StreamUnit.h"
#include "game/script/game/GameValues.h"

using namespace cdc;

extern char pathPrefix[36];

namespace {

const char *nameOf(CinematicId id) { // 0x6DA200
	const StreamUnit *unit = STREAM_GetStreamUnitWithID(id.unit);
	const auto *data = unit && unit->IsLoaded() ? unit->level->unitData : nullptr;
	return data && data->cinematics && id.index < data->numCinematics ? data->cinematics[id.index] : nullptr;
}

CinematicPlace placeOf(const dtp::Intro& intro) {
	return {{intro.rotation[0], intro.rotation[1], intro.rotation[2]}, {intro.position[0], intro.position[1], intro.position[2]}};
}

InstanceDrawable *drawableOf(Instance *instance) { return dynamic_cast<InstanceDrawable*>(instance->instanceDrawable); }

const FaceActor *faceOf(const Instance& instance) {
	const Object *object = instance.object;
	return object && object->character && !object->character->face.bones.empty() ? &object->character->face : nullptr;
}

// Somebody or something that a cinematic moves
struct Body {
	const CinematicStream::Actor *actor;
	const std::vector<uint32_t> *boneIds;
	uint32_t object; // the id in the file
	uint32_t id; // of the instance, which can go at any time. Another one for a section of an uber object
	bool added; // only for the cinematic
	Vector3 position; // before it
	Euler rotation;
	dtp::Model *model = nullptr; // that `bones` are for
	std::vector<CinematicBone> bones;
	bool placed = false; // at its first place in the cinematic
	std::shared_ptr<FacePlayer> face {}; // null until they speak, and for those with an animation component

	void MapBones(dtp::Model *to) { // 0x47DC60
		model = to;
		bones.clear();
		const uint32_t count = model->GetNumSegments();
		const Segment *segments = model->GetSegmentList();
		for (uint32_t i = 0; i < count; i++)
			bones.push_back({-1, int32_t(segments[i].parent), {segments[i].pivot.x, segments[i].pivot.y, segments[i].pivot.z}});
		if (!model->boneMap || model->oldNumSegments == 1) { // of one piece
			if (count && actor->bones)
				bones[0].source = 0;
			return;
		}
		for (uint32_t i = 0; i < model->boneMap->count; i++) {
			const auto& entry = model->boneMap->entries[i];
			if (entry.boneIndex >= count || entry.boneIndex >= model->oldNumSegments)
				continue;
			for (uint32_t bone = 0; bone < boneIds->size() && bone < actor->bones; bone++)
				if ((*boneIds)[bone] == entry.boneID)
					bones[entry.boneIndex].source = int32_t(bone);
		}
	}
};

// A sound that a cinematic has started, and the voice in it if there is one
class Cue {
	struct Voice : Speaker {
		uint32_t object = 0; // whose face moves, 0 for nobody
		std::weak_ptr<Speech> speech;
		std::shared_ptr<FacePlayer> face; // of somebody without an animation component, else null
		uint32_t start = 0; // of the face by this voice, 0 without

		void Speaks(std::shared_ptr<Speech> next) override {
			speech = next;
			Instance *instance = object ? Instance::Find(object) : nullptr;
			if (!instance)
				return;
			FacePlayer *player = face && faceOf(*instance) == &face->actor ? face.get() : nullptr;
			const uint32_t before = player ? player->starts : 0;
			BARK_Speak(instance, next, player);
			if (player && player->starts != before)
				start = player->starts;
		}
		void MoveFace() {
			const auto playing = speech.lock();
			if (start && playing && playing->IsPlaying())
				face->Update(0.f); // by the time of the voice
			else
				StopFace();
		}
		void StopFace() {
			if (start && face->starts == start) // else another voice has it
				face->Stop();
			start = 0;
		}
	};
	dtp::SoundPlex *source; // of the resource of the cinematic
	SoundHandle sound;
	std::shared_ptr<Voice> voice = std::make_shared<Voice>();
public:
	explicit Cue(const CinematicCue& cue, const Instance *instance, std::shared_ptr<FacePlayer> face) : source(cue.sound), sound(SOUND_StartPaused(cue.sound, 0.f)) { // TODO: it starts at once
		if (!sound.isSet() || !*sound)
			return;
		if (instance && cue.isInPlace) {
			voice->object = cue.object;
			voice->face = std::move(face);
			sound->SetPosition(instance->position);
			sound->controls3d.playbackType = 0x101; // 3D
		}
		sound->speaker = voice;
	}
	Cue(const Cue&) = delete;
	~Cue() {
		StopSource();
		voice->StopFace();
		const auto speech = voice->speech.lock();
		if (!speech || !speech->IsPlaying())
			return;
		speech->Stop();
		if (Instance *instance = voice->object ? Instance::Find(voice->object) : nullptr; instance && instance->animComponentV2)
			instance->animComponentV2->StopSpeaking();
	}
	// All but a voice that is already heard. It uses the resource
	void StopSource() {
		if (sound.isSet() && *sound)
			SOUND_StopAll(source);
		sound = SoundHandle();
	}
	bool IsSpeaking() const {
		const auto speech = voice->speech.lock();
		return speech && speech->IsPlaying();
	}
	bool IsOver() const { return !(sound.isSet() && *sound) && !IsSpeaking(); }
	void Hold(bool held) {
		if (const auto speech = voice->speech.lock())
			speech->Hold(held);
	}
	void Follow() {
		voice->MoveFace();
		const Instance *instance = voice->object ? Instance::Find(voice->object) : nullptr;
		if (!instance)
			return;
		if (const auto speech = voice->speech.lock())
			BARK_Follow(instance, *speech);
		else if (sound.isSet() && *sound)
			sound->SetPosition(instance->position);
	}
};
using CueList = std::vector<std::unique_ptr<Cue>>; // in the order of their start

struct Playing final : CinematicSource {
	CinematicId id;
	std::string path;
	ResolveObject *resource = nullptr; // with the ids of the objects, and later their models and animations
	CinematicStream stream;
	std::unique_ptr<CinematicSound> sound; // null without
	CinematicCues cues;
	bool hasCues = false;
	CueList started;
	std::vector<uint32_t> ids;
	std::vector<std::vector<uint32_t>> boneIds; // of each actor
	std::vector<Body> bodies;
	uint32_t frame = 0; // the last one that was announced
	float fraction = 0.f; // of the way to the next frame
	bool placed = false, reported = false;
	std::vector<float> shapes; // of the last face, kept for their memory
	std::vector<FaceBonePose> face;
	bool bound = false, posing = false, keep = false, skipped = false;

	~Playing() {
		started.clear(); // they use the resource
		Resolve::Release(resource);
	}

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

	void ReadCues(uint32_t id) {
		void *payload = DTPDataSection::getPointer(id);
		if (!payload || !cues.Read(*resource->m_pRecord, reinterpret_cast<uintptr_t>(payload), DTPDataSection::getSize(id)))
			return Report("has no usable list of sounds, so nobody speaks in it");
		hasCues = true;
		uint32_t late = 0; // rather than all at once
		const uint32_t recent = frame > 15 ? frame - 15 : 0;
		while (const CinematicCue *cue = recent ? cues.Next(recent) : nullptr)
			if (cue->sound)
				late++;
			else
				Call(*cue);
		if (late)
			fprintf(stderr, "Cinematic: the resource of %s came too late for %u sounds\n", path.c_str(), late);
		if (cues.others)
			fprintf(stderr, "Cinematic: %u effects of %s are not implemented and skipped\n", cues.others, path.c_str());
	}

	// Not checked in retail: what a skipped cinematic would still have called, so a door that it opens is open afterwards
	void CallRest() {
		while (const CinematicCue *cue = hasCues ? cues.Next(UINT32_MAX) : nullptr)
			if (!cue->sound)
				Call(*cue);
	}

	// Takes the player along to where the cinematic is. The two in the installed files that were read use one place each. 0x77CCD0
	bool Teleport(const CinematicCue& cue) {
		enum : uint32_t { ThePlayer = 0x6A6 };
		constexpr float pi = 3.14159274f, depth = 948.15f; // 0xAA67A4
		const auto is = [](uint32_t script, const char *wanted) {
			const char *name = script ? scriptName(script) : nullptr;
			return name && !std::strcmp(name, wanted);
		};
		if (cue.actor != ThePlayer)
			return false;
		if (is(cue.position, "smartvector_instanceposition") && is(cue.rotation, "smarteuler_instancerotation")) {
			const Instance *instance = cue.object ? Instance::Find(cue.object) : nullptr;
			if (!instance)
				return false;
			// People look the other way at the same angle. 0x7C2990
			const bool person = instance->object && instance->object->character;
			const float feet[3] {instance->position.x, instance->position.y, instance->position.z};
			GAME_PlacePlayer(feet, instance->rotation.z + (person ? 0.f : pi));
			return true;
		}
		if (is(cue.position, "smartvector_findground") && is(cue.positionFrom, "smartvector_playercamera_position") &&
			is(cue.rotation, "smarteuler_playercamera_rotation")) {
			CinematicView at;
			if (!stream.Advance(cue.frame + 1u) || !stream.View(0.f, at)) // a skip can come before this frame
				return false;
			CollisionHit hit;
			const bool found = COLLISION_Floor(at.position, depth, hit); // 0x7C7D70, which else stays at the camera
			const float feet[3] {at.position.x, at.position.y, at.position.z - (found ? depth * hit.fraction : 0.f)};
			GAME_PlacePlayer(feet, std::atan2(at.matrix.m[0][2], -at.matrix.m[1][2]));
			return true;
		}
		return false;
	}

	static const char *scriptName(uint32_t script) {
		const ScriptType *type = static_cast<ScriptSection*>(g_resolveSections[8])->FindScript(script);
		return type && type->blob ? type->blob->m_nativeScriptName : nullptr;
	}

	void Call(const CinematicCue& cue) { // 0x773D20
		const char *name = scriptName(cue.script);
		if (name && !std::strcmp(name, "smartfunction_actor_movement_teleport")) {
			if (Teleport(cue))
				fprintf(stderr, "Cinematic: %s moves the player\n", path.c_str());
			else
				fprintf(stderr, "Cinematic: %s could not move %x to its place in frame %u\n", path.c_str(), cue.actor, cue.frame);
			return;
		}
		if (!name || std::strcmp(name, "smartfunction_callfunction")) {
			fprintf(stderr, "Cinematic: %s in %s is not implemented and skipped\n", name ? name : "a call of an unknown script", path.c_str());
			return;
		}
		Instance *instance = cue.object ? Instance::Find(cue.object) : nullptr;
		GCPtr<ScriptObject> object(instance ? instance->m_scriptObject.Get() : nullptr); // the script can drop it
		Function *function = object ? object->FindFunction(cue.function) : nullptr;
		if (function && !function->prototype->GetNumArgs())
			object->CallFunction(function, 0, nullptr, nullptr);
		else
			fprintf(stderr, "Cinematic: object %x has no function %x that %s could call\n", cue.object, cue.function, path.c_str());
	}

	void PlayCues() { // 0x604D70
		std::erase_if(started, [](auto& cue) { return cue->IsOver(); });
		for (auto& cue : started)
			cue->Follow();
		while (const CinematicCue *cue = hasCues ? cues.Next(frame) : nullptr) {
			if (!cue->sound) {
				Call(*cue);
				continue;
			}
			const Instance *instance = Instance::Find(cue->object);
			// Not from retail: a sound without a place is also heard if its object is missing. These are
			// the lines of the player and of people on the radio.
			if (instance || !cue->isInPlace)
				started.push_back(std::make_unique<Cue>(*cue, instance, instance ? FaceOf(*instance) : nullptr));
		}
	}

	// Not from retail, whose voices move only faces of people with an animation component. Most people that
	// exist for a cinematic have none, although they have a face and their voices have its movement.
	std::shared_ptr<FacePlayer> FaceOf(const Instance& instance) {
		const FaceActor *actor = instance.animComponentV2 ? nullptr : faceOf(instance);
		if (actor)
			for (Body& body : bodies)
				if (body.id == uint32_t(instance.introUniqueID)) {
					if (!body.face || &body.face->actor != actor)
						body.face = std::make_shared<FacePlayer>(*actor);
					return body.face;
				}
		return nullptr;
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
				Report("has no usable list of objects, so it isn't moved to its place and shows nobody");
				Resolve::Release(resource);
				resource = nullptr;
				return;
			}
			if (!CinematicBoneIds(root, boneIds) || boneIds.size() != stream.actors.size()) {
				Report("has no usable list of bones, so its people and objects don't move");
				boneIds.clear();
			}
			ReadCues(root[0]);
		}
		for (auto& anchor : stream.anchors) {
			const StreamUnit *unit = STREAM_GetStreamUnitWithID(Id(anchor.unit));
			if (!unit || !unit->IsLoaded())
				continue;
			const int32_t object = Id(anchor.object);
			const dtp::Intro *intro = IntroManager::FindIntro(unit->level, object);
			if (!intro)
				intro = IntroManager::FindIntroUniqueID(object, nullptr);
			if (!intro)
				continue;
			stream.Place(anchor, placeOf(*intro));
			placed = true;
			return;
		}
	}

	// Finds everybody, and adds those that the level does not have yet. 0x47FE10
	void Bind() {
		if (bound || boneIds.empty())
			return;
		bound = true;
		for (size_t i = 0; i < stream.actors.size(); i++) {
			const auto& actor = stream.actors[i];
			const int32_t object = Id(actor.object);
			if (object < 0) { // TODO
				fprintf(stderr, "Cinematic: %s moves the player, which is not implemented\n", path.c_str());
				continue;
			}
			bool added = false;
			Instance *instance = Instance::Find(object);
			if (!instance) {
				int32_t unit;
				dtp::Intro *intro = IntroManager::FindIntroUniqueID(object, &unit);
				instance = intro ? Instance::IntroduceInstance(intro, int16_t(unit), /*force=*/ true) : nullptr;
				added = instance && !(intro->field41 & 1);
			}
			if (instance && actor.section >= 0)
				if (auto *composite = UberObjectComposite::Get(instance)) {
					Instance *section = composite->GetSection(uint32_t(actor.section));
					instance = section ? section : composite->GetSection(0);
				}
			if (!instance || !instance->GetNumModels() || !instance->GetTransformComponent().m_matrix) {
				fprintf(stderr, "Cinematic: %s shows object %d, which is missing\n", path.c_str(), object);
				continue;
			}
			bodies.push_back({&actor, &boneIds[i], uint32_t(object), uint32_t(instance->introUniqueID), added, instance->position, instance->rotation});
		}
	}

	bool Pose(Instance *instance, Matrix *matrices) {
		for (Body& body : bodies) {
			if (body.id != uint32_t(instance->introUniqueID))
				continue;
			dtp::Model *model = instance->GetMeshComponent().GetBaseModel();
			if (body.model != model)
				body.MapBones(model);
			if (!stream.Pose(*body.actor, fraction, body.bones, matrices))
				return false;
			Speak(body, *instance, *model, matrices);
			if (!body.placed)
				body.placed = instance->wasPlaced = true;
			for (int i = 0; i < 3; i++) {
				instance->position.vec128[i] = matrices[0].m[3][i];
				if (!instance->GetTransformComponent().GetNotAnimated())
					matrices[-1].m[3][i] = matrices[0].m[3][i];
			}
			if (InstanceDrawable *drawable = drawableOf(instance))
				drawable->AddToDirtyList();
			return true;
		}
		return false;
	}

	// The files move the head and the eyes of people who speak, but not their lips. 0x60DD3A
	void Speak(const Body& body, const Instance& instance, dtp::Model& model, Matrix *matrices) {
		const FaceActor *actor = faceOf(instance);
		const FacePlayer *player = instance.animComponentV2 ? instance.animComponentV2->GetFace() : body.face.get();
		if (!actor || !player || !player->IsPlaying() || &player->actor != actor)
			return;
		player->GetValues(shapes);
		FaceActor_GetPose(*actor, shapes, face);
		FaceActor_Replace(*actor, face, FaceActor_Lips(*instance.object), model.GetSegmentList(), model.GetNumSegments(), matrices);
	}

	void Show() {
		for (Body& body : bodies)
			if (Instance *instance = Instance::Find(body.id))
				if (InstanceDrawable *drawable = drawableOf(instance))
					drawable->SetCinematicNoDraw(!stream.IsShown(*body.actor));
	}

	void Release(const Body& body) { // 0x47F8B0
		Instance *instance = Instance::Find(body.id);
		if (!instance)
			return;
		if (InstanceDrawable *drawable = drawableOf(instance))
			drawable->SetCinematicNoDraw(false);
		const bool over = skipped || frame >= stream.frames - 1;
		CinematicPlace place;
		if (over && !keep) {
			G2Instance_Place(instance, body.position, body.rotation);
		} else if (skipped ? EndOf(*body.actor, place) : posing && stream.Where(*body.actor, fraction, place)) {
			Vector3 position = instance->position;
			Euler rotation = instance->rotation;
			for (int i = 0; i < 3; i++) {
				position.vec128[i] = place.position[i];
				rotation.vec128[i] = place.rotation[i];
			}
			G2Instance_Place(instance, position, rotation);
			if (skipped)
				instance->oldPosition = position; // it did not walk there
		}
		if (body.added)
			RemoveInstance(Instance::Find(body.object));
	}

	bool EndOf(const CinematicStream::Actor& actor, CinematicPlace& place) const {
		for (auto& anchor : stream.anchors) {
			if (Id(anchor.unit) != Id(actor.endUnit))
				continue;
			if (const dtp::Intro *intro = IntroManager::FindIntroUniqueID(Id(anchor.object), nullptr)) {
				const CinematicPlace at = placeOf(*intro);
				return stream.End(actor, &at, place);
			}
		}
		return stream.End(actor, nullptr, place);
	}

	void ReleaseAll() {
		for (const Body& body : bodies)
			Release(body);
		bodies.clear();
	}
};

// Not destroyed at the end of the program, when the audio is already gone
auto& playing = *new std::vector<std::unique_ptr<Playing>>; // in the order in which they were loaded
struct Tail {
	CinematicId id;
	std::unique_ptr<CinematicSound> sound; // null without
	CueList cues;
	bool IsOver() const { return !(sound && sound->IsPlaying()) && cues.empty(); }
};
auto& tails = *new std::vector<Tail>; // sounds that are longer than their picture, and end by themselves (0x604460)
CinematicView view;
bool hasView = false;
CinematicId viewed; // the one with the view

Playing *find(CinematicId id) {
	for (auto& p : playing)
		if (p->id == id)
			return p.get();
	return nullptr;
}

bool pose(Instance *instance, Matrix *matrices) {
	for (auto& p : playing)
		if (p->posing && p->Pose(instance, matrices))
			return true;
	return false;
}

void dropOver() {
	std::erase_if(playing, [](auto& p) {
		if (g_cinematics->IsLoaded(p->id))
			return false;
		p->ReleaseAll();
		if (!p->skipped && p->frame >= p->stream.frames - 1) {
			for (auto& cue : p->started)
				cue->StopSource();
			std::erase_if(p->started, [](auto& cue) { return cue->IsOver(); });
			tails.push_back({p->id, std::move(p->sound), std::move(p->started)});
		}
		return true;
	});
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
		auto cinematic = std::make_unique<Playing>();
		cinematic->id = id;
		cinematic->path = path;
		if (size == UINT32_MAX || !cinematic->stream.Open(*cinematic, size)) {
			fprintf(stderr, "Cinematic: %s is missing or malformed\n", path.c_str());
			return false;
		}
		frames = cinematic->stream.frames;
		const std::string resource = std::string(pathPrefix) + "art\\cinematics\\cinstream\\" + name + ".drm";
		if (getDefaultFileSystem()->FileExists(resource.c_str()))
			cinematic->resource = ResolveObject::create(resource.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, FileRequest::NORMAL);
		else
			cinematic->Report("has no resource, so it isn't moved to its place and shows nobody");
		cinematic->sound = CinematicSound::Open(name);
		if (!cinematic->sound)
			fprintf(stderr, "Cinematic: %s has no usable sound\n", path.c_str());
		dropOver(); // the same one can still be here if it was just stopped
		std::erase_if(tails, [&](auto& tail) { return tail.id == id; });
		playing.push_back(std::move(cinematic));
		return true;
	}

	void Started(CinematicId id) override {
		const char *name = nameOf(id);
		fprintf(stderr, "Cinematic: %s takes %.1f s\n",
			name ? name : "?", float(g_cinematics->Length(id) - 1) / Cinematics::framesPerSecond);
		if (Playing *p = find(id); p && p->sound)
			p->sound->Play();
	}

	bool SoundTime(CinematicId id, float& seconds) override {
		Playing *p = find(id);
		return p && p->sound && p->sound->GetTime(seconds);
	}

	bool UnitLoaded(uint16_t unit) override {
		const StreamUnit *found = STREAM_GetStreamUnitWithID(unit);
		return found && found->IsLoaded();
	}

	void Happened(CinematicId id, uint32_t event, uint32_t frame) override {
		if (Playing *p = find(id)) {
			if (event == SequencerGraph::CinematicFrame)
				p->frame = frame;
			else if (event == SequencerGraph::CinematicSkipped) {
				p->skipped = true;
				p->CallRest();
			}
		}
		SEQUENCER_Cinematic(id.index, id.unit, event, frame);
	}

	void Keep(CinematicId id) override {
		if (Playing *p = find(id))
			p->keep = true;
	}

	void Release(CinematicId id, uint32_t instance) override {
		Playing *p = find(id);
		if (!p)
			return;
		auto it = std::find_if(p->bodies.begin(), p->bodies.end(), [&](auto& body) { return body.id == instance || body.object == instance; });
		if (it == p->bodies.end())
			return;
		const Body body = std::move(*it);
		p->bodies.erase(it);
		p->Release(body);
	}
};

Host host;
Cinematics cinematics(host);
const bool registered = (g_cinematics = &cinematics, g_poseInstance = pose, true);

}

void CINEMATIC_Update(float seconds) {
	cinematics.Update(seconds);
	dropOver();
	std::erase_if(tails, [](auto& tail) {
		const StreamUnit *unit = STREAM_GetStreamUnitWithID(tail.id.unit);
		std::erase_if(tail.cues, [](auto& cue) { return cue->IsOver(); });
		for (auto& cue : tail.cues)
			cue->Follow();
		return !unit || !unit->IsLoaded() || tail.IsOver();
	});
	hasView = false;
	for (auto& p : playing) { // the last one with a camera wins, 0x47D300
		p->Place(); // its resource can arrive before the start
		if (!cinematics.IsPlaying(p->id))
			continue;
		const float time = cinematics.Time(p->id);
		const uint32_t frame = std::min(uint32_t(time), p->stream.frames - 2);
		if (!p->stream.Advance(frame + 1)) {
			p->Report("is malformed, so everything in it stops");
			continue;
		}
		p->fraction = std::min(time - float(frame), 1.f);
		p->Bind();
		p->posing = true;
		p->Show();
		p->PlayCues();
		CinematicView found;
		if (p->stream.View(p->fraction, found)) {
			view = found;
			viewed = p->id;
			hasView = true;
		}
	}
}

const CinematicView *CINEMATIC_GetView() { return hasView ? &view : nullptr; }

bool CINEMATIC_Moves(uint32_t instance) {
	for (auto& p : playing)
		if (p->posing)
			for (auto& body : p->bodies)
				if (body.id == instance)
					return true;
	return false;
}

// Retail does this from a menu (0x604450). A list of the level (0x15C after its post-processing, 12 bytes each) says for
// which ones the menu has it, "setAllowSkipping". Here it depends on the graphs instead, so the intro can be skipped too.
void CINEMATIC_Skip() {
	if (!hasView || !cinematics.IsPlaying(viewed))
		return;
	const char *name = nameOf(viewed);
	if (SEQUENCER_CanSkip(viewed.index, viewed.unit)) {
		fprintf(stderr, "Cinematic: %s skipped at %.1f s\n", name ? name : "?", cinematics.Time(viewed) / Cinematics::framesPerSecond);
		cinematics.Skip(viewed);
	} else
		fprintf(stderr, "Cinematic: %s can't be skipped yet, because the level waits for a moment in it\n", name ? name : "?");
}

void CINEMATIC_Destroy() {
	cinematics.Reset();
	playing.clear();
	tails.clear();
	hasView = false;
}

void CINEMATIC_SetPaused(bool paused) {
	for (auto& p : playing) {
		if (p->sound)
			p->sound->Hold(paused);
		for (auto& cue : p->started)
			cue->Hold(paused);
	}
	for (auto& tail : tails) {
		if (tail.sound)
			tail.sound->Hold(paused);
		for (auto& cue : tail.cues)
			cue->Hold(paused);
	}
}
