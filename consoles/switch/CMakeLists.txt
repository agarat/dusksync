cmake_minimum_required(VERSION 3.25)
project(dusksync C CXX)
set(DUSK_DIR "" CACHE PATH "Source of the Dusklight edition to build for")
set(MOD_JSON "${CMAKE_CURRENT_SOURCE_DIR}/mod.json" CACHE PATH "mod.json with the version filled in")
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_subdirectory("${DUSK_DIR}/sdk" dusk-sdk EXCLUDE_FROM_ALL)
set(SAVE "${DUSK_DIR}/mods/cross_save")  # save format and services of its Cloud Save mod (CC0)
add_mod(dusksync
    SOURCES mod.cpp sync.cpp ../common/config.c ../common/http.c ../common/parse.c
        "${SAVE}/core/dusksave.cpp" "${SAVE}/core/json.cpp" "${SAVE}/core/sha256.cpp"
        "${SAVE}/src/platform_io.cpp" "${SAVE}/src/sdk_adapters.cpp" "${SAVE}/third_party/miniz/miniz.c"
    MOD_JSON "${MOD_JSON}" RES_DIR res)
target_include_directories(dusksync PRIVATE "${SAVE}" ../common)
target_compile_definitions(dusksync PRIVATE MINIZ_NO_STDIO MINIZ_NO_TIME DUSK_MOD_FEATURE_GAME)  # hook.hpp; no game headers
set_source_files_properties(../common/http.c PROPERTIES INCLUDE_DIRECTORIES "$ENV{DEVKITPRO}/libnx/include")  # sockets
