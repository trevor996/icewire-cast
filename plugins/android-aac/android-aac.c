/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <obs-module.h>
#include <libavcodec/avcodec.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("android-aac", "en-US")

extern struct obs_encoder_info aac_encoder_info;

bool obs_module_load(void)
{
	if (!avcodec_find_encoder_by_name("aac")) {
		blog(LOG_WARNING, "Android AAC encoder unavailable in the packaged FFmpeg library");
		return false;
	}

	obs_register_encoder(&aac_encoder_info);
	return true;
}
