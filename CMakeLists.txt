cmake_minimum_required(VERSION 3.21)
project(RadioWheel CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook plugins are x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(VICEHOOK_SDK "${CMAKE_SOURCE_DIR}/SDK" CACHE PATH "ViceHook SDK folder (inc/ and lib/)")

add_library(RadioWheel SHARED src/plugin.cpp src/nowplaying.cpp src/gamelogos.cpp src/gamefont.cpp src/gameunpack.cpp src/assets.rc)
set_target_properties(RadioWheel PROPERTIES SUFFIX ".asi")
target_include_directories(RadioWheel PRIVATE "${VICEHOOK_SDK}/inc")
target_link_libraries(RadioWheel PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib" user32 hid setupapi)
target_compile_definitions(RadioWheel PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(RadioWheel PRIVATE /W4 /WX /utf-8)

# The settings page in Menyoo DX12
add_library(RadioWheelMenu SHARED menyoo/menu.cpp)
target_compile_definitions(RadioWheelMenu PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(RadioWheelMenu PRIVATE /W4 /WX /utf-8)
