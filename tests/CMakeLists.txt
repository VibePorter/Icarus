cmake_minimum_required(VERSION 3.20)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(ArchiveChecks LANGUAGES C CXX)
    enable_testing()
    set(ICARUS_TESTS ON)
    option(ICARUS_RUST "Compare Rust with C++" OFF)
endif()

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
        ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/DRMIndex.cpp
        ../cdcFile/ArchiveFileSystem.cpp ../cdcFile/FileSystemLayer.cpp
        ../cdcFile/FileUserBufferReceiver.cpp ../cdcFile/HackFileSystem.cpp
        ../cdcSys/Assert.cpp)
    target_include_directories(queue_checks PRIVATE .. ../3rdParty)
    target_compile_features(queue_checks PRIVATE cxx_std_17)
    add_test(NAME resource_queue COMMAND queue_checks)
    set_tests_properties(resource_queue PROPERTIES TIMEOUT 20)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_compile_definitions(queue_checks PRIVATE ICARUS_NATIVE_RESOURCES)
    endif()
    add_test(NAME section_lifetime COMMAND section_checks)
    add_executable(object_checks object.cpp ../3rdParty/miniz/miniz.c
        ../cdcObjects/ObjectTracker.cpp ../cdcResource/ObjectSection.cpp
        ../cdcResource/ResolveObject.cpp ../cdcResource/ResolveReceiver.cpp
        ../cdcResource/GenericSection.cpp ../cdcResource/DTPDataSection.cpp ../cdcResource/DRMIndex.cpp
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
    foreach(target dxhr archive_checks archive_loader queue_checks object_checks)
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
endif()

