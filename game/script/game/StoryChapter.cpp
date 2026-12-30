#include <cstring>
#include <vector>
#include "StoryChapter.h"
#include "cdcObjects/ObjectManager.h"
#include "cdcObjects/UberObject.h"
#include "cdcObjects/UberObjectState.h"
#include "cdcWorld/Instance.h"
#include "cdcWorld/InstanceManager.h"
#include "cdcWorld/Object.h"

bool Story_ChooseChapter(int option) {
	if (option < 1 || option > 4)
		return false;
	char message[] = "choseOption1";
	message[sizeof message - 2] = char('0' + option);
	// A master unit can hold several choosers, each for another part of the region. All get the
	// choice. Scripts can add instances while they run, so the choosers are collected first.
	std::vector<Instance*> choosers;
	for (Instance *instance : InstanceManager::s_instances)
		if (instance->object && UberObjectComposite::Get(instance) &&
			!std::strcmp(cdc::objectName(instance->object->dword14), "scenario_chooser"))
			choosers.push_back(instance);
	for (Instance *instance : choosers) {
		auto state = UberObjectComposite::Get(instance)->GetState();
		state->Event(0); // opens the menu
		state->Message(message);
	}
	return !choosers.empty();
}
