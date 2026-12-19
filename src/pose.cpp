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
					 const std::shared_ptr<Animation> &previous)
{
	if (previous && folder == previous_folder) {
		return previous;
	}
	return Animation::load(folder);
}

} // namespace

PoseAssets Pose::load_assets(const PoseConfig &next) const
{
	PoseAssets assets;
	assets.loop = reuse_or_load(next.loop_folder, config_.loop_folder, assets_.loop);
	assets.blink = reuse_or_load(next.blink_folder, config_.blink_folder, assets_.blink);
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
	schedule_blink(rng);
}

void Pose::schedule_blink(std::mt19937 &rng)
{
	const int upper_ms = std::max(config_.blink_min_interval_ms, config_.blink_max_interval_ms);
	std::uniform_int_distribution<int> interval_ms(config_.blink_min_interval_ms, upper_ms);
	blink_wait_s_ = interval_ms(rng) / 1000.0;
}

void Pose::tick(double seconds, std::mt19937 &rng)
{
	if (!assets_.loop) {
		return;
	}

	const double loop_duration_s = static_cast<double>(assets_.loop->frame_count()) / config_.loop_fps;
	loop_elapsed_s_ = std::fmod(loop_elapsed_s_ + seconds, loop_duration_s);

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
	return std::max(assets_.loop ? assets_.loop->width() : 0u, assets_.blink ? assets_.blink->width() : 0u);
}

uint32_t Pose::height() const
{
	return std::max(assets_.loop ? assets_.loop->height() : 0u, assets_.blink ? assets_.blink->height() : 0u);
}

gs_texture_t *Pose::current_texture() const
{
	const bool show_blink = is_blinking_ && assets_.blink;
	const Animation &animation = show_blink ? *assets_.blink : *assets_.loop;
	const double elapsed_s = show_blink ? blink_elapsed_s_ : loop_elapsed_s_;
	const uint32_t fps = show_blink ? config_.blink_fps : config_.loop_fps;

	return animation.texture(static_cast<size_t>(elapsed_s * fps) % animation.frame_count());
}
