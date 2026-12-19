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

#pragma once

#include "animation.hpp"

#include <cstdint>
#include <memory>
#include <random>
#include <string>

constexpr uint32_t kDefaultFps = 12;

struct PoseConfig {
	std::string loop_folder;
	uint32_t loop_fps = kDefaultFps;
	std::string blink_folder;
	uint32_t blink_fps = kDefaultFps;
	int blink_min_interval_ms = 0;
	int blink_max_interval_ms = 0;
	std::string idle_folder;
	uint32_t idle_fps = kDefaultFps;
	int idle_min_interval_ms = 0;
	int idle_max_interval_ms = 0;
};

struct PoseAssets {
	std::shared_ptr<Animation> loop;
	std::shared_ptr<Animation> blink;
	std::shared_ptr<Animation> idle;
};

class Pose {
public:
	PoseAssets load_assets(const PoseConfig &next, bool force_reload) const;
	PoseAssets replace(const PoseConfig &config, PoseAssets assets, std::mt19937 &rng);

	void restart(std::mt19937 &rng);
	void tick(double seconds, std::mt19937 &rng);

	bool has_frames() const { return assets_.loop != nullptr; }
	uint32_t width() const;
	uint32_t height() const;
	gs_texture_t *current_texture() const;

private:
	void schedule_blink(std::mt19937 &rng);
	void schedule_idle(std::mt19937 &rng);

	PoseConfig config_;
	PoseAssets assets_;

	double loop_elapsed_s_ = 0.0;
	double blink_elapsed_s_ = 0.0;
	double blink_wait_s_ = 0.0;
	bool is_blinking_ = false;

	double idle_elapsed_s_ = 0.0;
	double idle_wait_s_ = 0.0;
	bool is_idling_ = false;
};
