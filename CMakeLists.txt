# Adapted from the CardputerZero Template (MIT).
# SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
# SPDX-FileCopyrightText: 2026 Greg Weir
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.22)
project(flashcardzero VERSION 0.1.2 LANGUAGES C CXX ASM)

option(USE_DESKTOP "Build the SDL2 desktop preview" ON)
set(APP_FRAMEBUFFER_DEVICE "/dev/fb0" CACHE STRING "Linux framebuffer")
set(APP_KEY_INPUT_DEVICE "" CACHE STRING "Optional Linux evdev keyboard path")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
set(LV_BUILD_CONF_PATH "${PROJECT_SOURCE_DIR}/src/lv_conf.h" CACHE PATH "" FORCE)
FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.5.0
    GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(lvgl nlohmann_json)
set_property(DIRECTORY "${lvgl_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL TRUE)

target_compile_definitions(lvgl PUBLIC FCZ_DESKTOP=$<BOOL:${USE_DESKTOP}>)
if(USE_DESKTOP)
    find_package(SDL2 CONFIG REQUIRED)
    target_link_libraries(lvgl PUBLIC SDL2::SDL2)
endif()

set(DECK_ASSETS "${PROJECT_SOURCE_DIR}/assets/decks")
set(STUDY_FONT "${PROJECT_SOURCE_DIR}/assets/fonts/DejaVuSans.ttf")
set(CJK_FONT "${PROJECT_SOURCE_DIR}/assets/fonts/DroidSansFallbackFull.ttf")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${DECK_ASSETS}/morse_characters.csv" "${DECK_ASSETS}/cardputer_basics.csv")
file(READ "${DECK_ASSETS}/morse_characters.csv" MORSE_CSV)
file(READ "${DECK_ASSETS}/cardputer_basics.csv" BASICS_CSV)
configure_file(src/assets.cpp.in generated/assets.cpp @ONLY)
configure_file(src/fonts.S.in generated/fonts.S @ONLY)
set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.S" PROPERTY
    OBJECT_DEPENDS "${STUDY_FONT};${CJK_FONT}")

add_library(study STATIC src/study.cpp src/storage.cpp src/csv_edit.cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/assets.cpp")
target_include_directories(study PUBLIC src)
target_link_libraries(study PRIVATE nlohmann_json::nlohmann_json)

add_library(study_view STATIC src/app.cpp src/stats_chart.cpp src/morse_audio.cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.S")
target_link_libraries(study_view PUBLIC study lvgl PRIVATE ${CMAKE_DL_LIBS})

add_executable(flashcardzero src/main.cpp src/keyboard.cpp)
target_link_libraries(flashcardzero PRIVATE study_view)
target_compile_definitions(flashcardzero PRIVATE
    APP_FRAMEBUFFER_DEVICE="${APP_FRAMEBUFFER_DEVICE}"
    APP_KEY_INPUT_DEVICE="${APP_KEY_INPUT_DEVICE}")
foreach(target study study_view flashcardzero)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endforeach()

include(CTest)
if(BUILD_TESTING AND USE_DESKTOP)
    add_executable(study_test tests/core.cpp)
    target_link_libraries(study_test PRIVATE study)
    add_test(NAME study COMMAND study_test)

    add_executable(storage_test tests/storage.cpp)
    target_link_libraries(storage_test PRIVATE study)
    add_test(NAME storage COMMAND storage_test)

    add_executable(csv_edit_test tests/csv_edit.cpp)
    target_link_libraries(csv_edit_test PRIVATE study)
    add_test(NAME csv_edit COMMAND csv_edit_test)

    add_executable(morse_audio_test tests/morse_audio.cpp)
    target_link_libraries(morse_audio_test PRIVATE study_view)
    add_test(NAME morse_audio COMMAND morse_audio_test)
    set_tests_properties(morse_audio PROPERTIES ENVIRONMENT "SDL_AUDIODRIVER=dummy")

    add_executable(preview_test tests/preview.cpp src/keyboard.cpp)
    target_link_libraries(preview_test PRIVATE study_view)
    add_test(NAME preview COMMAND preview_test)
    set_tests_properties(preview PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endif()

if(NOT USE_DESKTOP)
    include(cmake/cm0-package.cmake)
endif()
