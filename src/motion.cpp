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
constexpr double kSpinFinishSpeed = 0.5;
constexpr double kRestIntensity = 0.02;

constexpr double kDegreesPerStrength = 0.15;
constexpr double kPulsePerStrength = 0.001;
constexpr double kSquashPerStrength = 0.002;
constexpr double kWobbleSquashPerStrength = 0.001;
constexpr double kHeartbeatPerStrength = 0.002;
constexpr double kShakeDegreesPerStrength = 0.03;
constexpr double kShakeVertical = 0.5;
constexpr double kFloatDegreesPerStrength = 0.04;
constexpr double kFloatDrift = 0.3;

constexpr std::array<std::pair<std::string_view, MotionType>, 16> kMotionIds = {{
	{"up_down", MotionType::UpDown},
	{"left_right", MotionType::LeftRight},
	{"chaotic", MotionType::Chaotic},
	{"hop", MotionType::Hop},
	{"circle", MotionType::Circle},
	{"sway", MotionType::Sway},
	{"sway_top", MotionType::SwayTop},
	{"pulse", MotionType::Pulse},
	{"squash_stretch", MotionType::SquashStretch},
	{"shake", MotionType::Shake},
	{"bounce", MotionType::Bounce},
	{"wobble", MotionType::Wobble},
	{"heartbeat", MotionType::Heartbeat},
	{"rock", MotionType::Rock},
	{"spin", MotionType::Spin},
	{"float", MotionType::Float},
}};

double wander(double phase, double a, double b, double c)
{
	return (std::sin(phase * a) + std::sin(phase * b + 1.3) + std::sin(phase * c + 2.7)) / 3.0;
}

double radians(double degrees)
{
	return degrees * kTwoPi / 360.0;
}

double heartbeat(double phase)
{
	const double t = std::fmod(phase, kTwoPi) / kTwoPi;
	const auto bump = [t](double center, double width) {
		const double d = (t - center) / width;
		return std::exp(-d * d);
	};
	return std::min(1.0, bump(0.10, 0.05) + 0.7 * bump(0.28, 0.06));
}

uint32_t pad(double value)
{
	return static_cast<uint32_t>(std::ceil(std::max(0.0, value)));
}

MotionPadding rotation_padding(double angle, double pivot, double half_width, double height)
{
	const double top = -pivot * height;
	const double bottom = (1.0 - pivot) * height;
	double overshoot_x = 0.0;
	double overshoot_y = 0.0;
	for (const double sign : {-1.0, 1.0}) {
		const double sine = sign * std::sin(angle);
		const double cosine = std::cos(angle);
		for (const double x : {-half_width, half_width}) {
			for (const double y : {top, bottom}) {
				const double rotated_x = x * cosine - y * sine;
				const double rotated_y = x * sine + y * cosine;
				overshoot_x = std::max(overshoot_x, std::abs(rotated_x) - half_width);
				overshoot_y = std::max({overshoot_y, top - rotated_y, rotated_y - bottom});
			}
		}
	}
	return {pad(overshoot_x), pad(overshoot_y)};
}

MotionPadding operator+(const MotionPadding &a, const MotionPadding &b)
{
	return {a.x + b.x, a.y + b.y};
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
	if (target > 0.0 && intensity_ < kRestIntensity && (config.type == MotionType::Hop || config.type == MotionType::Heartbeat)) {
		phase_ = 0.0;
	}
	intensity_ += (target - intensity_) * (1.0 - std::exp(-kEaseRate * seconds));
	phase_ += kTwoPi * config.speed_hz * seconds;
	if (config.type != MotionType::Spin) {
		spin_angle_ = 0.0;
	}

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
		next.pivot = config.type == MotionType::SwayTop ? 0.0f : 1.0f;
		next.rotation_rad = static_cast<float>(wave * radians(amount * kDegreesPerStrength));
		break;
	case MotionType::Pulse:
		next.scale_x = next.scale_y = static_cast<float>(1.0 + wave * amount * kPulsePerStrength);
		break;
	case MotionType::SquashStretch:
		next.scale_y = static_cast<float>(1.0 + wave * amount * kSquashPerStrength);
		next.scale_x = 1.0f / next.scale_y;
		break;
	case MotionType::Shake:
		next.pivot = 0.5f;
		next.x = static_cast<float>(wander(phase_, 2.3, 3.1, 4.3) * amount);
		next.y = static_cast<float>(wander(phase_, 2.9, 3.7, 4.7) * amount * kShakeVertical);
		next.rotation_rad = static_cast<float>(wander(phase_, 2.1, 3.3, 4.9) * radians(amount * kShakeDegreesPerStrength));
		break;
	case MotionType::Bounce: {
		const double lift = std::abs(std::sin(phase_ / 2.0));
		next.y = static_cast<float>(-lift * amount);
		next.scale_y = static_cast<float>(1.0 + (2.0 * lift - 1.0) * amount * kSquashPerStrength);
		next.scale_x = 1.0f / next.scale_y;
		break;
	}
	case MotionType::Wobble:
		next.rotation_rad = static_cast<float>(wave * radians(amount * kDegreesPerStrength));
		next.scale_y = static_cast<float>(1.0 + std::cos(phase_ * 2.0) * amount * kWobbleSquashPerStrength);
		next.scale_x = 1.0f / next.scale_y;
		break;
	case MotionType::Heartbeat:
		next.scale_x = next.scale_y = static_cast<float>(1.0 + heartbeat(phase_) * amount * kHeartbeatPerStrength);
		break;
	case MotionType::Rock:
		next.pivot = 0.5f;
		next.rotation_rad = static_cast<float>(wave * radians(amount * kDegreesPerStrength));
		break;
	case MotionType::Spin: {
		const double rate = kTwoPi * config.speed_hz;
		if (target > 0.0) {
			spin_angle_ = std::fmod(spin_angle_ + rate * intensity_ * seconds, kTwoPi);
		} else if (spin_angle_ > 0.0) {
			spin_angle_ += rate * std::max(intensity_, kSpinFinishSpeed) * seconds;
			if (spin_angle_ >= kTwoPi) {
				spin_angle_ = 0.0;
			}
		}
		next.scale_x = static_cast<float>(std::cos(spin_angle_));
		break;
	}
	case MotionType::Float:
		next.pivot = 0.5f;
		next.x = static_cast<float>(std::sin(phase_ * 0.7 + 2.0) * amount * kFloatDrift);
		next.y = static_cast<float>(wave * amount);
		next.rotation_rad = static_cast<float>(std::sin(phase_ * 0.5 + 1.0) * radians(amount * kFloatDegreesPerStrength));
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
	case MotionType::SwayTop:
		return rotation_padding(radians(strength * kDegreesPerStrength), config.type == MotionType::SwayTop ? 0.0 : 1.0,
					half_width, height);
	case MotionType::Rock:
		return rotation_padding(radians(strength * kDegreesPerStrength), 0.5, half_width, height);
	case MotionType::Shake:
		return MotionPadding{pad(strength), pad(strength * kShakeVertical)} +
		       rotation_padding(radians(strength * kShakeDegreesPerStrength), 0.5, half_width, height);
	case MotionType::Bounce: {
		const double stretch = strength * kSquashPerStrength;
		return {pad(half_width * (1.0 / (1.0 - stretch) - 1.0)), pad(strength + height * stretch)};
	}
	case MotionType::Wobble: {
		const double stretch = strength * kWobbleSquashPerStrength;
		return MotionPadding{pad(half_width * (1.0 / (1.0 - stretch) - 1.0)), pad(height * stretch)} +
		       rotation_padding(radians(strength * kDegreesPerStrength), 1.0, half_width, height);
	}
	case MotionType::Heartbeat: {
		const double grow = strength * kHeartbeatPerStrength;
		return {pad(half_width * grow), pad(height * grow)};
	}
	case MotionType::Spin:
		return {};
	case MotionType::Float:
		return MotionPadding{pad(strength * kFloatDrift), pad(strength)} +
		       rotation_padding(radians(strength * kFloatDegreesPerStrength), 0.5, half_width, height);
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
