cmake_minimum_required(VERSION 3.28...3.30)

add_subdirectory(api)

option(ENABLE_FRONTEND "Enable building with UI frontend (requires Qt6)" ON)

if(NOT ENABLE_FRONTEND)
  target_disable_feature(obs "User Interface")
  return()
else()
  target_enable_feature(obs "User Interface")
endif()

find_package(FFmpeg REQUIRED COMPONENTS avcodec avutil avformat)
find_package(CURL REQUIRED)

if(NOT TARGET OBS::json11)
  add_subdirectory("${CMAKE_SOURCE_DIR}/deps/json11" json11)
endif()

if(NOT TARGET OBS::libobs)
  add_subdirectory("${CMAKE_SOURCE_DIR}/libobs" libobs)
endif()

if(NOT TARGET OBS::bpm)
  add_subdirectory("${CMAKE_SOURCE_DIR}/shared/bpm" bpm)
endif()

if(OS_ANDROID)
  find_package(Qt6 REQUIRED COMPONENTS Core)
  qt_add_executable(obs-studio)
  add_library(OBS::studio ALIAS obs-studio)
else()
  add_executable(obs-studio)
  add_executable(OBS::studio ALIAS obs-studio)
endif()

target_link_libraries(
  obs-studio
  PRIVATE
    CURL::libcurl
    FFmpeg::avcodec
    FFmpeg::avutil
    FFmpeg::avformat
    OBS::libobs
    OBS::frontend-api
    OBS::json11
    OBS::bpm
)

include(cmake/ui-components.cmake)
include(cmake/ui-dialogs.cmake)
include(cmake/ui-docks.cmake)
include(cmake/feature-importers.cmake)
include(cmake/feature-plugin-manager.cmake)
include(cmake/ui-models.cmake)
include(cmake/ui-oauth.cmake)
include(cmake/feature-browserpanels.cmake)
include(cmake/ui-qt.cmake)

if(OS_WINDOWS)
  add_executable(iwc-tls-smoke EXCLUDE_FROM_ALL iwc/IwcTlsSmoke.cpp)
  target_link_libraries(iwc-tls-smoke PRIVATE Qt::Core Qt::Network)
  set_target_properties(iwc-tls-smoke PROPERTIES FOLDER tests)
endif()

include(cmake/ui-settings.cmake)
include(cmake/ui-utility.cmake)
include(cmake/ui-widgets.cmake)
include(cmake/ui-wizards.cmake)

if(NOT OAUTH_BASE_URL)
  set(OAUTH_BASE_URL "https://auth.obsproject.com/" CACHE STRING "Default OAuth base URL")
  mark_as_advanced(OAUTH_BASE_URL)
endif()
if(NOT IWC_APP_VERSION)
  set(IWC_APP_VERSION "1.2.0" CACHE STRING "ICEWIRE CAST desktop application version")
endif()
if(NOT IWC_UPDATE_API_URL)
  set(IWC_UPDATE_API_URL "https://yhlrldmkotzsvurdeprz.supabase.co/functions/v1/iwc-latest-release" CACHE STRING "ICEWIRE CAST update service URL")
endif()
target_compile_definitions(
  obs-studio
  PRIVATE
    IWC_APP_VERSION="${IWC_APP_VERSION}"
    IWC_UPDATE_API_URL="${IWC_UPDATE_API_URL}"
)
include(cmake/feature-twitch.cmake)
include(cmake/feature-restream.cmake)
include(cmake/feature-youtube.cmake)
include(cmake/feature-whatsnew.cmake)
include(cmake/feature-idian-playground.cmake)

if(NOT OS_ANDROID)
  add_subdirectory(plugins)
endif()

set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)
find_package(qrcodegencpp REQUIRED)
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG OFF)

configure_file(cmake/templates/ui-config.h.in ui-config.h)

target_sources(
  obs-studio
  PRIVATE
    obs-main.cpp
    OBSStudioAPI.cpp
    OBSStudioAPI.hpp
    OBSApp.cpp
    OBSApp.hpp
    OBSApp_Themes.cpp
    iwc/IwcDesktop.cpp
    iwc/IwcDesktop.hpp
    ui-config.h
)

target_link_libraries(obs-studio PRIVATE qrcodegencpp::qrcodegencpp)

if(OS_WINDOWS)
  target_link_libraries(obs-studio PRIVATE crypt32)

  if(TARGET Qt6::QSchannelBackendPlugin)
    add_custom_command(
      TARGET obs-studio
      POST_BUILD
      COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${OBS_OUTPUT_DIR}/$<CONFIG>/${OBS_EXECUTABLE_DESTINATION}/tls"
      COMMAND
        "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Qt6::QSchannelBackendPlugin>"
        "${OBS_OUTPUT_DIR}/$<CONFIG>/${OBS_EXECUTABLE_DESTINATION}/tls"
      COMMENT "Copy Windows TLS backend to ICEWIRE CAST runtime"
      VERBATIM
    )
  endif()
endif()

if(OS_WINDOWS)
  include(cmake/os-windows.cmake)
elseif(OS_MACOS)
  include(cmake/os-macos.cmake)
elseif(OS_ANDROID)
  include(cmake/os-android.cmake)
elseif(OS_LINUX)
  include(cmake/os-linux.cmake)
elseif(OS_FREEBSD OR OS_OPENBSD)
  include(cmake/os-freebsd.cmake)
endif()

foreach(graphics_library IN ITEMS opengl metal d3d11)
  string(TOUPPER ${graphics_library} graphics_library_U)
  if(TARGET OBS::libobs-${graphics_library})
    target_compile_definitions(
      obs-studio
      PRIVATE
        DL_${graphics_library_U}="$<$<IF:$<PLATFORM_ID:Windows>,TARGET_FILE_NAME,TARGET_SONAME_FILE_NAME>:OBS::libobs-${graphics_library}>"
    )
  else()
    target_compile_definitions(obs-studio PRIVATE DL_${graphics_library_U}="")
  endif()
endforeach()

get_property(obs_module_list GLOBAL PROPERTY OBS_MODULES_ENABLED)
list(JOIN obs_module_list "|" SAFE_MODULES)
target_compile_definitions(obs-studio PRIVATE "SAFE_MODULES=\"${SAFE_MODULES}\"")

get_target_property(target_sources obs-studio SOURCES)
if(OS_ANDROID)
  # 3-2 ②：qt_add_resources（见 cmake/os-android.cmake）会把生成的 qrc_*.cpp 当场挂进
  # SOURCES，而文件在构建目录的 .qt/rcc/ 下；下面三个 source_group(TREE
  # "${CMAKE_CURRENT_SOURCE_DIR}") 要求每个文件都在 ROOT 之下，否则 configure 直接失败
  # （实测报错："source_group ROOT: .../frontend is not a prefix of file:
  #  .../.qt/rcc/qrc_obsdata.cpp"）。这里只是 IDE 分组用的局部副本，剔掉不影响编译。
  list(FILTER target_sources EXCLUDE REGEX "/[.]qt/")
endif()
set(target_cpp_sources ${target_sources})
set(target_hpp_sources ${target_sources})
set(target_qt_sources ${target_sources})
list(FILTER target_cpp_sources INCLUDE REGEX ".+\\.(cpp|mm|c|m)")
list(SORT target_cpp_sources COMPARE NATURAL CASE SENSITIVE ORDER ASCENDING)
list(FILTER target_hpp_sources INCLUDE REGEX ".+\\.(hpp|h)")
list(SORT target_hpp_sources COMPARE NATURAL CASE SENSITIVE ORDER ASCENDING)
list(FILTER target_qt_sources INCLUDE REGEX ".+\\.(ui|qrc)")
list(SORT target_qt_sources COMPARE NATURAL CASE SENSITIVE ORDER ASCENDING)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Source Files" FILES ${target_cpp_sources})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Header Files" FILES ${target_hpp_sources})
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Qt Files" FILES ${target_qt_sources})

set_target_properties_obs(obs-studio PROPERTIES FOLDER frontend OUTPUT_NAME "iwc-cast")
