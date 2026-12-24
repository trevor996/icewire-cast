cmake_minimum_required(VERSION 3.28...3.30)

find_package(FFmpeg 6.1 REQUIRED COMPONENTS avcodec avformat avutil)

add_library(android-aac MODULE)

target_sources(
  android-aac
  PRIVATE
    android-aac.c
    ../obs-ffmpeg/obs-ffmpeg-audio-encoders.c
)

target_link_libraries(android-aac PRIVATE OBS::libobs FFmpeg::avcodec FFmpeg::avformat FFmpeg::avutil)

set_target_properties_obs(android-aac PROPERTIES FOLDER plugins/android-aac PREFIX "")
