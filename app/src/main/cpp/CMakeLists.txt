cmake_minimum_required(VERSION 3.22.1)
project(driveverse_vulkan LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(native_app_glue STATIC
    ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c
)
target_include_directories(native_app_glue PUBLIC
    ${ANDROID_NDK}/sources/android/native_app_glue
)

add_library(driveverse_vulkan SHARED
    driveverse_game.cpp
    glb_asset_loader.cpp
    vulkan_renderer.cpp
    main.cpp
)

set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -u ANativeActivity_onCreate")

find_library(log-lib log)
find_library(android-lib android)
find_library(vulkan-lib vulkan)

target_link_libraries(driveverse_vulkan
    native_app_glue
    ${vulkan-lib}
    ${android-lib}
    ${log-lib}
)
