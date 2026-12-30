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
#include <vector>

constexpr double kDefaultFps = 4.0;

struct PoseConfig {
	std::string loop_folder;
	double loop_fps = kDefaultFps;
	bool loop_finish = false;
	std::string blink_folder;
	double blink_fps = kDefaultFps;
	bool blink_finish = false;
	int blink_min_interval_ms = 0;
	int blink_max_interval_ms = 0;
	std::string idle_folder;
	double idle_fps = kDefaultFps;
	bool idle_finish = false;
	int idle_min_interval_ms = 0;
	int idle_max_interval_ms = 0;
};

struct PoseAssets {
	std::shared_ptr<Animation> loop;
	std::shared_ptr<Animation> blink;
	std::shared_ptr<Animation> idle;
	bool loop_over_limit = false;
	bool blink_over_limit = false;
	bool idle_over_limit = false;
};

class Pose {
public:
	const PoseConfig &config() const { return config_; }
	PoseAssets load_assets(const PoseConfig &next, bool force_reload, Reclaimable &reclaimable) const;
	void append_replaced(const PoseConfig &next, bool force_reload, std::vector<const Animation *> &replaced) const;
	PoseAssets replace(const PoseConfig &config, PoseAssets assets, std::mt19937 &rng);
	void append_over_limit_folders(std::vector<std::string> &folders) const;

	void restart(std::mt19937 &rng);
	void tick(double seconds, std::mt19937 &rng, bool leaving);
	bool must_finish(double seconds) const;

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
