target_sources(dxhr PRIVATE
	CinematicCues.cpp
	CinematicSound.cpp
	HackMultiplexStream.cpp
	Microphone.cpp
	MultiplexStream.cpp
	RingBuffer.cpp
	RingBufferChain.cpp
	Sample.cpp
	SfxMarkerConvert.cpp
	SilentAudioDevice.cpp
	Sound.cpp
	SoundBank.cpp
	SoundComponent.cpp
	SoundConvert.cpp
	SoundGroups.cpp
	SoundOwner.cpp
	SoundPlex.cpp
	SoundPlexAssignment.cpp
	SoundPlexChoiceList.cpp
	SoundPlexStitching.cpp
	SoundPlexStream.cpp
	SoundPlexWave.cpp
	SoundRooms.cpp
	SoundStreamHandler.cpp
	StreamSegments.cpp
	srmusic.cpp
	Voice.cpp
	sfxmarker.cpp
	snd.cpp)
if (ENABLE_FMOD)
	target_sources(dxhr PRIVATE
		FmodAudioDevice.cpp)
endif()
if (ENABLE_MINIAUDIO)
	target_sources(dxhr PRIVATE
		MiniaudioDevice.cpp)
endif()
