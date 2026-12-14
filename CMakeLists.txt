cmake_minimum_required(VERSION 3.21)
project(KadakuOpenWorld LANGUAGES C CXX)
if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "This game currently requires Windows and the MSVC toolchain (GDI/WIC/monitor integration).")
endif()
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
# Match the existing solution's optimized renderer/scene code in Debug too.
string(REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(GAME "${CMAKE_CURRENT_SOURCE_DIR}/BaseProject_SE/SimpleGame")
set(KIT "${CMAKE_CURRENT_SOURCE_DIR}/BaseProject_SE/Resource/LowPoly_Blender_Kit")
if(NOT EXISTS "${KIT}/Runtime/meshes.bin")
    message(FATAL_ERROR "Missing committed Resource cache. Restore Runtime/meshes.bin before building.")
endif()

# Everything is vendored: configuring/building never downloads dependencies.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build bundled libraries statically" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
add_subdirectory("${GAME}/ThirdParty/glfw-3.4" "vendor/glfw")
target_compile_options(glfw PRIVATE /O2 /utf-8)
add_library(GameGlew STATIC "${GAME}/ThirdParty/glew-2.1.0/src/glew.c")
target_include_directories(GameGlew PUBLIC "${GAME}/ThirdParty/glew-2.1.0/include")
target_compile_definitions(GameGlew PUBLIC GLEW_STATIC GLEW_NO_GLU)
target_compile_options(GameGlew PRIVATE /O2 /utf-8)
target_link_libraries(GameGlew PUBLIC opengl32)
add_library(GamePlatform STATIC "${GAME}/GameWindow.cpp")
target_include_directories(GamePlatform PUBLIC "${GAME}")
target_compile_definitions(GamePlatform PUBLIC GLFW_INCLUDE_NONE UNICODE _UNICODE)
target_compile_options(GamePlatform PRIVATE /utf-8)
target_link_libraries(GamePlatform PUBLIC GameGlew glfw user32 gdi32 shell32)

set(GAME_CORE
    Actor.cpp SceneGraph.cpp Renderer.cpp ResourceMeshes.cpp WindowsFont.cpp CheckpointStore.cpp
    LevelOneGame.cpp LevelOneNpcs.cpp LevelOneActivities.cpp MissionGuide.cpp RelayDefense.cpp WorldMapView.cpp VillageEnvironment.cpp
    WorldTravel.cpp RegionPopulation.cpp LevelMap.cpp NavigationGrid.cpp ModelCache.cpp)
list(TRANSFORM GAME_CORE PREPEND "${GAME}/")
add_library(GameCore STATIC ${GAME_CORE})
foreach(fast_source IN ITEMS Actor SceneGraph Renderer ResourceMeshes LevelMap NavigationGrid ModelCache)
    set_source_files_properties("${GAME}/${fast_source}.cpp" PROPERTIES COMPILE_OPTIONS
        "$<$<CONFIG:Debug>:/O2>;$<$<CONFIG:Debug>:/Ob2>;$<$<CONFIG:Debug>:/JMC->")
endforeach()
target_compile_options(GameCore PRIVATE /utf-8 /W3)
target_link_libraries(GameCore PUBLIC GamePlatform windowscodecs ole32 winmm psapi)
add_executable(SimpleGame "${GAME}/SimpleGame.cpp")
target_compile_options(SimpleGame PRIVATE /utf-8 /W3)
target_link_libraries(SimpleGame PRIVATE GameCore)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT SimpleGame)

file(GLOB MONITOR_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Monitor/*.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/Monitor/*.html" "${CMAKE_CURRENT_SOURCE_DIR}/Monitor/*.css"
    "${CMAKE_CURRENT_SOURCE_DIR}/Monitor/*.js" "${CMAKE_CURRENT_SOURCE_DIR}/Monitor/StartMonitor.cmd")
list(FILTER MONITOR_FILES EXCLUDE REGEX "/test_[^/]+$")
function(game_runtime_files target)
    add_custom_target(GameRuntimeFiles
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${KIT}/Runtime" "$<TARGET_FILE_DIR:${target}>/Resource/LowPoly_Blender_Kit/Runtime"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${KIT}/Textures" "$<TARGET_FILE_DIR:${target}>/Resource/LowPoly_Blender_Kit/Textures"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${GAME}/Assets" "$<TARGET_FILE_DIR:${target}>/Assets"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/Monitor" "$<TARGET_FILE_DIR:${target}>/Licenses"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${MONITOR_FILES} "$<TARGET_FILE_DIR:${target}>/Monitor"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${GAME}/ThirdParty/glfw-3.4/LICENSE.md" "$<TARGET_FILE_DIR:${target}>/Licenses/GLFW-LICENSE.md"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${GAME}/ThirdParty/glew-2.1.0/LICENSE.txt" "$<TARGET_FILE_DIR:${target}>/Licenses/GLEW-LICENSE.txt"
        VERBATIM)
    add_dependencies(${target} GameRuntimeFiles)
endfunction()
game_runtime_files(SimpleGame)

option(BUILD_TESTING "Build regression checks (not run automatically)" OFF)
if(BUILD_TESTING)
    enable_testing()
    foreach(check IN ITEMS RendererBatchTests GamePerformanceTests SceneGraphTests ProfilerTests WindowInputTests CheckpointTests)
        add_executable(${check} "${GAME}/Tests/${check}.cpp")
        # Assertions are part of the test contract, including optimized Release checks.
        target_compile_options(${check} PRIVATE /utf-8 /UNDEBUG)
        target_link_libraries(${check} PRIVATE GameCore)
        if(check STREQUAL "GamePerformanceTests")
            add_test(NAME ${check} COMMAND ${check} "$<TARGET_FILE_DIR:${check}>/performance")
        else()
            add_test(NAME ${check} COMMAND ${check})
        endif()
    endforeach()
    add_dependencies(RendererBatchTests GameRuntimeFiles)
    add_dependencies(GamePerformanceTests GameRuntimeFiles)
    set_tests_properties(GamePerformanceTests PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:GamePerformanceTests>")
endif()
