cmake_minimum_required(VERSION 3.28...3.30)

find_package(FFmpeg 6.1 REQUIRED COMPONENTS avcodec avformat avutil)

if(NOT TARGET OBS::opts-parser)
  add_subdirectory("${CMAKE_SOURCE_DIR}/shared/opts-parser" "${CMAKE_BINARY_DIR}/shared/opts-parser")
endif()

add_library(android-mediacodec MODULE)

target_sources(
  android-mediacodec
  PRIVATE
    android-mediacodec.c
    ../obs-ffmpeg/obs-ffmpeg-video-encoders.c
)

target_include_directories(android-mediacodec PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../obs-ffmpeg")
target_link_libraries(android-mediacodec PRIVATE OBS::libobs OBS::opts-parser FFmpeg::avcodec FFmpeg::avformat FFmpeg::avutil)

set_target_properties_obs(android-mediacodec PROPERTIES FOLDER plugins/android-mediacodec PREFIX "")
