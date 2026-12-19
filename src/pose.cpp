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

#include "pose.hpp"

#include <algorithm>
#include <cmath>

namespace {

std::shared_ptr<Animation> reuse_or_load(const std::string &folder, const std::string &previous_folder,
					 const std::shared_ptr<Animation> &previous, bool force_reload)
{
	if (previous && !force_reload && folder == previous_folder) {
		return previous;
	}
	return Animation::load(folder);
}

double random_wait_s(int min_ms, int max_ms, std::mt19937 &rng)
{
	std::uniform_int_distribution<int> interval_ms(min_ms, std::max(min_ms, max_ms));
	return interval_ms(rng) / 1000.0;
}

uint32_t max_width(const PoseAssets &assets)
{
	return std::max({assets.loop ? assets.loop->width() : 0u, assets.blink ? assets.blink->width() : 0u,
			 assets.idle ? assets.idle->width() : 0u});
}

uint32_t max_height(const PoseAssets &assets)
{
	return std::max({assets.loop ? assets.loop->height() : 0u, assets.blink ? assets.blink->height() : 0u,
			 assets.idle ? assets.idle->height() : 0u});
}

} // namespace

PoseAssets Pose::load_assets(const PoseConfig &next, bool force_reload) const
{
	PoseAssets assets;
	assets.loop = reuse_or_load(next.loop_folder, config_.loop_folder, assets_.loop, force_reload);
	assets.blink = reuse_or_load(next.blink_folder, config_.blink_folder, assets_.blink, force_reload);
	assets.idle = reuse_or_load(next.idle_folder, config_.idle_folder, assets_.idle, force_reload);
	return assets;
}

PoseAssets Pose::replace(const PoseConfig &config, PoseAssets assets, std::mt19937 &rng)
{
	PoseAssets replaced = std::move(assets_);
	config_ = config;
	assets_ = std::move(assets);
	restart(rng);
	return replaced;
}

void Pose::restart(std::mt19937 &rng)
{
	loop_elapsed_s_ = 0.0;
	blink_elapsed_s_ = 0.0;
	is_blinking_ = false;
	idle_elapsed_s_ = 0.0;
	is_idling_ = false;
	schedule_blink(rng);
	schedule_idle(rng);
}

void Pose::schedule_blink(std::mt19937 &rng)
{
	blink_wait_s_ = random_wait_s(config_.blink_min_interval_ms, config_.blink_max_interval_ms, rng);
}

void Pose::schedule_idle(std::mt19937 &rng)
{
	idle_wait_s_ = random_wait_s(config_.idle_min_interval_ms, config_.idle_max_interval_ms, rng);
}

void Pose::tick(double seconds, std::mt19937 &rng)
{
	if (!assets_.loop) {
		return;
	}

	const double loop_duration_s = static_cast<double>(assets_.loop->frame_count()) / config_.loop_fps;
	loop_elapsed_s_ = std::fmod(loop_elapsed_s_ + seconds, loop_duration_s);

	if (is_idling_) {
		idle_elapsed_s_ += seconds;
		if (idle_elapsed_s_ * config_.idle_fps >= static_cast<double>(assets_.idle->frame_count())) {
			is_idling_ = false;
			schedule_idle(rng);
		}
		return;
	}

	if (assets_.idle) {
		idle_wait_s_ -= seconds;
		if (idle_wait_s_ <= 0.0 && !is_blinking_) {
			is_idling_ = true;
			idle_elapsed_s_ = 0.0;
			return;
		}
	}

	if (!assets_.blink) {
		return;
	}

	if (is_blinking_) {
		blink_elapsed_s_ += seconds;
		if (blink_elapsed_s_ * config_.blink_fps >= static_cast<double>(assets_.blink->frame_count())) {
			is_blinking_ = false;
			schedule_blink(rng);
		}
		return;
	}

	blink_wait_s_ -= seconds;
	if (blink_wait_s_ <= 0.0) {
		is_blinking_ = true;
		blink_elapsed_s_ = 0.0;
	}
}

uint32_t Pose::width() const
{
	return max_width(assets_);
}

uint32_t Pose::height() const
{
	return max_height(assets_);
}

gs_texture_t *Pose::current_texture() const
{
	const Animation *animation = assets_.loop.get();
	double elapsed_s = loop_elapsed_s_;
	uint32_t fps = config_.loop_fps;

	if (is_idling_) {
		animation = assets_.idle.get();
		elapsed_s = idle_elapsed_s_;
		fps = config_.idle_fps;
	} else if (is_blinking_ && assets_.blink) {
		animation = assets_.blink.get();
		elapsed_s = blink_elapsed_s_;
		fps = config_.blink_fps;
	}

	return animation->texture(static_cast<size_t>(elapsed_s * fps) % animation->frame_count());
}
