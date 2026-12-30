#pragma once
#include "cdcWorld/InstanceComponent.h"

// namespaced as cdc::InstanceUserData in Tomb Raider
struct InstanceUserData {
	virtual ~InstanceUserData() = default;
};

// namespaced as cdc::UserDataComponent in Tomb Raider
class UserDataComponent : public InstanceComponent {
public:
	Instance *instance;
	InstanceUserData *userData;

	UserDataComponent(Instance *i) : instance(i), userData(nullptr) {}
	~UserDataComponent() { delete userData; }
	UserDataComponent(UserDataComponent const&) = delete;
	UserDataComponent& operator=(UserDataComponent const&) = delete;
	static UserDataComponent *CreateIfNeeded(Instance*);
};
