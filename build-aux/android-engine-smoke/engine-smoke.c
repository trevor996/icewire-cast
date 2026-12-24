/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <android/log.h>
#include <jni.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <obs.h>
#include <graphics/vec4.h>
#include <util/base.h>

enum { frame_width = 320, frame_height = 180 };
static const char log_tag[] = "IWC-NativeEngine";
static const char source_id[] = "iwc_native_smoke_color";
static atomic_uint draw_calls;

struct color_source {
    struct vec4 rgba;
};

struct frame_probe {
    unsigned expected_channel;
    atomic_uint frames;
    atomic_uint center;
    atomic_bool matched;
};

struct probe_log {
    pthread_mutex_t mutex;
    char renderer[192];
    char error[256];
};

static void obs_log(int level, const char *message, va_list args, void *context)
{
    struct probe_log *log = context;
    int priority = level <= LOG_ERROR ? ANDROID_LOG_ERROR
                                      : level <= LOG_WARNING ? ANDROID_LOG_WARN : ANDROID_LOG_INFO;
    const bool is_renderer = strncmp(message, "Loading up OpenGL on adapter", 28) == 0;
    if (is_renderer || level <= LOG_ERROR) {
        pthread_mutex_lock(&log->mutex);
        char *buffer = is_renderer ? log->renderer : log->error;
        const size_t capacity = is_renderer ? sizeof(log->renderer) : sizeof(log->error);
        if (!buffer[0]) {
            va_list copy;
            va_copy(copy, args);
            vsnprintf(buffer, capacity, message, copy);
            va_end(copy);
            buffer[strcspn(buffer, "\r\n")] = '\0';
        }
        pthread_mutex_unlock(&log->mutex);
    }
    __android_log_vprint(priority, log_tag, message, args);
}

static const char *color_name(void *unused)
{
    UNUSED_PARAMETER(unused);
    return "ICEWIRE diagnostic color";
}

static void *color_create(obs_data_t *settings, obs_source_t *source)
{
    UNUSED_PARAMETER(source);
    struct color_source *color = malloc(sizeof(*color));
    if (color)
        vec4_from_rgba(&color->rgba, (uint32_t)obs_data_get_int(settings, "color"));
    return color;
}

static uint32_t color_width(void *unused)
{
    UNUSED_PARAMETER(unused);
    return frame_width;
}

static uint32_t color_height(void *unused)
{
    UNUSED_PARAMETER(unused);
    return frame_height;
}

static void color_render(void *data, gs_effect_t *effect)
{
    UNUSED_PARAMETER(effect);
    struct color_source *color = data;
    gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
    gs_eparam_t *parameter = gs_effect_get_param_by_name(solid, "color");
    gs_effect_set_vec4(parameter, &color->rgba);
    while (gs_effect_loop(solid, "Solid")) {
        gs_draw_sprite(NULL, 0, frame_width, frame_height);
        atomic_fetch_add(&draw_calls, 1);
    }
}

static const struct obs_source_info color_info = {
    .id = source_id,
    .type = OBS_SOURCE_TYPE_INPUT,
    .output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW,
    .get_name = color_name,
    .create = color_create,
    .destroy = free,
    .get_width = color_width,
    .get_height = color_height,
    .video_render = color_render,
};

static obs_scene_t *create_color_scene(const char *name, uint32_t color)
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_int(settings, "color", color);
    obs_source_t *source = obs_source_create(source_id, name, settings, NULL);
    obs_data_release(settings);
    if (!source)
        return NULL;
    obs_scene_t *scene = obs_scene_create_private(name);
    if (!scene || !obs_scene_add(scene, source)) {
        if (scene)
            obs_scene_release(scene);
        scene = NULL;
    }
    obs_source_release(source);
    return scene;
}

static void inspect_frame(void *data, struct video_data *frame)
{
    struct frame_probe *probe = data;
    if (!frame->data[0] || frame->linesize[0] < frame_width * 4)
        return;
    const uint8_t *pixel = frame->data[0] + frame->linesize[0] * (frame_height / 2) + (frame_width / 2) * 4;
    const unsigned channel = probe->expected_channel;
    const unsigned center = (unsigned)pixel[2] << 24 | (unsigned)pixel[1] << 16 | (unsigned)pixel[0] << 8 | pixel[3];
    atomic_store(&probe->center, center);
    atomic_fetch_add(&probe->frames, 1);
    if (pixel[channel] > 150 && pixel[(channel + 1) % 3] < 100 && pixel[(channel + 2) % 3] < 100)
        atomic_store(&probe->matched, true);
}

static bool wait_for_frame(struct frame_probe *probe)
{
    const struct timespec pause = {.tv_nsec = 30 * 1000 * 1000};
    for (int attempt = 0; attempt < 167; ++attempt) {
        if (atomic_load(&probe->matched))
            return true;
        nanosleep(&pause, NULL);
    }
    return atomic_load(&probe->matched);
}

static bool check_scene(obs_scene_t *scene, unsigned channel, char *details, size_t capacity)
{
    struct frame_probe probe = {.expected_channel = channel, .frames = 0, .center = 0, .matched = false};
    const unsigned initial_draws = atomic_load(&draw_calls);
    obs_set_output_source(0, obs_scene_get_source(scene));
    obs_add_raw_video_callback(NULL, inspect_frame, &probe);
    const bool matched = wait_for_frame(&probe);
    obs_remove_raw_video_callback(inspect_frame, &probe);

    const unsigned frames = atomic_load(&probe.frames);
    const unsigned draws = atomic_load(&draw_calls) - initial_draws;
    if (frames) {
        snprintf(details, capacity, "%u frames, %u source draws, center RGBA #%08X",
                 frames, draws, atomic_load(&probe.center));
    } else {
        snprintf(details, capacity, "no video frames delivered, %u source draws", draws);
    }
    return matched;
}

static const char *test_scenes(char *details, size_t capacity)
{
    static const struct obs_audio_info audio = {
        .samples_per_sec = 48000,
        .speakers = SPEAKERS_STEREO,
    };
    if (!obs_reset_audio(&audio))
        return "FAIL: OBS could not initialize its audio mixer.";

    obs_register_source(&color_info);
    obs_scene_t *green = create_color_scene("Native Green", 0xff00ff00);
    obs_scene_t *red = create_color_scene("Native Red", 0xff0000ff);
    const char *result = "FAIL: OBS could not create both scenes.";
    if (green && red) {
        char green_details[128];
        char red_details[128];
        if (check_scene(green, 1, green_details, sizeof(green_details))) {
            /* libobs stages the 8-bit Program frame in BGRA, so red is byte 2. */
            if (check_scene(red, 2, red_details, sizeof(red_details)))
                result = "PASS: native OBS startup, EGL rendering, audio mixer, Program switch and pixel readback.";
            else
                result = "FAIL: the second Program scene did not produce red.";
            snprintf(details, capacity, "\n\nGreen scene: %s\nRed scene: %s", green_details, red_details);
        } else {
            result = "FAIL: the first Program scene did not produce green.";
            snprintf(details, capacity, "\n\nGreen scene: %s", green_details);
        }
        obs_set_output_source(0, NULL);
    }
    if (red)
        obs_scene_release(red);
    if (green)
        obs_scene_release(green);
    return result;
}

static bool has_source_type(const char *id)
{
    const char *available = NULL;
    for (size_t index = 0; obs_enum_source_types(index, &available); ++index)
        if (available && strcmp(available, id) == 0)
            return true;
    return false;
}

static bool load_capture_modules(const char *graphics_module, const char *data_path)
{
    static const struct {
        const char *file;
        const char *source;
    } modules[] = {
        {"libandroid-camera.so", "android_camera_input"},
        {"libandroid-audio.so", "android_audio_input"},
        {"libandroid-screen.so", "android_screen_capture"},
    };
    const char *slash = strrchr(graphics_module, '/');
    if (!slash)
        return false;
    char path[1024];
    const int prefix_length = (int)(slash - graphics_module);
    for (size_t index = 0; index < sizeof(modules) / sizeof(modules[0]); ++index) {
        const int size = snprintf(path, sizeof(path), "%.*s/%s", prefix_length, graphics_module,
                                  modules[index].file);
        if (size < 0 || (size_t)size >= sizeof(path))
            return false;
        obs_module_t *module = NULL;
        if (obs_open_module(&module, path, data_path) != MODULE_SUCCESS || !obs_init_module(module) ||
            !has_source_type(modules[index].source)) {
            __android_log_print(ANDROID_LOG_ERROR, log_tag, "Source did not register: %s", modules[index].source);
            return false;
        }
    }
    return true;
}

JNIEXPORT jstring JNICALL Java_com_turnkeydsn_icewirecast_diagnostics_EngineActivity_runProbe(
    JNIEnv *env, jclass type, jstring root_path, jstring module_path)
{
    UNUSED_PARAMETER(type);
    const char *root = (*env)->GetStringUTFChars(env, root_path, NULL);
    if (!root)
        return NULL;
    const char *module = (*env)->GetStringUTFChars(env, module_path, NULL);
    if (!module) {
        (*env)->ReleaseStringUTFChars(env, root_path, root);
        return NULL;
    }

    struct probe_log log = {.mutex = PTHREAD_MUTEX_INITIALIZER};
    base_set_log_handler(obs_log, &log);
    const char *result = "FAIL: could not configure the private OBS resource path.";
    char video_error[128];
    char details[320] = "";
    if (setenv("OBS_ROOT_PATH", root, 1) == 0) {
        if (!obs_startup("en-US", NULL, NULL)) {
            result = "FAIL: native OBS startup was rejected. See Android logcat.";
        } else {
            struct obs_video_info video = {
                .graphics_module = module,
                .fps_num = 30,
                .fps_den = 1,
                .base_width = frame_width,
                .base_height = frame_height,
                .output_width = frame_width,
                .output_height = frame_height,
                .output_format = VIDEO_FORMAT_BGRA,
                .colorspace = VIDEO_CS_SRGB,
                .range = VIDEO_RANGE_FULL,
                .scale_type = OBS_SCALE_BILINEAR,
            };
            int status = obs_reset_video(&video);
            if (status == OBS_VIDEO_SUCCESS) {
                result = test_scenes(details, sizeof(details));
                if (strncmp(result, "PASS:", 5) == 0) {
                    if (load_capture_modules(module, root))
                        result = "PASS: native OBS, EGL, audio mixer, two Program scenes and pixel readback. "
                                 "Camera, microphone and screen source modules registered.";
                    else
                        result = "FAIL: native rendering passed, but an Android capture source did not register. "
                                 "See Android logcat.";
                }
            } else {
                snprintf(video_error, sizeof(video_error), "FAIL: OBS could not initialize EGL/GLES video (%d). "
                                                           "See Android logcat.",
                         status);
                result = video_error;
            }
            obs_shutdown();
        }
    }

    (*env)->ReleaseStringUTFChars(env, module_path, module);
    (*env)->ReleaseStringUTFChars(env, root_path, root);
    base_set_log_handler(NULL, NULL);
    pthread_mutex_destroy(&log.mutex);

    char report[1024];
    snprintf(report, sizeof(report), "%s%s%s%s%s%s", result, details,
             log.renderer[0] ? "\n\n" : "", log.renderer,
             log.error[0] ? "\nFirst engine error: " : "", log.error);
    __android_log_print(ANDROID_LOG_INFO, log_tag, "%s", report);
    return (*env)->NewStringUTF(env, report);
}
