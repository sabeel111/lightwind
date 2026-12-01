cmake_minimum_required(VERSION 3.25)
project(lightwind LANGUAGES CXX)

set(LW_SANITIZE "" CACHE STRING "Sanitizers for this build, such as address,undefined")
option(LW_LTO "Compile across translation units" OFF)

find_package(Vulkan REQUIRED)
find_program(SLANGC slangc REQUIRED)

# Every Lightwind target builds with these settings, including planted bugs.
add_library(lw_flags INTERFACE)
target_compile_features(lw_flags INTERFACE cxx_std_20)
target_compile_options(lw_flags INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror
    -fno-exceptions -fno-rtti)
if(LW_SANITIZE)
    target_compile_options(lw_flags INTERFACE
        -fsanitize=${LW_SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(lw_flags INTERFACE -fsanitize=${LW_SANITIZE})
endif()
if(LW_LTO)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

if(WIN32)
    set(LW_PLATFORM windows)
else()
    set(LW_PLATFORM linux)
endif()
find_package(Threads REQUIRED)
add_library(lw_core STATIC engine/core/handle.cpp engine/core/jobs.cpp engine/core/memory.cpp engine/core/platform_${LW_PLATFORM}.cpp
    engine/core/safety.cpp)
target_include_directories(lw_core PUBLIC engine)
target_link_libraries(lw_core PUBLIC lw_flags Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(lw_core PUBLIC psapi)
endif()

add_library(lw_gpu STATIC engine/gpu/device.cpp engine/gpu/memory.cpp)
target_include_directories(lw_gpu PUBLIC engine)
target_link_libraries(lw_gpu PUBLIC lw_core Vulkan::Vulkan)

# Compile a Slang shader into a header holding its SPIR-V. Warning 39001 is about two
# views of one bindless table, which is intended.
file(GLOB LW_SHADER_LIBRARIES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/engine/shaders/common.slang
    ${PROJECT_SOURCE_DIR}/engine/shaders/sky.slang
    ${PROJECT_SOURCE_DIR}/engine/shaders/light.slang ${PROJECT_SOURCE_DIR}/engine/shaders/objects.slang)
function(lw_shader target name stage)
    set(src ${PROJECT_SOURCE_DIR}/engine/shaders/${name}.slang)
    if(NOT EXISTS ${src})
        set(src ${PROJECT_SOURCE_DIR}/tests/${name}.slang)
    endif()
    set(out ${PROJECT_BINARY_DIR}/shaders/${name}.h)
    add_custom_command(OUTPUT ${out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/shaders
        COMMAND ${SLANGC} ${src} -target spirv -profile spirv_1_5 -entry main -stage ${stage}
                -default-image-format-unknown -warnings-disable 39001 -warnings-as-errors all
                -source-embed-style u32 -source-embed-name ${name}_spv -o ${out}
        DEPENDS ${src} ${LW_SHADER_LIBRARIES} VERBATIM)
    target_sources(${target} PRIVATE ${out})
    target_include_directories(${target} PRIVATE ${PROJECT_BINARY_DIR}/shaders)
endfunction()

add_library(lw_world STATIC engine/world/world.cpp)
target_link_libraries(lw_world PUBLIC lw_core)
# World generation is an offline step: fast in every build without sanitizers.
if(NOT LW_SANITIZE)
    target_compile_options(lw_world PRIVATE -O2)
endif()

# Jolt, pinned by the hash of its archive. Doubles: see wiki/plan-jobs-physics.md.
include(FetchContent)
set(DOUBLE_PRECISION ON)
set(INTERPROCEDURAL_OPTIMIZATION OFF)
set(OVERRIDE_CXX_FLAGS OFF)
set(GENERATE_DEBUG_SYMBOLS OFF)
set(ENABLE_OBJECT_STREAM OFF)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF)
set(ENABLE_INSTALL OFF)
set(JPH_USE_DX12 OFF)
set(JPH_USE_VK OFF)
set(JPH_USE_MTL OFF)
set(JPH_USE_CPU_COMPUTE OFF)
set(CPP_EXCEPTIONS_ENABLED OFF)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
FetchContent_Declare(Jolt
    URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.tar.gz
    URL_HASH SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
    DOWNLOAD_EXTRACT_TIMESTAMP ON SOURCE_SUBDIR Build SYSTEM)
set(FETCHCONTENT_BASE_DIR ${PROJECT_SOURCE_DIR}/build/fetched-${CMAKE_BUILD_TYPE}-${LW_SANITIZE})
FetchContent_MakeAvailable(Jolt)
target_compile_options(Jolt PRIVATE -w -O2)
if(LW_SANITIZE)
    target_compile_options(Jolt PRIVATE -fsanitize=${LW_SANITIZE} -fno-omit-frame-pointer)
endif()

add_library(lw_engine STATIC engine/render/engine.cpp engine/render/png.cpp engine/content/content.cpp
    engine/content/scene.cpp engine/game/host.cpp engine/objects/objects.cpp engine/objects/shapes.cpp engine/physics/physics.cpp
    engine/plugins/atmosphere.cpp engine/plugins/objects.cpp engine/plugins/parts.cpp engine/plugins/terrain.cpp engine/plugins/tonemap.cpp)
target_link_libraries(lw_engine PUBLIC lw_gpu lw_world PRIVATE Jolt)
foreach(name objects_cull sky_transmittance sky_multi sky_view sky_aerial tonemap terrain_shadow)
    lw_shader(lw_engine ${name} compute)
endforeach()
foreach(name sky_draw terrain objects_draw parts)
    lw_shader(lw_engine ${name}_vs vertex)
    lw_shader(lw_engine ${name}_ps fragment)
endforeach()

add_executable(lightwind apps/lightwind.cpp)
target_link_libraries(lightwind PRIVATE lw_engine)

# The window is optional: the engine itself is headless.
find_package(SDL3 QUIET)
if(SDL3_FOUND)
    add_executable(lightwind-view apps/view.cpp)
    target_link_libraries(lightwind-view PRIVATE lw_engine SDL3::SDL3)
else()
    message(STATUS "SDL3 not found: lightwind-view will not be built")
endif()

# Every directory in games/ is a game: one library, which sees only the interface.
file(GLOB LW_GAMES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/games/*/game.cpp)
foreach(source ${LW_GAMES})
    get_filename_component(directory ${source} DIRECTORY)
    get_filename_component(name ${directory} NAME)
    add_library(game_${name} MODULE ${source})
    configure_file(engine/game/game.h ${PROJECT_BINARY_DIR}/interface/game/game.h COPYONLY)
    target_include_directories(game_${name} PRIVATE ${PROJECT_BINARY_DIR}/interface)
    target_link_libraries(game_${name} PRIVATE lw_flags)
    set_target_properties(game_${name} PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden
        LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/games OUTPUT_NAME ${name})
endforeach()

add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE lw_core)

add_executable(test_jobs tests/test_jobs.cpp)
target_link_libraries(test_jobs PRIVATE lw_core)

add_executable(test_gpu tests/test_gpu.cpp)
target_link_libraries(test_gpu PRIVATE lw_gpu)
lw_shader(test_gpu fill compute)

add_executable(test_engine tests/test_engine.cpp)
target_link_libraries(test_engine PRIVATE lw_engine)

add_executable(test_objects tests/test_objects.cpp)
target_link_libraries(test_objects PRIVATE lw_engine)

add_executable(test_physics tests/test_physics.cpp)
target_link_libraries(test_physics PRIVATE lw_engine)

add_executable(bench_physics tests/bench_physics.cpp)
target_link_libraries(bench_physics PRIVATE lw_engine)

add_executable(bench tests/bench.cpp)
target_link_libraries(bench PRIVATE lw_engine)

add_executable(test_world tests/test_world.cpp)
target_link_libraries(test_world PRIVATE lw_engine)

# Planted bugs: ./check builds each one and requires that it is caught.
foreach(name arena memory undefined race warning validation)
    add_executable(planted_${name} EXCLUDE_FROM_ALL tests/planted/${name}.cpp)
    target_link_libraries(planted_${name} PRIVATE lw_flags)
endforeach()
target_link_libraries(planted_validation PRIVATE lw_gpu)
target_link_libraries(planted_arena PRIVATE lw_core)
