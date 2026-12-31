target_sources(dxhr PRIVATE
	Actor/AugmentationSystem.cpp
	Actor/Barks.cpp
	Actor/BodyParts.cpp
	Actor/BarksUpdate.cpp
	Actor/Occupations.cpp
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
	Checkpoint.cpp
	Cinematic.cpp
	CinematicStream.cpp
	CinematicUpdate.cpp
	Conversation.cpp
	GameState.cpp
	Actor/HealthSystem.cpp
	Actor/HealthUpdate.cpp
	Actor/MovementUpdate.cpp
	Actor/PathFollower.cpp
	Sequencer.cpp
	SequencerUpdate.cpp
	Subtitles.cpp
	Weapon/Weapon.cpp
	Weapon/WeaponModel.cpp
	Weapon/WeaponMotion.cpp
	Weapon/WeaponSmoke.cpp
	Weapon/WeaponUpdate.cpp
	video/Usm.cpp
	video/AdxDecoder.cpp
	video/VideoAudio.cpp
	video/Mpeg2Decoder.cpp
	video/VideoPlayer.cpp
	objects/objects.cpp
	objects/UberObject_DX3.cpp)

if(MSVC)
	target_link_libraries(dxhr PRIVATE mfplat mfuuid mf ole32 xaudio2)
endif()

add_subdirectory(script/game)
add_subdirectory(ui)
