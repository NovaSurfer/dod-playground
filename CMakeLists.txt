cmake_minimum_required(VERSION 3.25 FATAL_ERROR)
project(dod-playground)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(OpenGL REQUIRED)

if (LINUX)
find_package(X11 REQUIRED)
endif ()

set(SC_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../scarecrow_base" CACHE PATH "Path to scarecrow_base library")
add_subdirectory(${SC_BASE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/scarecrow_base)

set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/source)
set(EXT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/source/external)

set(SRC
  ${SRC_DIR}/application.c
  ${SRC_DIR}/game.h)

if (DOD_ON)
    list(APPEND SRC ${SRC_DIR}/game_dod_sc_ecs.cpp)
else()
    list(APPEND SRC ${SRC_DIR}/game_oop.cpp)
endif()

set(EXT_SRC
  ${EXT_DIR}/sokol_app.h
  ${EXT_DIR}/sokol_gfx.h
  ${EXT_DIR}/stb_easy_font.h
  ${EXT_DIR}/stb_image.h)

if(WIN32 OR LINUX)
    list(APPEND ${EXT_SRC} ${EXT_SRC}/sokol.c)
    add_compile_definitions(SOKOL_GLCORE33)
    #target_compile_definitions(${PROJECT_NAME} PRIVATE SOKOL_GLCORE33)
elseif(APPLE)
    list(APPEND ${EXT_SRC} ${EXT_SRC}/sokol.m)
    add_compile_definitions(SOKOL_METAL)
endif()

set(SOURCES ${SRC} ${EXT_SRC})

if (NOT WIN32)
   add_executable(${PROJECT_NAME} ${SOURCES})
else()
   add_executable(${PROJECT_NAME} WIN32 ${SOURCES})
endif()

if (MSVC)
    set(MSVC_COMPILE_OPTIONS "/Wall")
    set(MSVC_COMPILE_DEBUG_OPTIONS ${MSVC_COMPILE_OPTIONS} "/Zi" "/Od")
    set(MSVC_COMPILE_RELEASE_OPTIONS ${MSVC_COMPILE_OPTIONS} "/O2")
    target_compile_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:DEBUG>:${MSVC_COMPILE_DEBUG_OPTIONS}>")
    target_compile_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:RELEASE>:${MSVC_COMPILE_RELEASE_OPTIONS}>")
else ()
    set(UNIX_COMPILE_OPTIONS "-Wshadow" "-Wnon-virtual-dtor" "-pedantic" "-faligned-new")
    set(UNIX_COMPILE_OPTIONS_DEBUG "${UNIX_COMPILE_OPTIONS};-O0")
    set(UNIX_COMPILE_OPTIONS_RELEASE "${UNIX_COMPILE_OPTIONS};-O3")
    target_compile_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:DEBUG>:${UNIX_COMPILE_OPTIONS_DEBUG}>")
    target_compile_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:RELEASE>:${UNIX_COMPILE_OPTIONS_RELEASE}>")
endif ()

add_custom_target(copy_assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/data/"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/data"
        COMMENT "Copying assets"
)
add_dependencies(${PROJECT_NAME} copy_assets)

target_include_directories(${PROJECT_NAME} PRIVATE ${SRC_DIR} ${EXT_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE OpenGL::GL sc::base)
if (LINUX)
target_link_libraries(${PROJECT_NAME} PRIVATE X11::X11)
endif()
