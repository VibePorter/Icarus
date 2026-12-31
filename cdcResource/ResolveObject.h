#pragma once
#include <cstdint>
#include "cdcSys/SList.h"
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace cdc {

class FileRequest;
class ResolveReceiver;
struct ObjectTracker;
struct SectionRecord;

class ResolveObject {
public:
	FileRequest *fileRequest = nullptr; // 8
	std::unique_ptr<SectionRecord> m_pRecord; // C
#ifdef ICARUS_NATIVE_RESOURCES
	std::shared_ptr<void> nativeRoot; // converted by the user of the root section, freed before the record
#endif
	int32_t m_ref = 0; // 14
	const char *path; // 18
	uint32_t rootSection = ~0u; // 1C
	SList<ResolveObject *> dependencies; // 20
	uint32_t numPendingDependencies = 0; // 24
	SList<ResolveObject *> dependants; // 28
	std::map<uint32_t, ResolveObject*>::iterator m_it; // 2C
	ResolveReceiver *resolveReceiver = nullptr; // 38
		// set by ResolveReceiver ctor

	static ResolveObject *create(
		const char *path,
		void (*callback)(void*, void*, void*, ResolveObject*),
		void *callbackArg1,
		void *callbackArg2,
		void **outPtrWrapped,
		void (*cancelCallback)(ObjectTracker*, ResolveObject*),
		ObjectTracker *objectTracker,
		uint8_t y,
		uint32_t priority
	);

	static ResolveObject *create(
		uint32_t pathCrc,
		const char *path,
		void (*callback)(void*, void*, void*, ResolveObject*),
		void *callbackArg1,
		void *callbackArg2,
		void **outPtrWrapped,
		void (*cancelCallback)(ObjectTracker*, ResolveObject*),
		ObjectTracker *objectTracker,
		uint8_t y,
		uint32_t priority
	);

	static ResolveObject *find(const char *path);
	static size_t cachedCount();

	ResolveObject(const char *path, decltype(m_it) it);
	~ResolveObject();

	void *getRootWrapped();
	bool readRootIds(std::vector<uint32_t>& ids) const;
	bool readRootWords(std::vector<uint32_t>& words) const;
	std::optional<uintptr_t> pointerAt(uint32_t section, uint32_t site) const;
	bool failed = false;
	bool dependsOn(ResolveObject* other);
	void fail();
	void detachCache();
	void unlinkFromDependencies();
	void releaseDependencies();
	void addDependency(ResolveObject *other);
	void addDependant(ResolveObject *other);
	void notifyDependants();
	int32_t Release();
};

bool isLoaded(ResolveObject *);

}
