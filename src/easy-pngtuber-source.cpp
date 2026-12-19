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

#include "animation.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <random>
#include <string>

namespace {

constexpr const char *kBaseFolder = "base_folder";
constexpr const char *kBaseFps = "base_fps";
constexpr const char *kBlinkFolder = "blink_folder";
constexpr const char *kBlinkFps = "blink_fps";
constexpr const char *kBlinkMinIntervalMs = "blink_min_interval_ms";
constexpr const char *kBlinkMaxIntervalMs = "blink_max_interval_ms";

constexpr int kDefaultFps = 12;
constexpr int kMinFps = 1;
constexpr int kMaxFps = 240;
constexpr int kDefaultBlinkMinIntervalMs = 3000;
constexpr int kDefaultBlinkMaxIntervalMs = 6000;
constexpr int kMaxIntervalMs = 1000000;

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
	void schedule_blink();

	mutable std::mutex mutex_;
	std::mt19937 rng_;

	std::string base_folder_;
	std::string blink_folder_;
	std::unique_ptr<Animation> base_;
	std::unique_ptr<Animation> blink_;

	uint32_t base_fps_ = kDefaultFps;
	uint32_t blink_fps_ = kDefaultFps;
	int blink_min_interval_ms_ = kDefaultBlinkMinIntervalMs;
	int blink_max_interval_ms_ = kDefaultBlinkMaxIntervalMs;

	double base_elapsed_s_ = 0.0;
	double blink_elapsed_s_ = 0.0;
	double blink_wait_s_ = 0.0;
	bool is_blinking_ = false;

	uint32_t width_ = 0;
	uint32_t height_ = 0;
};

uint32_t get_fps(obs_data_t *settings, const char *name)
{
	return static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, name), kMinFps, kMaxFps));
}

int get_interval_ms(obs_data_t *settings, const char *name)
{
	return static_cast<int>(std::clamp<long long>(obs_data_get_int(settings, name), 0, kMaxIntervalMs));
}

void EasyPngTuber::update(obs_data_t *settings)
{
	const std::string base_folder = obs_data_get_string(settings, kBaseFolder);
	const std::string blink_folder = obs_data_get_string(settings, kBlinkFolder);
	const bool reload_base = base_folder != base_folder_;
	const bool reload_blink = blink_folder != blink_folder_;

	std::unique_ptr<Animation> replaced_base;
	std::unique_ptr<Animation> replaced_blink;
	if (reload_base) {
		replaced_base = Animation::load(base_folder);
	}
	if (reload_blink) {
		replaced_blink = Animation::load(blink_folder);
	}

	std::lock_guard lock(mutex_);

	if (reload_base) {
		base_.swap(replaced_base);
		base_folder_ = base_folder;
	}
	if (reload_blink) {
		blink_.swap(replaced_blink);
		blink_folder_ = blink_folder;
	}

	base_fps_ = get_fps(settings, kBaseFps);
	blink_fps_ = get_fps(settings, kBlinkFps);
	blink_min_interval_ms_ = get_interval_ms(settings, kBlinkMinIntervalMs);
	blink_max_interval_ms_ = get_interval_ms(settings, kBlinkMaxIntervalMs);

	width_ = std::max(base_ ? base_->width() : 0u, blink_ ? blink_->width() : 0u);
	height_ = std::max(base_ ? base_->height() : 0u, blink_ ? blink_->height() : 0u);

	is_blinking_ = false;
	schedule_blink();
}

void EasyPngTuber::schedule_blink()
{
	const int upper_ms = std::max(blink_min_interval_ms_, blink_max_interval_ms_);
	std::uniform_int_distribution<int> interval_ms(blink_min_interval_ms_, upper_ms);
	blink_wait_s_ = interval_ms(rng_) / 1000.0;
}

void EasyPngTuber::tick(float seconds)
{
	std::lock_guard lock(mutex_);

	if (!base_) {
		return;
	}

	const double base_duration_s = static_cast<double>(base_->frame_count()) / base_fps_;
	base_elapsed_s_ = std::fmod(base_elapsed_s_ + seconds, base_duration_s);

	if (!blink_) {
		return;
	}

	if (is_blinking_) {
		blink_elapsed_s_ += seconds;
		if (blink_elapsed_s_ * blink_fps_ >= static_cast<double>(blink_->frame_count())) {
			is_blinking_ = false;
			schedule_blink();
		}
		return;
	}

	blink_wait_s_ -= seconds;
	if (blink_wait_s_ <= 0.0) {
		is_blinking_ = true;
		blink_elapsed_s_ = 0.0;
	}
}

void EasyPngTuber::render(gs_effect_t *effect)
{
	std::lock_guard lock(mutex_);

	if (!base_) {
		return;
	}

	const Animation &animation = is_blinking_ ? *blink_ : *base_;
	const double elapsed_s = is_blinking_ ? blink_elapsed_s_ : base_elapsed_s_;
	const uint32_t fps = is_blinking_ ? blink_fps_ : base_fps_;

	gs_texture_t *texture = animation.texture(static_cast<size_t>(elapsed_s * fps) % animation.frame_count());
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
	obs_data_set_default_int(settings, kBaseFps, kDefaultFps);
	obs_data_set_default_int(settings, kBlinkFps, kDefaultFps);
	obs_data_set_default_int(settings, kBlinkMinIntervalMs, kDefaultBlinkMinIntervalMs);
	obs_data_set_default_int(settings, kBlinkMaxIntervalMs, kDefaultBlinkMaxIntervalMs);
}

obs_properties_t *source_get_properties(void *)
{
	obs_properties_t *props = obs_properties_create();

	add_animation_group(props, "base_group", "BaseGroup", kBaseFolder, kBaseFps);

	obs_properties_t *blink_group =
		add_animation_group(props, "blink_group", "BlinkGroup", kBlinkFolder, kBlinkFps);
	add_interval(blink_group, kBlinkMinIntervalMs, "MinInterval");
	add_interval(blink_group, kBlinkMaxIntervalMs, "MaxInterval");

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
