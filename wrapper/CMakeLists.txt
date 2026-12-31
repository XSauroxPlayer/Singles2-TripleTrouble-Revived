cmake_minimum_required(VERSION 3.24)
project(singles2_revived C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The game is 32-bit: configure with -A Win32")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The port's DLL: d3d9.dll next to Singles2.exe, which imports it.
add_library(d3d9 SHARED src/main.c src/display.c src/d3d9.c src/film.c src/test.c src/frames.c src/watchdog.c src/profile.c src/log.c src/d3d9.def)
set_target_properties(d3d9 PROPERTIES OUTPUT_NAME d3d9 RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/out
                      ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/out)
target_compile_definitions(d3d9 PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _WIN32_WINNT=0x0A00)
target_compile_options(d3d9 PRIVATE /W3 /utf-8)
target_link_libraries(d3d9 PRIVATE psapi winmm user32 gdi32 ole32 shlwapi dxguid strmiids)
target_link_options(d3d9 PRIVATE /MAP)

# Test tool: runs the game on a hidden desktop (tools/run_test.ps1).
add_executable(deskrun ../tools/deskrun.c)
target_compile_definitions(deskrun PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(deskrun PRIVATE user32 gdi32 advapi32 shlwapi ole32)
