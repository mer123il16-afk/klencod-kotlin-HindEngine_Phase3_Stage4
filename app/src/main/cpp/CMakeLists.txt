cmake_minimum_required(VERSION 3.22.1)
project(hindengine LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Lua 5.4 (MIT) - scripting
file(GLOB LUA_SOURCES third_party/lua/*.c)
add_library(lua54 STATIC ${LUA_SOURCES})
set_target_properties(lua54 PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
target_include_directories(lua54 PUBLIC third_party/lua)

add_library(hindengine SHARED
    jni_bridge.cpp
    engine/Engine.cpp
    engine/SceneIO.cpp
    engine/Components.cpp
    engine/Physics.cpp
    engine/Nav.cpp
    engine/ScriptHost.cpp
    engine/Render.cpp
    engine/Model.cpp)

target_include_directories(hindengine PRIVATE engine third_party)
find_library(log-lib log)
target_link_libraries(hindengine lua54 GLESv3 ${log-lib})
target_link_options(hindengine PRIVATE -Wl,-z,max-page-size=16384)
