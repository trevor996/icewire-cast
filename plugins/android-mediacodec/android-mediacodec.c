/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "obs-ffmpeg-video-encoders.h"

#include <libavcodec/bsf.h>

#define ENCODER_NAME "Android MediaCodec H.264"
#define ENCODER_CODEC "h264_mediacodec"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("android-mediacodec", "en-US")

struct android_avc_encoder {
	struct ffmpeg_video_encoder ffmpeg;
	enum video_format format;
};

static const char *encoder_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return ENCODER_NAME;
}

static void destroy_encoder(void *data)
{
	struct android_avc_encoder *encoder = data;
	ffmpeg_video_encoder_free(&encoder->ffmpeg);
	bfree(encoder);
}

static struct android_avc_encoder *try_format(obs_encoder_t *encoder, const struct video_output_info *video,
					      enum video_format format, int bitrate, int keyframe_interval)
{
	struct android_avc_encoder *avc = bzalloc(sizeof(*avc));
	avc->format = format;
	if (!ffmpeg_video_encoder_init(&avc->ffmpeg, avc, encoder, ENCODER_CODEC, NULL, ENCODER_NAME, NULL, NULL))
		goto failed;

	struct video_scale_info scale = {.format = format, .colorspace = video->colorspace, .range = video->range};
	AVCodecContext *context = avc->ffmpeg.context;
	context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
	context->max_b_frames = 0;
	ffmpeg_video_encoder_update(&avc->ffmpeg, bitrate, keyframe_interval, video, &scale, "ndk_codec=1");
	if (!ffmpeg_video_encoder_init_codec(&avc->ffmpeg))
		goto failed;

	/* OBS muxers need SPS and PPS before the first encoded packet. */
	if (!context->extradata || context->extradata_size <= 0) {
		obs_encoder_set_last_error(encoder, obs_module_text("Encoder.MissingHeaders"));
		goto failed;
	}

	return avc;

failed:
	destroy_encoder(avc);
	return NULL;
}

static void *create_encoder(obs_data_t *settings, obs_encoder_t *encoder)
{
	const struct video_output_info *video = video_output_get_info(obs_encoder_video(encoder));
	const uint32_t width = obs_encoder_get_width(encoder);
	const uint32_t height = obs_encoder_get_height(encoder);
	if (!video || !video->fps_num || !video->fps_den || !width || !height || (width % 2) || (height % 2) ||
	    video->colorspace == VIDEO_CS_2100_PQ || video->colorspace == VIDEO_CS_2100_HLG) {
		obs_encoder_set_last_error(encoder, obs_module_text("Encoder.UnsupportedVideo"));
		return NULL;
	}

	long long bitrate = obs_data_get_int(settings, "bitrate");
	long long keyframe_interval = obs_data_get_int(settings, "keyint_sec");
	if (bitrate < 50 || bitrate > 100000 || keyframe_interval < 1 || keyframe_interval > 10) {
		obs_encoder_set_last_error(encoder, obs_module_text("Encoder.InvalidSettings"));
		return NULL;
	}

	struct android_avc_encoder *avc = try_format(encoder, video, VIDEO_FORMAT_NV12, (int)bitrate,
						    (int)keyframe_interval);
	if (!avc) {
		obs_encoder_set_last_error(encoder, NULL);
		avc = try_format(encoder, video, VIDEO_FORMAT_I420, (int)bitrate, (int)keyframe_interval);
	}
	return avc;
}

static bool encode_frame(void *data, struct encoder_frame *frame, struct encoder_packet *packet, bool *received)
{
	struct android_avc_encoder *avc = data;
	int result = av_frame_make_writable(avc->ffmpeg.vframe);
	if (result < 0) {
		blog(LOG_ERROR, "Android MediaCodec could not prepare a video frame: %s", av_err2str(result));
		return false;
	}
	return ffmpeg_video_encode(&avc->ffmpeg, frame, packet, received);
}

static bool extra_data(void *data, uint8_t **bytes, size_t *size)
{
	struct android_avc_encoder *avc = data;
	*bytes = avc->ffmpeg.context->extradata;
	*size = (size_t)avc->ffmpeg.context->extradata_size;
	return *size > 0;
}

static void video_info(void *data, struct video_scale_info *info)
{
	struct android_avc_encoder *avc = data;
	info->format = avc->format;
}

static void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "bitrate", 6000);
	obs_data_set_default_int(settings, "keyint_sec", 2);
}

static obs_properties_t *properties(void *unused)
{
	UNUSED_PARAMETER(unused);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *bitrate = obs_properties_add_int(props, "bitrate", obs_module_text("Bitrate"), 50, 100000, 50);
	obs_property_int_set_suffix(bitrate, " Kbps");
	obs_property_t *interval = obs_properties_add_int(props, "keyint_sec", obs_module_text("KeyframeInterval"), 1, 10, 1);
	obs_property_int_set_suffix(interval, " s");
	return props;
}

static struct obs_encoder_info android_avc_info = {
	.id = "icewire_android_h264",
	.type = OBS_ENCODER_VIDEO,
	.codec = "h264",
	.get_name = encoder_name,
	.create = create_encoder,
	.destroy = destroy_encoder,
	.encode = encode_frame,
	.get_defaults = defaults,
	.get_properties = properties,
	.get_extra_data = extra_data,
	.get_video_info = video_info,
};

bool obs_module_load(void)
{
	if (!avcodec_find_encoder_by_name(ENCODER_CODEC) || !av_bsf_get_by_name("extract_extradata") ||
	    !av_bsf_get_by_name("h264_metadata")) {
		blog(LOG_WARNING, "Android H.264 encoder requires MediaCodec encoding and H.264 filters in FFmpeg");
		return false;
	}
	obs_register_encoder(&android_avc_info);
	return true;
}
