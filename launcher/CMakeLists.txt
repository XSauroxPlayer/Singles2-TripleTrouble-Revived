cmake_minimum_required(VERSION 3.24)
project(singles2_launcher C RC)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Singles2TripleTrouble.exe: asks the language and the display mode, then starts Singles2.exe from its own folder.
# The icon is the game's (taken from Singles2.exe by tools\icon.py, called by build.bat).
add_executable(launcher WIN32 launcher.c launcher.rc launcher.manifest)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/build/singles2.ico)
  target_compile_definitions(launcher PRIVATE S2_ICON)
endif()
set_target_properties(launcher PROPERTIES OUTPUT_NAME Singles2TripleTrouble)
target_compile_definitions(launcher PRIVATE UNICODE _UNICODE)
target_compile_options(launcher PRIVATE /W3 /utf-8)
target_link_options(launcher PRIVATE /MANIFESTUAC:NO)
target_link_libraries(launcher PRIVATE shell32 user32)
