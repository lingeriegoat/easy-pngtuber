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

#include <cstdint>
#include <optional>
#include <string>

enum class MotionType {
	None,
	UpDown,
	LeftRight,
	Chaotic,
	Hop,
	Circle,
	Sway,
	SwayTop,
	Pulse,
	SquashStretch,
	Shake,
	Bounce,
	Wobble,
	Heartbeat,
	Rock,
	Spin,
	Float,
};

struct MotionConfig {
	MotionType type = MotionType::None;
	double speed_hz = 0.0;
	float strength = 0.0f;
};

struct MotionTransform {
	float x = 0.0f;
	float y = 0.0f;
	float scale_x = 1.0f;
	float scale_y = 1.0f;
	float rotation_rad = 0.0f;
	float pivot = 1.0f;
};

struct MotionPadding {
	uint32_t x = 0;
	uint32_t y = 0;
};

MotionType motion_type_from_id(const std::string &id);

class Motion {
public:
	void configure(const MotionConfig &config, const std::optional<MotionConfig> &yelling_override);
	void tick(double seconds, bool active, bool yelling);

	const MotionTransform &transform() const { return transform_; }
	void reset()
	{
		transform_ = {};
		phase_ = spin_angle_ = intensity_ = 0.0;
	}
	void set_canvas(uint32_t width, uint32_t height);
	const MotionPadding &padding() const { return padding_; }

private:
	MotionPadding compute_padding(const MotionConfig &config) const;
	MotionPadding compute_padding() const;

	MotionConfig config_;
	std::optional<MotionConfig> yelling_override_;
	MotionTransform transform_;
	double phase_ = 0.0;
	double spin_angle_ = 0.0;
	double intensity_ = 0.0;
	uint32_t canvas_width_ = 0;
	uint32_t canvas_height_ = 0;
	MotionPadding padding_;
};
