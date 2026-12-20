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

#include "motion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>

namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr double kEaseRate = 10.0;

constexpr double kDegreesPerStrength = 0.15;
constexpr double kPulsePerStrength = 0.001;
constexpr double kSquashPerStrength = 0.002;

constexpr std::array<std::pair<std::string_view, MotionType>, 9> kMotionIds = {{
	{"up_down", MotionType::UpDown},
	{"left_right", MotionType::LeftRight},
	{"chaotic", MotionType::Chaotic},
	{"hop", MotionType::Hop},
	{"circle", MotionType::Circle},
	{"sway", MotionType::Sway},
	{"sway_top", MotionType::SwayTop},
	{"pulse", MotionType::Pulse},
	{"squash_stretch", MotionType::SquashStretch},
}};

double wander(double phase, double a, double b, double c)
{
	return (std::sin(phase * a) + std::sin(phase * b + 1.3) + std::sin(phase * c + 2.7)) / 3.0;
}

uint32_t pad(double value)
{
	return static_cast<uint32_t>(std::ceil(std::max(0.0, value)));
}

} // namespace

MotionType motion_type_from_id(const std::string &id)
{
	for (const auto &[name, type] : kMotionIds) {
		if (id == name) {
			return type;
		}
	}
	return MotionType::None;
}

void Motion::configure(const MotionConfig &config, const std::optional<MotionConfig> &yelling_override)
{
	config_ = config;
	yelling_override_ = yelling_override;
	padding_ = compute_padding();
}

void Motion::set_canvas(uint32_t width, uint32_t height)
{
	canvas_width_ = width;
	canvas_height_ = height;
	padding_ = compute_padding();
}

void Motion::tick(double seconds, bool active, bool yelling)
{
	const MotionConfig &config = yelling && yelling_override_ ? *yelling_override_ : config_;
	const double target = active && config.type != MotionType::None ? 1.0 : 0.0;
	intensity_ += (target - intensity_) * (1.0 - std::exp(-kEaseRate * seconds));
	phase_ += kTwoPi * config.speed_hz * seconds;

	const double amount = intensity_ * config.strength;
	const double wave = std::sin(phase_);
	MotionTransform next;

	switch (config.type) {
	case MotionType::UpDown:
		next.y = static_cast<float>(wave * amount);
		break;
	case MotionType::LeftRight:
		next.x = static_cast<float>(wave * amount);
		break;
	case MotionType::Chaotic:
		next.x = static_cast<float>(wander(phase_, 1.0, 1.618, 2.414) * amount);
		next.y = static_cast<float>(wander(phase_, 1.272, 1.932, 2.718) * amount);
		break;
	case MotionType::Hop:
		next.y = static_cast<float>(-std::abs(std::sin(phase_ / 2.0)) * amount);
		break;
	case MotionType::Circle:
		next.x = static_cast<float>(std::cos(phase_) * amount);
		next.y = static_cast<float>(wave * amount);
		break;
	case MotionType::Sway:
	case MotionType::SwayTop:
		next.pivot_top = config.type == MotionType::SwayTop;
		next.rotation_rad = static_cast<float>(wave * amount * kDegreesPerStrength * kTwoPi / 360.0);
		break;
	case MotionType::Pulse:
		next.scale_x = next.scale_y = static_cast<float>(1.0 + wave * amount * kPulsePerStrength);
		break;
	case MotionType::SquashStretch:
		next.scale_y = static_cast<float>(1.0 + wave * amount * kSquashPerStrength);
		next.scale_x = 1.0f / next.scale_y;
		break;
	case MotionType::None:
		break;
	}

	transform_ = next;
}

MotionPadding Motion::compute_padding() const
{
	MotionPadding padding = compute_padding(config_);
	if (yelling_override_) {
		const MotionPadding other = compute_padding(*yelling_override_);
		padding.x = std::max(padding.x, other.x);
		padding.y = std::max(padding.y, other.y);
	}
	return padding;
}

MotionPadding Motion::compute_padding(const MotionConfig &config) const
{
	const double strength = config.strength;
	const double half_width = canvas_width_ / 2.0;
	const double height = canvas_height_;

	switch (config.type) {
	case MotionType::UpDown:
	case MotionType::Hop:
		return {0, pad(strength)};
	case MotionType::LeftRight:
		return {pad(strength), 0};
	case MotionType::Chaotic:
	case MotionType::Circle:
		return {pad(strength), pad(strength)};
	case MotionType::Sway:
	case MotionType::SwayTop: {
		const double angle = strength * kDegreesPerStrength * kTwoPi / 360.0;
		return {pad(half_width * (std::cos(angle) - 1.0) + height * std::sin(angle)),
			pad(half_width * std::sin(angle))};
	}
	case MotionType::Pulse: {
		const double grow = strength * kPulsePerStrength;
		return {pad(half_width * grow), pad(height * grow)};
	}
	case MotionType::SquashStretch: {
		const double stretch = strength * kSquashPerStrength;
		return {pad(half_width * (1.0 / (1.0 - stretch) - 1.0)), pad(height * stretch)};
	}
	case MotionType::None:
		break;
	}
	return {};
}
