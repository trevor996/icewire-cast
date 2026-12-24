add_library(iwc-android-smoke SHARED engine-smoke.c)
target_link_libraries(iwc-android-smoke PRIVATE OBS::libobs log)
add_dependencies(iwc-android-smoke OBS::libobs-opengl OBS::android-camera OBS::android-audio OBS::android-screen)
