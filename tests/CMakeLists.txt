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

if(ICARUS_TESTS)
    if(NOT WIN32)
        message(FATAL_ERROR "Archive timing harness requires Windows QPC")
    endif()
    add_executable(resource_checks resource.cpp ../3rdParty/miniz/miniz.c)
    target_include_directories(resource_checks PRIVATE .. ../3rdParty)
    target_compile_features(resource_checks PRIVATE cxx_std_17)
    add_test(NAME resource_layout COMMAND resource_checks)
    add_executable(section_checks sections.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(section_checks PRIVATE .. ../3rdParty)
    target_compile_features(section_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
        target_sources(section_checks PRIVATE ../cdcResource/DRMIndex.cpp)
    endif()
    add_executable(queue_checks queue.cpp ../3rdParty/miniz/miniz.c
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
    add_executable(object_checks object.cpp ../3rdParty/miniz/miniz.c
        ../cdcObjects/ObjectTracker.cpp ../cdcResource/ObjectSection.cpp ../cdcAnim/AnimConvert.cpp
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
    add_executable(mesh_checks mesh.cpp ../3rdParty/miniz/miniz.c ../cdcRender/MeshData.cpp
        ../cdcRender/RenderResource.cpp ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(mesh_checks PRIVATE .. ../3rdParty)
    target_compile_features(mesh_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(mesh_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME mesh_layout COMMAND mesh_checks)
    add_executable(terrain_checks terrain.cpp ../3rdParty/miniz/miniz.c ../cdcRender/TerrainConvert.cpp
        ../cdcRender/RenderResource.cpp ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(terrain_checks PRIVATE .. ../3rdParty)
    target_compile_features(terrain_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(terrain_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME terrain_layout COMMAND terrain_checks)
    add_executable(material_checks material.cpp ../3rdParty/miniz/miniz.c ../cdcRender/MaterialConvert.cpp
        ../cdcRender/RenderResource.cpp ../cdcResource/GenericSection.cpp)
    target_include_directories(material_checks PRIVATE .. ../3rdParty)
    target_compile_features(material_checks PRIVATE cxx_std_17)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(material_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME material_layout COMMAND material_checks)
    add_executable(script_checks script.cpp ../3rdParty/miniz/miniz.c ../cdcResource/ScriptSection.cpp
        ../cdcScript/ScriptConvert.cpp ../cdcScript/ScriptType.cpp ../cdcScript/ScriptManager.cpp
        ../cdcScript/PackageBinaryLoader.cpp ../cdcScript/DataType.cpp ../cdcSys/RCObject.cpp
        ../cdcResource/GenericSection.cpp)
    # The engine's animation node decodes what the section handler loads.
    add_executable(anim_checks anim.cpp ../3rdParty/miniz/miniz.c ../cdcResource/AnimationSection.cpp
        ../cdcAnim/AnimConvert.cpp ../cdcAnim/AnimDecoder.cpp ../cdcAnim/AnimFragment.cpp ../cdcAnim/AnimPipelineNode.cpp
        ../cdcAnim/AnimPose.cpp ../cdcAnim/AnimNodes/AnimFragmentNode.cpp ../cdcKit/Animation/anitracker.cpp
        ../cdcMath/Math.cpp ../cdcSys/Assert.cpp ../cdcResource/GenericSection.cpp)
    add_executable(intro_checks intro.cpp ../3rdParty/miniz/miniz.c ../cdcWorld/IntroExtraDataConvert.cpp ../cdcResource/GenericSection.cpp)
    # The engine's cell group searches what the converter builds.
    add_executable(scene_checks scene.cpp ../3rdParty/miniz/miniz.c ../cdcScene/SceneConvert.cpp
        ../cdcScene/CookedBSP.cpp ../cdcScene/SceneCell.cpp ../cdcScene/SceneCellContainer.cpp
        ../cdcScene/SceneCellGroup.cpp ../cdcMath/Math.cpp ../cdcResource/GenericSection.cpp)
    # Sounds and markers are played by the engine on the silent audio device.
    add_executable(sound_checks sound.cpp ../3rdParty/miniz/miniz.c ../cdcSound/SoundConvert.cpp
        ../cdcSound/SfxMarkerConvert.cpp ../cdcSound/SoundPlex.cpp ../cdcSound/SoundPlexAssignment.cpp
        ../cdcSound/SoundPlexChoiceList.cpp ../cdcSound/SoundPlexWave.cpp ../cdcSound/Sound.cpp ../cdcSound/SoundOwner.cpp
        ../cdcSound/Sample.cpp ../cdcSound/Voice.cpp ../cdcSound/snd.cpp ../cdcSound/SilentAudioDevice.cpp ../cdcSound/sfxmarker.cpp
        ../cdcSound/Microphone.cpp ../cdcSound/RingBuffer.cpp ../cdcLocale/localstr.cpp
        ../cdcResource/WaveSection.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/GenericSection.cpp
        ../cdcMath/Math.cpp ../cdcSys/RCObject.cpp)
    # stream.cpp loads units from files. The scene and instances are stand-ins.
    add_executable(level_checks level.cpp ../3rdParty/miniz/miniz.c ../cdcWorld/LevelConvert.cpp ../cdcWorld/IntroExtraDataConvert.cpp ../cdcWorld/stream.cpp
        ../postprocessing/ActiveSetConvert.cpp ../cdcScene/SceneConvert.cpp ../cdcSound/SfxMarkerConvert.cpp
        ../cdcSound/SoundConvert.cpp ../cdcObjects/ObjectManager.cpp ../cdcObjects/ObjectTracker.cpp
        ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp ../cdcResource/DRMIndex.cpp
        ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp ../cdcSys/Assert.cpp)
    # The objects loaded at startup, read by the engine's own users of them
    add_executable(global_checks globals.cpp ../3rdParty/miniz/miniz.c ../game/GlobalData.cpp ../game/GlobalParamManager.cpp
        ../game/PackedVector.cpp ../game/Actor/AugmentationSystem.cpp ../game/ui/Scaleform/ScaleformManager.cpp
        ../postprocessing/ActiveSetConvert.cpp ../postprocessing/VarPassTexConvert.cpp
        ../cdcObjects/ObjectManager.cpp ../cdcObjects/ObjectTracker.cpp ../cdcSound/SoundConvert.cpp
        ../cdcResource/ObjectSection.cpp ../cdcAnim/AnimConvert.cpp ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp
        ../cdcResource/DRMIndex.cpp ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp ../cdcMath/Math.cpp ../cdcSys/Assert.cpp)
    set(audio_sources audio.cpp ../cdcSound/Sample.cpp ../cdcSound/Voice.cpp ../cdcSound/snd.cpp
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
    foreach(target script_checks anim_checks intro_checks scene_checks sound_checks level_checks global_checks ${audio_targets})
        target_include_directories(${target} BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/backend_config" .. ../3rdParty ../eventually_generated)
        target_compile_features(${target} PRIVATE cxx_std_17)
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            target_compile_definitions(${target} PRIVATE ICARUS_NATIVE_RESOURCES)
        endif()
    endforeach()
    target_compile_features(scene_checks PRIVATE cxx_std_20)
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
    add_test(NAME anim_layout COMMAND anim_checks)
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

option(ICARUS_DX11_PROBE "Build standalone hardware DX11 readback test" OFF)
if(ICARUS_DX11_PROBE)
    add_executable(dx11_triangle triangle.cpp)
    target_link_libraries(dx11_triangle PRIVATE d3d11 $<IF:$<BOOL:${MINGW}>,d3dcompiler_47,d3dcompiler>)
    add_test(NAME dx11_triangle COMMAND dx11_triangle)

    # The engine's DX11 backend without the game, linked lazily from a library.
    file(GLOB_RECURSE backend CONFIGURE_DEPENDS ../cdcRender/*.cpp)
    list(APPEND backend ../cdcMath/Math.cpp ../cdcSys/Assert.cpp)
    # Needs ImGui, and a stale file that the engine does not build either
    list(FILTER backend EXCLUDE REGEX "/(Inspector|PCDX11AsyncCreateResource)\\.cpp$")
    add_library(dx11_backend STATIC EXCLUDE_FROM_ALL ${backend})
    add_executable(dx11_resources dx11_resources.cpp ../3rdParty/miniz/miniz.c
        ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    add_executable(dx11_draw dx11_draw.cpp ../3rdParty/miniz/miniz.c ../cdcResource/MaterialSection.cpp
        ../cdcResource/ShaderLibSection.cpp ../cdcResource/RenderResourceSection.cpp ../cdcResource/GenericSection.cpp)
    foreach(target dx11_backend dx11_resources dx11_draw)
        target_include_directories(${target} BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/backend_config" .. ../3rdParty)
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

