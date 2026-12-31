target_sources(dxhr PRIVATE
	Actor/AugmentationSystem.cpp
	Actor/Barks.cpp
	Actor/BarksUpdate.cpp
	Actor/InventoryPlayer.cpp
	Actor/LookAtPlayer.cpp
	Actor/LookAtPlayerUpdate.cpp
	Animation/AnimNodes/AnimAdditiveLookAtNode.cpp

	Billboard.cpp
	DeferredRenderingObject.cpp
	DistanceFade.cpp
	DX3Player.cpp
	Gameloop.cpp
	GlobalData.cpp
	GlobalParamManager.cpp
	Impulse.cpp
	LensFlareAndCoronaID.cpp
	LogicInput.cpp
	Main.cpp
	ObjectiveManager.cpp
	PackedVector.cpp
	PlayerAugmentations.cpp
	BriefingUpdate.cpp
	Conversation.cpp
	Sequencer.cpp
	SequencerUpdate.cpp
	objects/objects.cpp
	objects/UberObject_DX3.cpp)

add_subdirectory(script/game)
add_subdirectory(ui)
