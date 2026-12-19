/*
Easy PNGTuber
Copyright (C) 2026 lingeriegoat https://github.com/lingeriegoat

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "easy-pngtuber-source.hpp"

#include "audio-level.hpp"
#include "pose.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <random>
#include <string>

namespace {

struct PoseKeys {
	const char *loop_folder;
	const char *loop_fps;
	const char *blink_folder;
	const char *blink_fps;
	const char *blink_min_interval_ms;
	const char *blink_max_interval_ms;
};

constexpr PoseKeys kIdleKeys = {
	"base_folder", "base_fps", "blink_folder", "blink_fps", "blink_min_interval_ms", "blink_max_interval_ms"};
constexpr PoseKeys kTalkingKeys = {"talking_folder",
				   "talking_fps",
				   "talking_blink_folder",
				   "talking_blink_fps",
				   "talking_blink_min_interval_ms",
				   "talking_blink_max_interval_ms"};

constexpr const char *kAudioSource = "audio_source";
constexpr const char *kThresholdDb = "threshold_db";
constexpr const char *kReleaseDelayMs = "release_delay_ms";

constexpr int kMinFps = 1;
constexpr int kMaxFps = 240;
constexpr int kDefaultBlinkMinIntervalMs = 3000;
constexpr int kDefaultBlinkMaxIntervalMs = 6000;
constexpr int kMaxIntervalMs = 1000000;
constexpr double kDefaultThresholdDb = -30.0;
constexpr int kDefaultReleaseDelayMs = 200;
constexpr int kMaxReleaseDelayMs = 2000;

constexpr uint32_t kMicAuxChannel = 3;
constexpr double kAudioRefreshIntervalS = 1.0;

uint32_t get_fps(obs_data_t *settings, const char *name)
{
	return static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, name), kMinFps, kMaxFps));
}

int get_interval_ms(obs_data_t *settings, const char *name)
{
	return static_cast<int>(std::clamp<long long>(obs_data_get_int(settings, name), 0, kMaxIntervalMs));
}

PoseConfig read_pose_config(obs_data_t *settings, const PoseKeys &keys)
{
	PoseConfig config;
	config.loop_folder = obs_data_get_string(settings, keys.loop_folder);
	config.loop_fps = get_fps(settings, keys.loop_fps);
	config.blink_folder = obs_data_get_string(settings, keys.blink_folder);
	config.blink_fps = get_fps(settings, keys.blink_fps);
	config.blink_min_interval_ms = get_interval_ms(settings, keys.blink_min_interval_ms);
	config.blink_max_interval_ms = get_interval_ms(settings, keys.blink_max_interval_ms);
	return config;
}

void set_pose_defaults(obs_data_t *settings, const PoseKeys &keys)
{
	obs_data_set_default_int(settings, keys.loop_fps, kDefaultFps);
	obs_data_set_default_int(settings, keys.blink_fps, kDefaultFps);
	obs_data_set_default_int(settings, keys.blink_min_interval_ms, kDefaultBlinkMinIntervalMs);
	obs_data_set_default_int(settings, keys.blink_max_interval_ms, kDefaultBlinkMaxIntervalMs);
}

obs_source_t *resolve_audio_source(const std::string &name)
{
	return name.empty() ? obs_get_output_source(kMicAuxChannel) : obs_get_source_by_name(name.c_str());
}

class EasyPngTuber {
public:
	explicit EasyPngTuber(obs_data_t *settings) : rng_(std::random_device{}()) { update(settings); }

	void update(obs_data_t *settings);
	void tick(float seconds);
	void render(gs_effect_t *effect);

	uint32_t width() const
	{
		std::lock_guard lock(mutex_);
		return width_;
	}

	uint32_t height() const
	{
		std::lock_guard lock(mutex_);
		return height_;
	}

private:
	void refresh_audio_source(double seconds);
	void update_talking_state(float peak_db, double seconds);

	mutable std::mutex mutex_;
	std::mt19937 rng_;

	Pose idle_;
	Pose talking_;
	Pose *active_ = nullptr;

	std::string audio_source_name_;
	double audio_refresh_s_ = 0.0;
	float threshold_db_ = static_cast<float>(kDefaultThresholdDb);
	double release_delay_s_ = kDefaultReleaseDelayMs / 1000.0;
	double talk_hold_s_ = 0.0;
	bool is_talking_ = false;

	uint32_t width_ = 0;
	uint32_t height_ = 0;

	AudioLevel audio_;
	OBSWeakSource attached_source_;
};

void EasyPngTuber::update(obs_data_t *settings)
{
	const PoseConfig idle_config = read_pose_config(settings, kIdleKeys);
	const PoseConfig talking_config = read_pose_config(settings, kTalkingKeys);

	PoseAssets idle_assets = idle_.load_assets(idle_config);
	PoseAssets talking_assets = talking_.load_assets(talking_config);

	PoseAssets replaced_idle;
	PoseAssets replaced_talking;

	std::lock_guard lock(mutex_);

	replaced_idle = idle_.replace(idle_config, std::move(idle_assets), rng_);
	replaced_talking = talking_.replace(talking_config, std::move(talking_assets), rng_);

	audio_source_name_ = obs_data_get_string(settings, kAudioSource);
	audio_refresh_s_ = 0.0;
	threshold_db_ = static_cast<float>(obs_data_get_double(settings, kThresholdDb));
	release_delay_s_ = obs_data_get_int(settings, kReleaseDelayMs) / 1000.0;

	width_ = std::max(idle_.width(), talking_.width());
	height_ = std::max(idle_.height(), talking_.height());
}

void EasyPngTuber::refresh_audio_source(double seconds)
{
	std::string name;
	{
		std::lock_guard lock(mutex_);
		audio_refresh_s_ -= seconds;
		if (audio_refresh_s_ > 0.0) {
			return;
		}
		audio_refresh_s_ = kAudioRefreshIntervalS;
		name = audio_source_name_;
	}

	OBSSourceAutoRelease source = resolve_audio_source(name);
	const bool is_attached = source ? obs_weak_source_references_source(attached_source_, source)
					: !attached_source_;
	if (is_attached) {
		return;
	}

	audio_.detach();
	attached_source_ = nullptr;
	if (source && audio_.attach(source)) {
		attached_source_ = OBSGetWeakRef(source);
	}
}

void EasyPngTuber::update_talking_state(float peak_db, double seconds)
{
	if (peak_db >= threshold_db_) {
		is_talking_ = true;
		talk_hold_s_ = release_delay_s_;
		return;
	}

	talk_hold_s_ -= seconds;
	if (talk_hold_s_ <= 0.0) {
		is_talking_ = false;
	}
}

void EasyPngTuber::tick(float seconds)
{
	refresh_audio_source(seconds);
	const float peak_db = audio_.consume_peak_db();

	std::lock_guard lock(mutex_);

	update_talking_state(peak_db, seconds);

	Pose *target = (is_talking_ && talking_.has_frames()) ? &talking_ : &idle_;
	if (target != active_) {
		active_ = target;
		active_->restart(rng_);
	}
	active_->tick(seconds, rng_);
}

void EasyPngTuber::render(gs_effect_t *effect)
{
	std::lock_guard lock(mutex_);

	if (!active_ || !active_->has_frames()) {
		return;
	}

	gs_texture_t *texture = active_->current_texture();
	const uint32_t texture_width = gs_texture_get_width(texture);
	const uint32_t texture_height = gs_texture_get_height(texture);

	const bool previous_srgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(true);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

	gs_effect_set_texture_srgb(gs_effect_get_param_by_name(effect, "image"), texture);

	gs_matrix_push();
	gs_matrix_translate3f(static_cast<float>(width_ - texture_width) / 2.0f,
			      static_cast<float>(height_ - texture_height) / 2.0f, 0.0f);
	gs_draw_sprite(texture, 0, texture_width, texture_height);
	gs_matrix_pop();

	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(previous_srgb);
}

obs_properties_t *add_animation_group(obs_properties_t *parent, const char *group_id, const char *group_text,
				      const char *folder_id, const char *fps_id)
{
	obs_properties_t *group = obs_properties_create();
	obs_properties_add_path(group, folder_id, obs_module_text("Folder"), OBS_PATH_DIRECTORY, nullptr, nullptr);
	obs_properties_add_int(group, fps_id, obs_module_text("Fps"), kMinFps, kMaxFps, 1);
	obs_properties_add_group(parent, group_id, obs_module_text(group_text), OBS_GROUP_NORMAL, group);
	return group;
}

void add_interval(obs_properties_t *props, const char *id, const char *text)
{
	obs_property_t *property = obs_properties_add_int(props, id, obs_module_text(text), 0, kMaxIntervalMs, 1);
	obs_property_int_set_suffix(property, " ms");
}

bool add_audio_source(void *param, obs_source_t *source)
{
	const bool is_audio_input = obs_source_get_type(source) == OBS_SOURCE_TYPE_INPUT &&
				    (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO);
	if (is_audio_input) {
		const char *name = obs_source_get_name(source);
		obs_property_list_add_string(static_cast<obs_property_t *>(param), name, name);
	}
	return true;
}

const char *source_get_name(void *)
{
	return obs_module_text("EasyPngTuber");
}

void *source_create(obs_data_t *settings, obs_source_t *)
{
	return new EasyPngTuber(settings);
}

void source_destroy(void *data)
{
	delete static_cast<EasyPngTuber *>(data);
}

void source_update(void *data, obs_data_t *settings)
{
	static_cast<EasyPngTuber *>(data)->update(settings);
}

void source_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_double(settings, kThresholdDb, kDefaultThresholdDb);
	obs_data_set_default_int(settings, kReleaseDelayMs, kDefaultReleaseDelayMs);
	set_pose_defaults(settings, kIdleKeys);
	set_pose_defaults(settings, kTalkingKeys);
}

obs_properties_t *source_get_properties(void *)
{
	obs_properties_t *props = obs_properties_create();

	obs_property_t *sources = obs_properties_add_list(props, kAudioSource, obs_module_text("Microphone"),
							  OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(sources, obs_module_text("DefaultMicAux"), "");
	obs_enum_sources(add_audio_source, sources);

	obs_properties_t *activation = obs_properties_create();
	obs_property_t *threshold = obs_properties_add_float_slider(activation, kThresholdDb,
								    obs_module_text("Threshold"), -60.0, 0.0, 0.1);
	obs_property_set_long_description(threshold, obs_module_text("ThresholdTooltip"));
	obs_property_t *release = obs_properties_add_int_slider(
		activation, kReleaseDelayMs, obs_module_text("ReleaseDelay"), 0, kMaxReleaseDelayMs, 10);
	obs_property_set_long_description(release, obs_module_text("ReleaseDelayTooltip"));
	obs_properties_add_group(props, "activation_group", obs_module_text("ActivationGroup"), OBS_GROUP_NORMAL,
				 activation);

	add_animation_group(props, "base_group", "BaseGroup", kIdleKeys.loop_folder, kIdleKeys.loop_fps);
	obs_properties_t *blink =
		add_animation_group(props, "blink_group", "BlinkGroup", kIdleKeys.blink_folder, kIdleKeys.blink_fps);
	add_interval(blink, kIdleKeys.blink_min_interval_ms, "MinInterval");
	add_interval(blink, kIdleKeys.blink_max_interval_ms, "MaxInterval");

	add_animation_group(props, "talking_group", "TalkingGroup", kTalkingKeys.loop_folder, kTalkingKeys.loop_fps);
	obs_properties_t *talking_blink = add_animation_group(props, "talking_blink_group", "TalkingBlinkGroup",
							      kTalkingKeys.blink_folder, kTalkingKeys.blink_fps);
	add_interval(talking_blink, kTalkingKeys.blink_min_interval_ms, "MinInterval");
	add_interval(talking_blink, kTalkingKeys.blink_max_interval_ms, "MaxInterval");

	return props;
}

void source_video_tick(void *data, float seconds)
{
	static_cast<EasyPngTuber *>(data)->tick(seconds);
}

void source_video_render(void *data, gs_effect_t *effect)
{
	static_cast<EasyPngTuber *>(data)->render(effect);
}

uint32_t source_get_width(void *data)
{
	return static_cast<EasyPngTuber *>(data)->width();
}

uint32_t source_get_height(void *data)
{
	return static_cast<EasyPngTuber *>(data)->height();
}

} // namespace

void register_easy_pngtuber_source()
{
	obs_source_info info = {};
	info.id = "easy_pngtuber_source";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB;
	info.icon_type = OBS_ICON_TYPE_IMAGE;
	info.get_name = source_get_name;
	info.create = source_create;
	info.destroy = source_destroy;
	info.update = source_update;
	info.get_defaults = source_get_defaults;
	info.get_properties = source_get_properties;
	info.video_tick = source_video_tick;
	info.video_render = source_video_render;
	info.get_width = source_get_width;
	info.get_height = source_get_height;

	obs_register_source(&info);
}
