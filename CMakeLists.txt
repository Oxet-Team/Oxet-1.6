cmake_minimum_required(VERSION 3.25)
project(Oxet LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Counter-Strike 1.6 is a 32-bit program. Configure with: cmake --preset default")
endif()
set(SDK "${CMAKE_SOURCE_DIR}/third_party/halflife")
if(NOT EXISTS "${SDK}/engine/APIProxy.h")
  message(FATAL_ERROR "Valve's Half-Life SDK is missing. Run tools/get-sdk.ps1 first.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Nothing extra to install: the C++ runtime goes inside the file.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_library(sdk INTERFACE)
target_include_directories(sdk SYSTEM INTERFACE "${SDK}/common" "${SDK}/engine" "${SDK}/public" "${SDK}/pm_shared" "${SDK}/game_shared" "${SDK}/cl_dll" "${SDK}/dlls")
target_include_directories(sdk INTERFACE src)
target_compile_definitions(sdk INTERFACE _CRT_SECURE_NO_WARNINGS)
target_compile_options(sdk INTERFACE /W4 /external:W0 /utf-8 /permissive-)

add_library(client MODULE src/main.cpp src/original.cpp src/viewmodel.cpp src/raytracing.cpp src/rt_map.cpp src/body.cpp src/crosshair.cpp src/radar.cpp src/radar_map.cpp src/options_tab.cpp src/preview.cpp src/client.def)
target_link_libraries(client PRIVATE sdk user32)

# A pretend game: a stand-in for Valve's file plus a program that calls Oxet the way the engine does.
enable_testing()
add_executable(rt_view tests/rt_view.cpp src/raytracing.cpp src/rt_map.cpp)
target_link_libraries(rt_view PRIVATE sdk opengl32 gdi32 user32)
add_executable(body_view tests/body_view.cpp src/body.cpp)
target_link_libraries(body_view PRIVATE sdk opengl32 gdi32 user32)
add_executable(radar_map_view tests/radar_map_view.cpp src/radar_map.cpp src/rt_map.cpp)
target_link_libraries(radar_map_view PRIVATE sdk)
add_executable(radar_view tests/radar_view.cpp src/radar.cpp src/radar_map.cpp src/rt_map.cpp)
target_link_libraries(radar_view PRIVATE sdk opengl32 gdi32 user32)
add_executable(options_view tests/options_view.cpp)
target_link_libraries(options_view PRIVATE sdk gdi32 user32)
add_dependencies(options_view viewmodel_test)
add_library(client_orig MODULE tests/fake_original.cpp)
target_link_libraries(client_orig PRIVATE sdk)
add_executable(viewmodel_test tests/viewmodel_test.cpp)
target_link_libraries(viewmodel_test PRIVATE sdk opengl32 gdi32 user32)
target_compile_definitions(viewmodel_test PRIVATE COMMANDS_MD="${CMAKE_SOURCE_DIR}/COMMANDS.md")
add_custom_command(TARGET viewmodel_test POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:viewmodel_test>/cl_dlls
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:client> $<TARGET_FILE:client_orig> $<TARGET_FILE_DIR:viewmodel_test>/cl_dlls/)
add_dependencies(viewmodel_test client client_orig)
add_test(NAME viewmodel COMMAND viewmodel_test)
