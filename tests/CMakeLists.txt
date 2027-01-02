cmake_minimum_required(VERSION 3.20)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(ArchiveChecks LANGUAGES C CXX)
    enable_testing()
    set(ICARUS_TESTS ON)
    option(ICARUS_RUST "Compare Rust with C++" OFF)
endif()

# Engine sources in tests are built without optional features.
set(ENABLE_STEAM OFF)
set(ENABLE_MCE OFF)
set(ENABLE_GCS OFF)
set(ENABLE_IMGUI OFF)
set(ENABLE_D3DCOMPILER OFF)
set(ENABLE_FMOD OFF)
set(ENABLE_MINIAUDIO OFF)
configure_file(../config.h.in backend_config/config.h)
if(NOT TARGET libdeflate)
    add_subdirectory(../3rdParty/libdeflate libdeflate)
endif()

if(NOT TARGET dxbc-spirv)
    add_subdirectory(../3rdParty/dxbc-spirv dxbc-spirv)
endif()

if(ICARUS_TESTS)
    add_executable(render_geometry_checks render_geometry.cpp)
    target_include_directories(render_geometry_checks PRIVATE ..)
    target_compile_features(render_geometry_checks PRIVATE cxx_std_17)
    add_test(NAME render_geometry COMMAND render_geometry_checks)
    add_executable(shader_translator shader_translator.cpp ../rhi/ShaderTranslator.cpp)
    target_include_directories(shader_translator PRIVATE ..)
    target_link_libraries(shader_translator PRIVATE dxbc-spirv)
    add_test(NAME shader_translator COMMAND shader_translator WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../res")
    add_executable(video_checks video.cpp ../game/video/Usm.cpp ../game/video/AdxDecoder.cpp)
    target_include_directories(video_checks PRIVATE ..)
    target_compile_features(video_checks PRIVATE cxx_std_17)
    add_test(NAME video_container COMMAND video_checks)
    add_executable(movie_checks movie.cpp ../game/ui/Movie/MovieFile.cpp ../game/ui/Movie/Requirements.cpp ../3rdParty/miniz/miniz.c $<TARGET_OBJECTS:libdeflate>)
    target_include_directories(movie_checks PRIVATE .. ../3rdParty)
    target_compile_features(movie_checks PRIVATE cxx_std_17)
    add_test(NAME movie_parser COMMAND movie_checks)
    add_executable(movie_inspect ../tools/movie_inspect.cpp ../game/ui/Movie/MovieFile.cpp ../game/ui/Movie/Requirements.cpp ../game/ui/Movie/DisplayList.cpp ../game/ui/Movie/Tessellation.cpp $<TARGET_OBJECTS:libdeflate>)
    target_include_directories(movie_inspect PRIVATE .. ../3rdParty)
    target_compile_features(movie_inspect PRIVATE cxx_std_17)
    add_executable(movie_display movie_display.cpp ../game/ui/Movie/DisplayList.cpp)
    target_include_directories(movie_display PRIVATE ..)
    target_compile_features(movie_display PRIVATE cxx_std_17)
    add_test(NAME movie_display COMMAND movie_display)
    add_executable(movie_render movie_render.cpp ../game/ui/Movie/Tessellation.cpp ../game/ui/Movie/RasterPreview.cpp)
    target_include_directories(movie_render PRIVATE ..)
    target_compile_features(movie_render PRIVATE cxx_std_17)
    add_test(NAME movie_render COMMAND movie_render)
    add_executable(movie_assets movie_assets.cpp ../game/ui/Movie/Assets.cpp ../game/ui/Movie/Requirements.cpp)
    target_include_directories(movie_assets PRIVATE .. ../3rdParty)
    target_compile_features(movie_assets PRIVATE cxx_std_17)
    add_test(NAME movie_assets COMMAND movie_assets)
    add_executable(movie_startup_checks movie_startup.cpp ../game/ui/Movie/Startup.cpp ../game/ui/Movie/Scene.cpp ../game/ui/Movie/DisplayList.cpp ../game/ui/Movie/Text.cpp ../game/ui/Movie/Tessellation.cpp)
    target_include_directories(movie_startup_checks PRIVATE ..)
    target_compile_features(movie_startup_checks PRIVATE cxx_std_17)
    add_test(NAME movie_startup COMMAND movie_startup_checks)
    add_executable(movie_script movie_script.cpp ../game/ui/Movie/Tutorial.cpp ../game/ui/Movie/SelectionBox.cpp ../game/ui/Movie/SettingsStore.cpp ../game/ui/Movie/Startup.cpp ../game/ui/Movie/Scene.cpp ../game/ui/Movie/DisplayList.cpp ../game/ui/Movie/ScalingGrid.cpp ../game/ui/Movie/Text.cpp ../game/ui/Movie/Tessellation.cpp ../game/ui/Movie/Assets.cpp ../game/ui/Movie/Requirements.cpp)
    target_include_directories(movie_script PRIVATE .. ../3rdParty)
    target_compile_features(movie_script PRIVATE cxx_std_17)
    add_test(NAME movie_script COMMAND movie_script)
    add_executable(movie_runtime movie_runtime.cpp ../game/ui/Movie/Startup.cpp ../game/ui/Movie/Scene.cpp ../game/ui/Movie/DisplayList.cpp ../game/ui/Movie/ScalingGrid.cpp ../game/ui/Movie/Text.cpp ../game/ui/Movie/Tessellation.cpp ../game/ui/Movie/RasterPreview.cpp)
    target_include_directories(movie_runtime PRIVATE ..)
    target_compile_features(movie_runtime PRIVATE cxx_std_17)
    add_test(NAME movie_runtime COMMAND movie_runtime)
    if(MSVC)
        target_compile_options(movie_display PRIVATE /EHsc)
        target_compile_options(movie_inspect PRIVATE /EHsc)
        target_compile_options(movie_render PRIVATE /EHsc)
        target_compile_options(movie_assets PRIVATE /EHsc)
        target_compile_options(movie_startup_checks PRIVATE /EHsc)
        target_compile_options(movie_runtime PRIVATE /EHsc)
        target_compile_options(movie_script PRIVATE /EHsc)
    endif()
    if(NOT WIN32)
        message(FATAL_ERROR "Archive timing harness requires Windows QPC")
    endif()
    add_executable(resource_checks resource.cpp ../3rdParty/miniz/miniz.c $<TARGET_OBJECTS:libdeflate>)
    target_include_directories(resource_checks PRIVATE .. ../3rdParty)
    target_compile_features(resource_checks PRIVATE cxx_std_17)
    add_test(NAME resource_layout COMMAND resource_checks)
    add_executable(dtp_checks dtp.cpp ../game/PlayerControls.cpp $<TARGET_OBJECTS:libdeflate>
        ../cdcResource/DTPDataSection.cpp ../cdcResource/DTPTypes.cpp ../cdcSound/CinematicCues.cpp
        ../cdcResource/GenericSection.cpp ../cdcSound/SoundConvert.cpp)
    target_include_directories(dtp_checks PRIVATE .. ../3rdParty ../eventually_generated backend_config)
    target_compile_features(dtp_checks PRIVATE cxx_std_20)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(dtp_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME dtp_layout COMMAND dtp_checks)
    add_executable(section_checks sections.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(section_checks PRIVATE .. ../3rdParty)
    target_compile_features(section_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        target_sources(section_checks PRIVATE ../cdcResource/DRMIndex.cpp)
    endif()
    add_executable(queue_checks queue.cpp $<TARGET_OBJECTS:libdeflate>
        ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp
        ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/DRMIndex.cpp ../cdcSound/SoundConvert.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp
        ../cdcSys/Assert.cpp)
    target_include_directories(queue_checks PRIVATE .. ../3rdParty ../eventually_generated)
    target_compile_features(queue_checks PRIVATE cxx_std_17)
    add_test(NAME resource_queue COMMAND queue_checks)
    set_tests_properties(resource_queue PROPERTIES TIMEOUT 20)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(queue_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME section_lifetime COMMAND section_checks)
    add_executable(object_checks object.cpp $<TARGET_OBJECTS:libdeflate>
        ../cdcObjects/ObjectTracker.cpp ../cdcObjects/UberObjectConvert.cpp ../cdcResource/ObjectSection.cpp ../cdcResource/CharacterData.cpp ../cdcAnim/FaceFx.cpp ../cdcAnim/AnimConvert.cpp
        ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp
        ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/DRMIndex.cpp ../cdcSound/SoundConvert.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp
        ../cdcSys/Assert.cpp)
    target_include_directories(object_checks PRIVATE .. ../3rdParty ../eventually_generated)
    target_compile_features(object_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(object_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME object_construct COMMAND object_checks)
    set_tests_properties(object_construct PROPERTIES TIMEOUT 20)
    add_executable(range_checks ranges.cpp ../cdcRender/RangeAllocator.cpp)
    target_include_directories(range_checks PRIVATE .. ../cdcRender)
    target_compile_features(range_checks PRIVATE cxx_std_20)
    add_test(NAME range_allocator COMMAND range_checks)
    set_tests_properties(range_allocator PROPERTIES TIMEOUT 60)
    add_executable(mesh_checks mesh.cpp $<TARGET_OBJECTS:libdeflate> ../cdcRender/MeshData.cpp
        ../cdcRender/RenderResource.cpp ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(mesh_checks PRIVATE .. ../3rdParty)
    target_compile_features(mesh_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(mesh_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME mesh_layout COMMAND mesh_checks)
    add_executable(terrain_checks terrain.cpp $<TARGET_OBJECTS:libdeflate> ../cdcRender/TerrainConvert.cpp
        ../cdcRender/RenderResource.cpp ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(terrain_checks PRIVATE .. ../3rdParty)
    target_compile_features(terrain_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(terrain_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME terrain_layout COMMAND terrain_checks)
    add_executable(material_checks material.cpp $<TARGET_OBJECTS:libdeflate> ../cdcRender/MaterialConvert.cpp
        ../cdcRender/RenderResource.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(material_checks PRIVATE .. ../3rdParty)
    target_compile_features(material_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(material_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME material_layout COMMAND material_checks)
    # Objectives and missions of the engine, used by the script methods
    add_executable(native_checks natives.cpp $<TARGET_OBJECTS:libdeflate> ../cdcSound/SoundGroups.cpp ../cdcSound/SoundRooms.cpp ../game/script/game/NativeMethods.cpp
        ../game/ObjectiveManager.cpp ../game/DX3Player.cpp ../game/Actor/EnergySystem.cpp ../game/Actor/HealthSystem.cpp ../game/Actor/HealthUpdate.cpp ../game/PlayerAugmentations.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/DTPTypes.cpp ../cdcSound/CinematicCues.cpp
        ../cdcResource/GenericSection.cpp ../cdcSound/SoundConvert.cpp ../cdcScript/GarbageCollector.cpp
        ../cdcScript/GCObject.cpp ../cdcSys/Assert.cpp)
    set(script_runtime ../cdcScript/ScriptObject.cpp ../cdcScript/ScriptExec.cpp ../cdcScript/ScriptList.cpp ../cdcScript/ScriptStorage.cpp
        ../cdcScript/NativeValues.cpp ../cdcScript/NativeFunctions.cpp ../cdcScript/ScriptDataCursor.cpp ../cdcScript/ByteCodeNames.cpp)
    add_executable(script_checks script.cpp $<TARGET_OBJECTS:libdeflate> ../cdcResource/ScriptSection.cpp
        ../cdcScript/ScriptConvert.cpp ../cdcScript/ScriptType.cpp ../cdcScript/ScriptManager.cpp
        ../cdcScript/DataType.cpp ../cdcSound/SoundConvert.cpp
        ../cdcScript/PackageBinaryLoader.cpp ../cdcScript/DataType.cpp ../cdcSys/RCObject.cpp
        ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ${script_runtime} ../cdcSys/Assert.cpp
        ../cdcResource/GenericSection.cpp)
    # Runs synthetic bytecode with the engine's interpreter
    add_executable(script_exec scriptexec.cpp $<TARGET_OBJECTS:libdeflate> ../cdcResource/ScriptSection.cpp
        ../cdcScript/ScriptConvert.cpp ../cdcScript/ScriptType.cpp ../cdcScript/ScriptManager.cpp
        ../cdcScript/DataType.cpp ../cdcSound/SoundConvert.cpp ../cdcScript/PackageBinaryLoader.cpp
        ../cdcSys/RCObject.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ${script_runtime}
        ../cdcSys/Assert.cpp ../cdcResource/GenericSection.cpp)
    # Anchors, markers and sounds of scripts, with sounds on the silent audio device
    add_executable(value_checks gamevalues.cpp ../game/Weapon/Weapon.cpp $<TARGET_OBJECTS:libdeflate> ../game/script/game/NsUberObjectBase.cpp ../cdcObjects/UberObjectState.cpp ../game/script/game/Anchor.cpp ../game/script/game/GameValues.cpp
        ../game/script/game/NtSound.cpp ../game/script/game/NtCinematic.cpp ../game/Cinematic.cpp ../game/script/game/NtMusic.cpp ../cdcWorld/InstanceMarkers.cpp
        ../game/script/game/NtSmartScript.cpp ../cdcWorld/GameTracker.cpp ../game/script/game/NtSticky.cpp ../game/script/game/NsActor.cpp ../game/script/game/NsController.cpp ../game/GameState.cpp ../cdcSound/SoundGroups.cpp ../cdcSound/SoundRooms.cpp ../game/DX3Player.cpp ../game/Actor/HealthSystem.cpp ../game/Actor/HealthUpdate.cpp ../game/PlayerAugmentations.cpp ../game/PlayerState.cpp ../game/Actor/EnergySystem.cpp ../game/Actor/AugmentationSystem.cpp ../game/ObjectiveManager.cpp ../cdcResource/DTPTypes.cpp ../cdcSound/CinematicCues.cpp
        ../cdcWorld/CollisionWorld.cpp ../cdcWorld/CollisionData.cpp ../cdcCollide/Collide.cpp ../game/script/game/NtActorSensor.cpp ../game/script/game/NtTutorial.cpp ../game/script/game/NtClock.cpp ../game/script/game/NsDeadBody.cpp ../game/script/game/NsTriggerVolume.cpp
        ../cdcSound/SoundPlex.cpp ../cdcSound/SoundPlexAssignment.cpp ../cdcSound/SoundPlexChoiceList.cpp ../cdcSound/SoundPlexStitching.cpp ../cdcSound/SoundPlexWave.cpp
        ../cdcSound/Sound.cpp ../cdcSound/SoundOwner.cpp ../cdcSound/Sample.cpp ../cdcSound/Voice.cpp ../cdcSound/snd.cpp
        ../cdcSound/SilentAudioDevice.cpp ../cdcSound/Microphone.cpp ../cdcSound/RingBuffer.cpp ../cdcResource/WaveSection.cpp ../cdcMath/Math.cpp
        ../cdcResource/DTPDataSection.cpp ../cdcResource/ScriptSection.cpp ../cdcScript/ScriptConvert.cpp ../cdcScript/ScriptType.cpp
        ../cdcScript/ScriptManager.cpp ../cdcScript/DataType.cpp ../cdcSound/SoundConvert.cpp ../cdcScript/PackageBinaryLoader.cpp
        ../cdcSys/RCObject.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ${script_runtime}
        ../cdcSys/Assert.cpp ../cdcResource/GenericSection.cpp)
    # States of uber objects from the serialized properties
    add_executable(uber_checks uber.cpp $<TARGET_OBJECTS:libdeflate> ../cdcObjects/Highlight.cpp ../cdcObjects/UberObjectState.cpp ../cdcObjects/ObjectScreen.cpp ../cdcObjects/SectionMotion.cpp
        ../cdcObjects/UberObjectConvert.cpp ../cdcResource/GenericSection.cpp ../cdcObjects/SectionPlace.cpp
        ../cdcWorld/InstanceMarkers.cpp ../cdcMath/Math.cpp)
    # Lines and moving bodies against meshes and shapes
    add_executable(process_checks process.cpp ../cdcWorld/InstanceProcess.cpp ../cdcWorld/InstanceManager.cpp ../cdcObjects/ObjectComponent.cpp
        ../cdcMath/Math.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ../cdcSys/Assert.cpp)
    add_test(NAME object_process COMMAND process_checks)
    add_executable(collide_checks collide.cpp ../cdcCollide/Collide.cpp ../cdcCollide/Walk.cpp)
    add_test(NAME collision COMMAND collide_checks)
    # Finding a way, following it, and falling over
    # Colors and rotations of lights over time
    add_executable(light_checks lights.cpp ../game/LightAnimation.cpp ../game/PackedVector.cpp ../cdcMath/Math.cpp)
    add_test(NAME light_animations COMMAND light_checks)
    add_executable(movement_checks movement.cpp cover.cpp ../game/Actor/Cover.cpp ../cdcCollide/NavMesh.cpp ../game/Actor/Patrol.cpp ../game/Actor/PathFollower.cpp ../game/Actor/OccupationPlace.cpp ../cdcAnim/BodyFall.cpp ../cdcAnim/Ragdoll.cpp ../cdcAnim/RagdollSimulation.cpp ../cdcCollide/Collide.cpp ../cdcMath/Math.cpp)
    add_test(NAME movement COMMAND movement_checks)
    add_executable(ragdoll_checks ragdoll.cpp ../cdcAnim/Ragdoll.cpp ../cdcAnim/RagdollSimulation.cpp ../cdcCollide/Collide.cpp ../cdcMath/Math.cpp)
    add_test(NAME ragdoll COMMAND ragdoll_checks)
    set_tests_properties(ragdoll PROPERTIES TIMEOUT 60)
    # The same with people, corpses, convex hulls and moving instances
    add_executable(collision_world_checks collisionworld.cpp $<TARGET_OBJECTS:libdeflate> ../cdcWorld/CollisionWorld.cpp ../cdcWorld/CollisionData.cpp
        ../cdcCollide/Collide.cpp ../cdcCollide/Walk.cpp ../cdcMath/Math.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp
        ../cdcSys/Assert.cpp ../cdcResource/GenericSection.cpp)
    add_test(NAME collision_world COMMAND collision_world_checks)
    set_tests_properties(collision_world PROPERTIES TIMEOUT 60)
    set_tests_properties(collision PROPERTIES TIMEOUT 60)
    add_executable(gc_checks gc.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ../cdcSys/Assert.cpp)
    # The engine's animation node decodes what the section handler loads.
    add_executable(anim_checks anim.cpp $<TARGET_OBJECTS:libdeflate> ../cdcResource/AnimationSection.cpp
        ../cdcAnim/AnimConvert.cpp ../cdcAnim/AnimGraph.cpp ../cdcAnim/AnimNodes/AnimAdditiveNode.cpp ../cdcAnim/AnimDecoder.cpp ../cdcAnim/AnimFragment.cpp ../cdcAnim/AnimPipelineNode.cpp
        ../cdcAnim/AnimPose.cpp ../cdcAnim/AnimPoseNode.cpp ../cdcAnim/AnimNodes/AnimFragmentNode.cpp ../cdcAnim/AnimNodes/AnimGraphFragmentNode.cpp
        ../cdcAnim/AnimComponentV2.cpp ../cdcMath/MathUtil.cpp ../cdcAnim/AnimGraphGame.cpp ../cdcAnim/AnimGraphRun.cpp ../cdcAnim/AnimInterpNode.cpp ../cdcAnim/AnimStateGraph.cpp ../cdcAnim/AnimNodes/AnimCrouchNode.cpp ../cdcAnim/AnimNodes/AnimMovementNode.cpp ../cdcAnim/AnimNodes/AnimOccupationNode.cpp ../cdcResource/OccupationData.cpp ../cdcAnim/BodyFall.cpp ../cdcAnim/Ragdoll.cpp ../cdcAnim/RagdollSimulation.cpp ../cdcCollide/Collide.cpp ../game/Animation/AnimNodes/AnimAdditiveLookAtNode.cpp ../cdcAnim/FaceFx.cpp ../cdcAnim/AnimNodes/AnimFaceFxNode.cpp ../cdcResource/CharacterData.cpp ../game/Actor/Barks.cpp ../game/Actor/LookAtPlayer.cpp ../cdcKit/Animation/anitracker.cpp
        ../cdcMath/Math.cpp ../cdcSys/Assert.cpp ../cdcResource/GenericSection.cpp)
    # Faces that speak, what they speak, and where both come from
    add_executable(face_checks faces.cpp $<TARGET_OBJECTS:libdeflate> ../cdcAnim/FaceFx.cpp ../cdcResource/CharacterData.cpp
        ../cdcSound/StreamSegments.cpp ../game/Actor/Barks.cpp ../cdcResource/GenericSection.cpp)
    add_executable(health_checks health.cpp ../game/Actor/EnergySystem.cpp ../game/Actor/HealthSystem.cpp $<TARGET_OBJECTS:libdeflate> ../cdcAnim/FaceFx.cpp ../cdcResource/CharacterData.cpp
        ../cdcSound/StreamSegments.cpp ../game/Actor/Barks.cpp ../cdcResource/GenericSection.cpp)
    add_executable(weapon_checks weapon.cpp ../game/Weapon/Weapon.cpp ../game/Weapon/WeaponMotion.cpp ../game/Weapon/ArmsMovement.cpp ../game/Weapon/EyeMovement.cpp ../game/Weapon/BulletMarks.cpp ../game/Weapon/CameraShakes.cpp ../game/Weapon/HitParticles.cpp ../cdcAnim/PoseMatrices.cpp ../cdcMath/Math.cpp ../cdcMath/MathUtil.cpp ../game/Actor/BodyParts.cpp ../game/Actor/HealthSystem.cpp $<TARGET_OBJECTS:libdeflate> ../cdcAnim/FaceFx.cpp ../cdcResource/CharacterData.cpp
        ../cdcSound/StreamSegments.cpp ../game/Actor/Barks.cpp ../cdcResource/GenericSection.cpp)
    # What hostile people see and when they notice it
    add_executable(enemy_checks enemies.cpp ../game/AI/Awareness.cpp ../game/AI/BurstFire.cpp ../game/AI/CoverChoice.cpp ../game/Weapon/Weapon.cpp ../cdcMath/Math.cpp ../cdcMath/MathUtil.cpp ../game/Actor/BodyParts.cpp ../game/Actor/HealthSystem.cpp $<TARGET_OBJECTS:libdeflate> ../cdcAnim/FaceFx.cpp ../cdcResource/CharacterData.cpp
        ../cdcSound/StreamSegments.cpp ../game/Actor/Barks.cpp ../cdcResource/GenericSection.cpp)
    # Sequencer graphs from serialized data, run with a stand-in for the game
    add_executable(sequencer_checks sequencer.cpp $<TARGET_OBJECTS:libdeflate> ../cdcResource/SequencerData.cpp ../game/Sequencer.cpp
        ../cdcResource/GenericSection.cpp)
    # Conversations and briefings, the same way
    add_executable(conversation_checks conversation.cpp $<TARGET_OBJECTS:libdeflate> ../cdcResource/ConversationData.cpp ../game/Conversation.cpp
        ../cdcResource/GenericSection.cpp)
    add_executable(subtitle_checks subtitles.cpp ../game/Subtitles.cpp)
    # The time of cinematics and what they tell
    add_executable(cinematic_checks cinematic.cpp ../game/Cinematic.cpp ../game/CinematicStream.cpp ../cdcMath/Math.cpp)
    # The camera in front of the screen of an object, and the mouse on it
    add_executable(screen_checks screen.cpp ../cdcObjects/ScreenView.cpp ../cdcRender/MeshTriangles.cpp ../game/CinematicStream.cpp ../cdcMath/Math.cpp)
    add_executable(intro_checks intro.cpp $<TARGET_OBJECTS:libdeflate> ../cdcWorld/IntroExtraDataConvert.cpp ../cdcResource/GenericSection.cpp
        ../cdcResource/DTPDataSection.cpp ../cdcResource/DTPTypes.cpp ../cdcSound/CinematicCues.cpp ../cdcSound/SoundConvert.cpp)
    target_compile_features(intro_checks PRIVATE cxx_std_20)
    # The engine's cell group searches what the converter builds.
    add_executable(scene_checks scene.cpp $<TARGET_OBJECTS:libdeflate> ../cdcScene/SceneConvert.cpp
        ../cdcScene/CookedBSP.cpp ../cdcScene/SceneCell.cpp ../cdcScene/SceneCellContainer.cpp
        ../cdcScene/SceneCellGroup.cpp ../cdcMath/Math.cpp ../cdcResource/GenericSection.cpp)
    # Sounds and markers are played by the engine on the silent audio device.
    add_executable(sound_checks sound.cpp $<TARGET_OBJECTS:libdeflate> ../cdcSound/CinematicCues.cpp ../cdcSound/SoundConvert.cpp ../cdcSound/StreamSegments.cpp
        ../cdcSound/SfxMarkerConvert.cpp ../cdcSound/SoundPlex.cpp ../cdcSound/SoundPlexAssignment.cpp
        ../cdcSound/SoundPlexChoiceList.cpp ../cdcSound/SoundPlexStitching.cpp ../cdcSound/SoundPlexWave.cpp ../cdcSound/Sound.cpp ../cdcSound/SoundOwner.cpp ../cdcSound/SoundComponent.cpp
        ../cdcSound/Sample.cpp ../cdcSound/SoundGroups.cpp ../cdcSound/SoundRooms.cpp ../cdcSound/Voice.cpp ../cdcSound/snd.cpp ../cdcSound/SilentAudioDevice.cpp ../cdcSound/sfxmarker.cpp
        ../cdcSound/Microphone.cpp ../cdcSound/RingBuffer.cpp ../cdcLocale/localstr.cpp
        ../cdcResource/WaveSection.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/GenericSection.cpp
        ../cdcMath/Math.cpp ../cdcSys/RCObject.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ../cdcSys/Assert.cpp
        ../cdcFile/HackFileSystem.cpp)
    # stream.cpp loads units from files. The scene and instances are stand-ins.
    add_executable(level_checks level.cpp $<TARGET_OBJECTS:libdeflate> ../cdcWorld/LevelConvert.cpp ../cdcWorld/WaypointConvert.cpp ../cdcWorld/IntroExtraDataConvert.cpp ../cdcWorld/stream.cpp
        ../cdcWorld/Scenario.cpp ../game/script/game/NsScenario.cpp ../cdcResource/DTPTypes.cpp ../cdcSound/CinematicCues.cpp
        ../postprocessing/ActiveSetConvert.cpp ../cdcScene/SceneConvert.cpp ../cdcSound/SfxMarkerConvert.cpp
        ../cdcSound/SoundConvert.cpp ../cdcSound/SoundRooms.cpp ../cdcObjects/ObjectManager.cpp ../cdcObjects/ObjectTracker.cpp
        ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp ../cdcResource/DRMIndex.cpp
        ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp ../cdcSys/Assert.cpp
        ../cdcResource/ScriptSection.cpp ../cdcScript/ScriptConvert.cpp ../cdcScript/ScriptType.cpp
        ../cdcScript/ScriptManager.cpp ../cdcScript/DataType.cpp ../cdcScript/PackageBinaryLoader.cpp ../cdcSys/RCObject.cpp
        ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp ${script_runtime})
    # The objects loaded at startup, read by the engine's own users of them
    add_executable(global_checks globals.cpp $<TARGET_OBJECTS:libdeflate> ../cdcSound/SoundGroups.cpp ../cdcSound/SoundRooms.cpp ../game/GlobalData.cpp ../game/GlobalParamManager.cpp
        ../game/PackedVector.cpp ../game/Actor/AugmentationSystem.cpp ../game/ui/Scaleform/ScaleformManager.cpp
        ../postprocessing/ActiveSetConvert.cpp ../postprocessing/VarPassTexConvert.cpp
        ../cdcObjects/ObjectManager.cpp ../cdcObjects/ObjectTracker.cpp ../cdcObjects/UberObjectConvert.cpp ../cdcSound/SoundConvert.cpp
        ../cdcResource/ObjectSection.cpp ../cdcResource/CharacterData.cpp ../cdcAnim/FaceFx.cpp ../cdcAnim/AnimConvert.cpp ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp
        ../cdcResource/DRMIndex.cpp ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp ../cdcMath/Math.cpp ../cdcSys/Assert.cpp)
    set(audio_sources audio.cpp $<TARGET_OBJECTS:libdeflate> ../cdcSound/SoundGroups.cpp ../cdcSound/SoundRooms.cpp ../cdcResource/GenericSection.cpp ../cdcSys/Assert.cpp ../cdcSound/Sample.cpp ../cdcSound/Voice.cpp ../cdcSound/snd.cpp
        ../cdcSound/SilentAudioDevice.cpp ../cdcSound/MiniaudioDevice.cpp ../cdcSound/SoundBank.cpp
        ../cdcSound/Microphone.cpp ../cdcMath/Math.cpp)
    find_package(Threads REQUIRED)
    add_executable(audio_checks ${audio_sources})
    # Parses sound banks, valid and damaged ones
    add_executable(sound_bank soundbank.cpp ../cdcSound/SoundBank.cpp)
    set(audio_targets audio_checks sound_bank)
    # The reference library. It needs no audio hardware here, since it renders without output.
    if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(fmod "${CMAKE_CURRENT_SOURCE_DIR}/../3rdParty/fmod")
        add_executable(audio_fmod ${audio_sources} ../cdcSound/FmodAudioDevice.cpp)
        target_compile_definitions(audio_fmod PRIVATE ICARUS_FMOD)
        target_link_libraries(audio_fmod PRIVATE "${fmod}/fmodex_vc.lib")
        add_custom_command(TARGET audio_fmod POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${fmod}/fmodex.dll" "$<TARGET_FILE_DIR:audio_fmod>")
        list(APPEND audio_targets audio_fmod)
    endif()
    foreach(target process_checks light_checks collide_checks movement_checks ragdoll_checks collision_world_checks native_checks value_checks face_checks health_checks weapon_checks enemy_checks sequencer_checks conversation_checks cinematic_checks screen_checks subtitle_checks uber_checks script_checks script_exec gc_checks anim_checks intro_checks scene_checks sound_checks level_checks global_checks ${audio_targets})
        target_include_directories(${target} BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/backend_config" .. ../3rdParty ../eventually_generated)
        target_compile_features(${target} PRIVATE cxx_std_17)
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            target_compile_definitions(${target} PRIVATE ICARUS_NATIVE_RESOURCES)
        endif()
    endforeach()
    target_compile_features(scene_checks PRIVATE cxx_std_20)
    target_compile_features(anim_checks PRIVATE cxx_std_20)
    target_compile_features(native_checks PRIVATE cxx_std_20)
    target_compile_features(movement_checks PRIVATE cxx_std_20)
    target_compile_features(ragdoll_checks PRIVATE cxx_std_20)
    target_compile_features(weapon_checks PRIVATE cxx_std_20)
    target_compile_features(enemy_checks PRIVATE cxx_std_20)
    target_compile_features(sequencer_checks PRIVATE cxx_std_20)
    target_compile_features(conversation_checks PRIVATE cxx_std_20)
    target_compile_features(cinematic_checks PRIVATE cxx_std_20)
    target_compile_features(screen_checks PRIVATE cxx_std_20)
    target_compile_features(subtitle_checks PRIVATE cxx_std_20)
    target_compile_features(value_checks PRIVATE cxx_std_20)
    target_compile_features(process_checks PRIVATE cxx_std_20)
    target_compile_features(collision_world_checks PRIVATE cxx_std_20)
    target_compile_features(sound_checks PRIVATE cxx_std_20)
    target_compile_features(level_checks PRIVATE cxx_std_20)
    target_compile_features(global_checks PRIVATE cxx_std_20)
    foreach(target ${audio_targets})
        target_compile_features(${target} PRIVATE cxx_std_20)
        target_link_libraries(${target} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
        if(UNIX)
            target_link_libraries(${target} PRIVATE m)
        endif()
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES TIMEOUT 20)
    endforeach()
    if(TARGET audio_fmod)
        # Both mix the same sounds, the results are compared
        add_test(NAME audio_compare COMMAND audio_fmod compare 0 1)
        set_tests_properties(audio_compare PROPERTIES TIMEOUT 60)
    endif()
    # Not in CTest because it needs audio hardware: audio_checks output
    add_test(NAME script_layout COMMAND script_checks)
    add_test(NAME script_exec COMMAND script_exec)
    set_tests_properties(script_exec PROPERTIES TIMEOUT 20)
    add_test(NAME native_methods COMMAND native_checks)
    add_test(NAME game_values COMMAND value_checks)
    add_test(NAME uber_objects COMMAND uber_checks)
    set_tests_properties(uber_objects PROPERTIES TIMEOUT 20)
    add_test(NAME garbage_collection COMMAND gc_checks)
    set_tests_properties(garbage_collection PROPERTIES TIMEOUT 20)
    add_test(NAME anim_layout COMMAND anim_checks)
    add_test(NAME faces COMMAND face_checks)
    add_test(NAME health COMMAND health_checks)
    add_test(NAME weapon COMMAND weapon_checks)
    add_test(NAME enemies COMMAND enemy_checks)
    add_test(NAME sequencer COMMAND sequencer_checks)
    add_test(NAME conversation COMMAND conversation_checks)
    add_test(NAME cinematic COMMAND cinematic_checks)
    add_test(NAME device_screen COMMAND screen_checks)
    add_test(NAME subtitles COMMAND subtitle_checks)
    add_test(NAME intro_layout COMMAND intro_checks)
    add_test(NAME scene_layout COMMAND scene_checks)
    add_test(NAME sound_layout COMMAND sound_checks)
    add_test(NAME level_layout COMMAND level_checks)
    add_test(NAME global_layout COMMAND global_checks)
    set_tests_properties(global_layout PROPERTIES TIMEOUT 20)
    set_tests_properties(level_layout PROPERTIES TIMEOUT 20)
    set_tests_properties(sound_layout PROPERTIES TIMEOUT 20)
    # Measurement only, so not registered with CTest.
    add_executable(slot_storage slots.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(slot_storage PRIVATE .. ../3rdParty)
    target_compile_features(slot_storage PRIVATE cxx_std_17)
    add_executable(archive_checks archive.cpp)
    target_compile_features(archive_checks PRIVATE cxx_std_17)
    add_test(NAME archive COMMAND archive_checks)
    option(ICARUS_LOADER_TESTS "Exercise archive I/O with temporary files" ON)
    if(ICARUS_LOADER_TESTS)
        add_executable(archive_loader loader.cpp
            ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
            ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp
            ../cdcSys/Assert.cpp)
        target_include_directories(archive_loader PRIVATE ..)
        target_compile_features(archive_loader PRIVATE cxx_std_17)
        add_test(NAME archive_loader COMMAND archive_loader)
        set_tests_properties(archive_loader PROPERTIES TIMEOUT 20)
    endif()
    option(ICARUS_TRACY "Instrument archive benchmarks" OFF)
    if(ICARUS_TRACY)
        find_package(Tracy CONFIG REQUIRED)
        target_link_libraries(archive_checks PRIVATE Tracy::TracyClient)
        target_compile_definitions(archive_checks PRIVATE ICARUS_TRACY)
    endif()
endif()

if(ICARUS_RUST)
    if(NOT WIN32 OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM|arm|aarch" OR CMAKE_GENERATOR_PLATFORM MATCHES "ARM")
        message(FATAL_ERROR "Rust archive integration supports Windows x86 and x64")
    endif()
    find_program(CARGO cargo REQUIRED)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(cpu i686)
    elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(cpu x86_64)
    else()
        message(FATAL_ERROR "Cannot determine target pointer width")
    endif()
    if(MSVC)
        set(triple ${cpu}-pc-windows-msvc)
        set(lib icarus_resource.lib)
    else()
        set(triple ${cpu}-pc-windows-gnu)
        set(lib libicarus_resource.a)
    endif()
    set(out "${CMAKE_BINARY_DIR}/cargo")
    set(archive "${out}/${triple}/release/${lib}")
    add_custom_target(build_crc
        COMMAND "${CARGO}" build --locked --release --target ${triple}
                --target-dir "${out}" -p icarus-resource
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../rust"
        BYPRODUCTS "${archive}" VERBATIM)
    foreach(target dxhr archive_checks archive_loader queue_checks object_checks level_checks global_checks)
        if(TARGET ${target})
            add_dependencies(${target} build_crc)
            target_compile_definitions(${target} PRIVATE ICARUS_RUST)
            target_link_libraries(${target} PRIVATE "${archive}" ws2_32 userenv bcrypt ntdll advapi32)
        endif()
    endforeach()
endif()

if(ICARUS_TESTS AND WIN32)
    # The RHI with Vulkan. Skipped without a driver.
    file(GLOB rhi_sources CONFIGURE_DEPENDS ../rhi/*.cpp ../rhi/vulkan/*.cpp)
    add_library(rhi STATIC EXCLUDE_FROM_ALL ${rhi_sources})
    target_include_directories(rhi PUBLIC .. ../3rdParty/vulkan-headers)
    target_compile_features(rhi PUBLIC cxx_std_20)
    target_link_libraries(rhi PUBLIC dxbc-spirv)
    add_executable(vulkan_rhi vulkan_rhi.cpp)
    target_link_libraries(vulkan_rhi PRIVATE rhi user32 $<IF:$<BOOL:${MINGW}>,d3dcompiler_47,d3dcompiler>)
    add_test(NAME vulkan_rhi COMMAND vulkan_rhi)
    set_tests_properties(vulkan_rhi PROPERTIES SKIP_RETURN_CODE 77)
endif()

option(ICARUS_DX11_PROBE "Build standalone hardware DX11 readback test" OFF)
if(ICARUS_DX11_PROBE)
    if(MSVC)
        add_executable(display_adjust display_adjust.cpp ../game/ui/DisplayAdjustment.cpp)
        target_include_directories(display_adjust PRIVATE ..)
        target_compile_features(display_adjust PRIVATE cxx_std_20)
        target_compile_definitions(display_adjust PRIVATE ICARUS_DISPLAY_ADJUST_DX11=1)
        target_link_libraries(display_adjust PRIVATE d3d11 d3dcompiler)
        add_test(NAME display_adjust COMMAND display_adjust)
    endif()
    add_executable(dx11_triangle triangle.cpp)
    target_link_libraries(dx11_triangle PRIVATE d3d11 $<IF:$<BOOL:${MINGW}>,d3dcompiler_47,d3dcompiler>)
    add_test(NAME dx11_triangle COMMAND dx11_triangle)

    # The engine's DX11 backend without the game, linked lazily from a library.
    file(GLOB_RECURSE backend CONFIGURE_DEPENDS ../cdcRender/*.cpp)
    list(APPEND backend ../cdcMath/Math.cpp ../cdcSys/Assert.cpp)
    # Needs ImGui, and a stale file that the engine does not build either
    list(FILTER backend EXCLUDE REGEX "/(Inspector|PCDX11AsyncCreateResource)\\.cpp$")
    add_library(dx11_backend STATIC EXCLUDE_FROM_ALL ${backend})
    add_executable(dx11_resources dx11_resources.cpp $<TARGET_OBJECTS:libdeflate>
        ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    add_executable(dx11_draw dx11_draw.cpp ../game/ui/Dx11Overlay.cpp ../game/ui/DisplayAdjustment.cpp
        $<TARGET_OBJECTS:libdeflate> ../cdcResource/MaterialSection.cpp
        ../cdcResource/ShaderLibSection.cpp ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp
        ../cdcWorld/InstanceDrawable.cpp ../cdcWorld/CalcSkeleton.cpp ../game/DeferredRenderingObject.cpp
        ../game/LightAnimation.cpp ../cdcWorld/GameTracker.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/DTPTypes.cpp ../cdcSound/CinematicCues.cpp ../cdcSound/SoundConvert.cpp
        ../game/DistanceFade.cpp ../game/PackedVector.cpp ../cdcScript/GarbageCollector.cpp ../cdcScript/GCObject.cpp)
    foreach(target dx11_backend dx11_resources dx11_draw)
        target_include_directories(${target} BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/backend_config" .. ../3rdParty ../eventually_generated)
        target_compile_features(${target} PRIVATE cxx_std_20)
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            target_compile_definitions(${target} PRIVATE ICARUS_NATIVE_RESOURCES)
        endif()
    endforeach()
    target_link_libraries(dx11_draw PRIVATE $<IF:$<BOOL:${MINGW}>,d3dcompiler_47,d3dcompiler>)
    foreach(target dx11_resources dx11_draw)
        target_link_libraries(${target} PRIVATE dx11_backend d3d11 dxgi dxguid user32)
        add_test(NAME ${target} COMMAND ${target} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../res")
    endforeach()
endif()

