target_sources(dxhr PRIVATE
	CalcSkeleton.cpp
	CellStreamPrediction.cpp
	CollisionData.cpp
	CollisionWorld.cpp
	GameTracker.cpp
	Instance.cpp
	InstncG2.cpp
	InstanceDrawable.cpp
	InstanceManager.cpp
	InstanceMarkers.cpp
	InstanceProcess.cpp
	Intro.cpp
	IntroExtraDataConvert.cpp
	LevelConvert.cpp
	WaypointConvert.cpp
	RenderLayer.cpp
	RMIDrawableBase.cpp
	Scenario.cpp
	SceneLayer.cpp
	stream.cpp
	StreamUnit.cpp
	UserDataComponent.cpp)

if (ENABLE_IMGUI)
	target_sources(dxhr PRIVATE
		Inspector.cpp)
endif()
