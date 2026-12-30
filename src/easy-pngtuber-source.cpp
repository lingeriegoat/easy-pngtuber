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
#include "discord-session.hpp"
#include "guard.hpp"
#include "motion.hpp"
#include "pose.hpp"

#include <obs-module.h>
#include <obs.hpp>
#include <graphics/srgb.h>
#include <util/dstr.h>
#include <util/platform.h>

#include <algorithm>
#include <set>
#include <cctype>
#include <initializer_list>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

struct PoseKeys {
	const char *loop_folder;
	const char *loop_fps;
	const char *loop_finish;
	const char *blink_folder;
	const char *blink_fps;
	const char *blink_finish;
	const char *blink_min_interval_ms;
	const char *blink_max_interval_ms;
};

struct MotionKeys {
	const char *type;
	const char *speed;
	const char *strength;
};

enum Level : size_t {
	kIdle,
	kNormal,
	kLoud,
	kYelling,
	kLevelCount,
};

struct LevelSpec {
	PoseKeys keys;
	const char *threshold_key;
	double default_threshold_db;
	const char *activation_group_id;
	const char *activation_group_text;
	const char *pose_group_id;
	const char *pose_group_text;
	const char *blink_group_id;
	const char *blink_group_text;
};

constexpr std::array<LevelSpec, kLevelCount> kLevels = {{
	{{"base_folder", "base_fps", "base_finish", "blink_folder", "blink_fps", "blink_finish", "blink_min_interval_ms", "blink_max_interval_ms"},
	 nullptr,
	 0.0,
	 nullptr,
	 nullptr,
	 "base_group",
	 "BaseGroup",
	 "blink_group",
	 "BlinkGroup"},
	{{"talking_folder", "talking_fps", "talking_finish", "talking_blink_folder", "talking_blink_fps", "talking_blink_finish", "talking_blink_min_interval_ms",
	  "talking_blink_max_interval_ms"},
	 "threshold_db",
	 -30.0,
	 "activation_group",
	 "ActivationGroup",
	 "talking_group",
	 "TalkingGroup",
	 "talking_blink_group",
	 "TalkingBlinkGroup"},
	{{"loud_folder", "loud_fps", "loud_finish", "loud_blink_folder", "loud_blink_fps", "loud_blink_finish", "loud_blink_min_interval_ms",
	  "loud_blink_max_interval_ms"},
	 "loud_threshold_db",
	 -20.0,
	 "loud_activation_group",
	 "LoudActivationGroup",
	 "loud_group",
	 "LoudGroup",
	 "loud_blink_group",
	 "LoudBlinkGroup"},
	{{"yelling_folder", "yelling_fps", "yelling_finish", "yelling_blink_folder", "yelling_blink_fps", "yelling_blink_finish", "yelling_blink_min_interval_ms",
	  "yelling_blink_max_interval_ms"},
	 "yelling_threshold_db",
	 -9.0,
	 "yelling_activation_group",
	 "YellingActivationGroup",
	 "yelling_group",
	 "YellingGroup",
	 "yelling_blink_group",
	 "YellingBlinkGroup"},
}};

constexpr const char *kAudioSource = "audio_source";
constexpr const char *kReleaseDelayMs = "release_delay_ms";
constexpr const char *kActivationDelayMs = "activation_delay_ms";
constexpr const char *kAvatarRoot = "avatar_root";
constexpr const char *kAvatarRootFill = "avatar_root_fill";
constexpr const char *kAvatarRootResult = "avatar_root_result";
constexpr int kMaxActivationDelayMs = 1000;
constexpr double kActivationGapS = 0.05;
constexpr const char *kDiscordMode = "discord_mode";
constexpr const char *kDiscordStatus = "discord_status";
constexpr const char *kDiscordClientId = "discord_client_id";
constexpr const char *kDiscordClientSecret = "discord_client_secret";
constexpr const char *kDiscordAuthorize = "discord_authorize";
constexpr const char *kDiscordForget = "discord_forget";
constexpr const char *kDiscordUserPick = "discord_user_pick";
constexpr const char *kDiscordRefresh = "discord_refresh";
constexpr const char *kDiscordUserId = "discord_user_id";
constexpr const char *kDiscordUserName = "discord_user_name";
constexpr const char *kDiscordHideAbsent = "discord_hide_absent";
constexpr const char *kDiscordMuteDisable = "discord_mute_disable";
constexpr const char *kDiscordMuteSource = "discord_mute_source";
constexpr const char *kIdleFolder = "base_idle_folder";
constexpr const char *kIdleFps = "base_idle_fps";
constexpr const char *kIdleFinish = "base_idle_finish";
constexpr const char *kIdleMinIntervalMs = "base_idle_min_interval_ms";
constexpr const char *kIdleMaxIntervalMs = "base_idle_max_interval_ms";
constexpr const char *kIdleGroup = "base_idle_group";
constexpr const char *kReloadImages = "reload_images";
constexpr const char *kClearSuffix = "_clear";
constexpr const char *kGeneralGroup = "general_group";
constexpr const char *kFlipHorizontal = "flip_horizontal";
constexpr const char *kFlipVertical = "flip_vertical";
constexpr const char *kUnloadWhenHidden = "unload_when_hidden";
constexpr MotionKeys kMotionKeys = {"motion_type", "motion_speed", "motion_strength"};
constexpr MotionKeys kYellingMotionKeys = {"yelling_motion_type", "yelling_motion_speed", "yelling_motion_strength"};
constexpr const char *kMotionGroup = "motion_group";
constexpr const char *kYellingMotionOverride = "yelling_motion_override";
constexpr const char *kYellingMotionGroup = "yelling_motion_group";
constexpr const char *kExportSettingsPath = "export_settings_path";
constexpr const char *kImportSettingsPath = "import_settings_path";
constexpr const char *kIdleGreyEnabled = "idle_grey_enabled";
constexpr const char *kIdleGreyStrength = "idle_grey_strength";
constexpr const char *kIdleGreyDimness = "idle_grey_dimness";
constexpr const char *kIdleGreyDelayMs = "idle_grey_delay_ms";
constexpr const char *kIdleGreySmooth = "idle_grey_smooth";
constexpr const char *kIdleGreyTransitionMs = "idle_grey_transition_ms";
constexpr const char *kIdleGreyGroup = "idle_grey_group";
constexpr int kDefaultIdleGreyStrength = 100;
constexpr int kDefaultIdleGreyDimness = 30;
constexpr int kDefaultIdleGreyDelayMs = 1000;
constexpr int kMaxIdleGreyDelayMs = 5000;
constexpr int kDefaultIdleGreyTransitionMs = 200;
constexpr int kMaxIdleGreyTransitionMs = 2000;
constexpr const char *kAvatarEffect = R"effect(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float grey_amount;
uniform float dim_amount;
uniform float3 tint_color;
uniform float tint_amount;
uniform float brightness;
uniform float opacity;
uniform float hue_cos;
uniform float hue_sin;
uniform float saturation;

sampler_state def_sampler {
	Filter = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv = vert_in.uv;
	return vert_out;
}

float4 PSAvatar(VertInOut vert_in) : TARGET
{
	float4 rgba = image.Sample(def_sampler, vert_in.uv);
	float3 rgb = rgba.rgb;

	float3 hue_r = float3(0.213 + hue_cos * 0.787 - hue_sin * 0.213, 0.715 - hue_cos * 0.715 - hue_sin * 0.715, 0.072 - hue_cos * 0.072 + hue_sin * 0.928);
	float3 hue_g = float3(0.213 - hue_cos * 0.213 + hue_sin * 0.143, 0.715 + hue_cos * 0.285 + hue_sin * 0.140, 0.072 - hue_cos * 0.072 - hue_sin * 0.283);
	float3 hue_b = float3(0.213 - hue_cos * 0.213 - hue_sin * 0.787, 0.715 - hue_cos * 0.715 + hue_sin * 0.715, 0.072 + hue_cos * 0.928 + hue_sin * 0.072);
	rgb = float3(dot(rgb, hue_r), dot(rgb, hue_g), dot(rgb, hue_b));

	float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
	rgb = max(lerp(float3(luma, luma, luma), rgb, saturation), 0.0);
	rgb = lerp(rgb, tint_color * rgba.a, tint_amount);
	rgb = rgb * brightness;

	luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
	rgb = lerp(rgb, float3(luma, luma, luma), grey_amount) * (1.0 - dim_amount);

	return float4(rgb, rgba.a) * opacity;
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader = PSAvatar(vert_in);
	}
}
)effect";
constexpr const char *kColorEnabled = "color_enabled";
constexpr const char *kColorPerState = "color_per_state";
constexpr const char *kColorTransitionMs = "color_transition_ms";
constexpr const char *kColorGroup = "color_group";
constexpr int kDefaultColorTransitionMs = 200;
constexpr int kMaxColorTransitionMs = 2000;
constexpr int kDefaultColorPulseSpeed = 20;
constexpr long long kDefaultTintColor = 0xFF0000FF;
constexpr double kTwoPi = 6.283185307179586;
constexpr const char *kAttributionDivider = "attribution_divider";
constexpr const char *kAttributionText = "attribution_text";
constexpr const char *kGithubInfo = "github_info";
constexpr const char *kGithubInfoHtml = "<a href=\"https://github.com/lingeriegoat/easy-pngtuber\">github.com/lingeriegoat/easy-pngtuber</a>";

constexpr double kMinFps = 0.01;
constexpr double kMaxFps = 240.0;
constexpr double kFpsStep = 1.0;
constexpr int kDefaultBlinkMinIntervalMs = 6000;
constexpr int kDefaultBlinkMaxIntervalMs = 16000;
constexpr int kMaxIntervalMs = 1000000;
constexpr int kMinIdleIntervalMs = 1;
constexpr int kMaxIdleIntervalMs = 10000000;
constexpr int kDefaultIdleMinIntervalMs = 5 * 60 * 1000;
constexpr int kDefaultIdleMaxIntervalMs = 20 * 60 * 1000;
constexpr int kDefaultReleaseDelayMs = 200;
constexpr int kMinReleaseDelayMs = 50;
constexpr int kMaxReleaseDelayMs = 2000;
constexpr int kMinMotionSpeed = 1;
constexpr int kMaxMotionSpeed = 100;
constexpr int kDefaultMotionSpeed = 50;
constexpr int kMaxMotionStrength = 200;
constexpr int kDefaultMotionStrength = 20;
constexpr double kMotionHzPerSpeed = 0.06;

constexpr uint32_t kMicAuxChannel = 3;
constexpr double kAudioRefreshIntervalS = 1.0;

double get_fps(obs_data_t *settings, const char *name)
{
	return std::fmin(std::fmax(obs_data_get_double(settings, name), kMinFps), kMaxFps);
}

int get_interval_ms(obs_data_t *settings, const char *name, int min_ms, int max_ms)
{
	return static_cast<int>(std::clamp<long long>(obs_data_get_int(settings, name), min_ms, max_ms));
}

void read_idle_config(obs_data_t *settings, PoseConfig &config)
{
	config.idle_folder = obs_data_get_string(settings, kIdleFolder);
	config.idle_fps = get_fps(settings, kIdleFps);
	config.idle_finish = obs_data_get_bool(settings, kIdleFinish);
	config.idle_min_interval_ms =
		get_interval_ms(settings, kIdleMinIntervalMs, kMinIdleIntervalMs, kMaxIdleIntervalMs);
	config.idle_max_interval_ms =
		get_interval_ms(settings, kIdleMaxIntervalMs, kMinIdleIntervalMs, kMaxIdleIntervalMs);
}

PoseConfig read_pose_config(obs_data_t *settings, const PoseKeys &keys)
{
	PoseConfig config;
	config.loop_folder = obs_data_get_string(settings, keys.loop_folder);
	config.loop_fps = get_fps(settings, keys.loop_fps);
	config.loop_finish = obs_data_get_bool(settings, keys.loop_finish);
	config.blink_folder = obs_data_get_string(settings, keys.blink_folder);
	config.blink_fps = get_fps(settings, keys.blink_fps);
	config.blink_finish = obs_data_get_bool(settings, keys.blink_finish);
	config.blink_min_interval_ms = get_interval_ms(settings, keys.blink_min_interval_ms, 0, kMaxIntervalMs);
	config.blink_max_interval_ms = get_interval_ms(settings, keys.blink_max_interval_ms, 0, kMaxIntervalMs);
	return config;
}

struct ColorSetSpec {
	const char *prefix;
	const char *group_id;
	const char *group_text;
};

constexpr std::array<ColorSetSpec, kLevelCount + 1> kColorSets = {{
	{"color_default_", nullptr, nullptr},
	{"color_idle_", "color_idle_group", "ColorStateIdle"},
	{"color_normal_", "color_normal_group", "ColorStateNormal"},
	{"color_loud_", "color_loud_group", "ColorStateLoud"},
	{"color_yelling_", "color_yelling_group", "ColorStateYelling"},
}};

struct ColorKeys {
	std::string tint_color;
	std::string tint_strength;
	std::string brightness;
	std::string opacity;
	std::string hue;
	std::string saturation;
	std::string pulse_amount;
	std::string pulse_speed;

	explicit ColorKeys(const std::string &prefix)
		: tint_color(prefix + "tint_color"),
		  tint_strength(prefix + "tint_strength"),
		  brightness(prefix + "brightness"),
		  opacity(prefix + "opacity"),
		  hue(prefix + "hue"),
		  saturation(prefix + "saturation"),
		  pulse_amount(prefix + "pulse_amount"),
		  pulse_speed(prefix + "pulse_speed")
	{
	}

	std::vector<const char *> all() const
	{
		return {tint_color.c_str(), tint_strength.c_str(), brightness.c_str(), opacity.c_str(),
			hue.c_str(), saturation.c_str(), pulse_amount.c_str(), pulse_speed.c_str()};
	}
};

const ColorKeys &color_keys(size_t set)
{
	static const std::vector<ColorKeys> keys = [] {
		std::vector<ColorKeys> result;
		for (const ColorSetSpec &spec : kColorSets) {
			result.emplace_back(spec.prefix);
		}
		return result;
	}();
	return keys[set];
}

struct ColorParams {
	float tint_r = 1.0f;
	float tint_g = 0.0f;
	float tint_b = 0.0f;
	float tint_strength = 0.0f;
	float brightness = 1.0f;
	float opacity = 1.0f;
	float hue = 0.0f;
	float saturation = 1.0f;
	float pulse_amount = 0.0f;
	float pulse_hz = 0.0f;

	bool is_identity() const
	{
		return tint_strength < 0.001f && std::abs(brightness - 1.0f) < 0.001f && std::abs(opacity - 1.0f) < 0.001f &&
		       std::abs(hue) < 0.001f && std::abs(saturation - 1.0f) < 0.001f;
	}
};

ColorParams blend_color_params(const ColorParams &from, const ColorParams &to, float t)
{
	const auto mix = [t](float a, float b) {
		return a + (b - a) * t;
	};
	ColorParams out;
	out.tint_r = mix(from.tint_r, to.tint_r);
	out.tint_g = mix(from.tint_g, to.tint_g);
	out.tint_b = mix(from.tint_b, to.tint_b);
	out.tint_strength = mix(from.tint_strength, to.tint_strength);
	out.brightness = mix(from.brightness, to.brightness);
	out.opacity = mix(from.opacity, to.opacity);
	out.hue = mix(from.hue, to.hue);
	out.saturation = mix(from.saturation, to.saturation);
	out.pulse_amount = mix(from.pulse_amount, to.pulse_amount);
	out.pulse_hz = mix(from.pulse_hz, to.pulse_hz);
	return out;
}

ColorParams apply_color_pulse(const ColorParams &params, double phase)
{
	const float wave = 0.5f + 0.5f * static_cast<float>(std::sin(phase));
	const float mix = 1.0f - params.pulse_amount * (1.0f - wave);
	const auto toward = [mix](float identity, float value) {
		return identity + (value - identity) * mix;
	};
	ColorParams out = params;
	out.tint_strength = params.tint_strength * mix;
	out.brightness = toward(1.0f, params.brightness);
	out.opacity = toward(1.0f, params.opacity);
	out.hue = params.hue * mix;
	out.saturation = toward(1.0f, params.saturation);
	return out;
}

float read_percent(obs_data_t *settings, const char *key, long long max = 100)
{
	return static_cast<float>(std::clamp<long long>(obs_data_get_int(settings, key), 0, max)) / 100.0f;
}

ColorParams read_color_params(obs_data_t *settings, const ColorKeys &keys)
{
	const long long color = obs_data_get_int(settings, keys.tint_color.c_str());
	ColorParams params;
	params.tint_r = gs_srgb_nonlinear_to_linear(static_cast<float>(color & 0xFF) / 255.0f);
	params.tint_g = gs_srgb_nonlinear_to_linear(static_cast<float>((color >> 8) & 0xFF) / 255.0f);
	params.tint_b = gs_srgb_nonlinear_to_linear(static_cast<float>((color >> 16) & 0xFF) / 255.0f);
	params.tint_strength = read_percent(settings, keys.tint_strength.c_str());
	params.brightness = read_percent(settings, keys.brightness.c_str(), 200);
	params.opacity = read_percent(settings, keys.opacity.c_str());
	params.hue = static_cast<float>(std::clamp<long long>(obs_data_get_int(settings, keys.hue.c_str()), -180, 180) * (kTwoPi / 360.0));
	params.saturation = read_percent(settings, keys.saturation.c_str(), 200);
	params.pulse_amount = read_percent(settings, keys.pulse_amount.c_str());
	params.pulse_hz = static_cast<float>(
		std::clamp<long long>(obs_data_get_int(settings, keys.pulse_speed.c_str()), kMinMotionSpeed, kMaxMotionSpeed) * kMotionHzPerSpeed);
	return params;
}

MotionConfig read_motion_config(obs_data_t *settings, const MotionKeys &keys)
{
	MotionConfig config;
	config.type = motion_type_from_id(obs_data_get_string(settings, keys.type));
	config.speed_hz = std::clamp<long long>(obs_data_get_int(settings, keys.speed), kMinMotionSpeed, kMaxMotionSpeed) *
			  kMotionHzPerSpeed;
	config.strength = static_cast<float>(
		std::clamp<long long>(obs_data_get_int(settings, keys.strength), 0, kMaxMotionStrength));
	return config;
}

void set_motion_defaults(obs_data_t *settings, const MotionKeys &keys)
{
	obs_data_set_default_string(settings, keys.type, "none");
	obs_data_set_default_int(settings, keys.speed, kDefaultMotionSpeed);
	obs_data_set_default_int(settings, keys.strength, kDefaultMotionStrength);
}

std::string error_key(const char *folder_id)
{
	return std::string(folder_id) + "_error";
}

void set_error_default(obs_data_t *settings, const char *folder_id)
{
	obs_data_set_default_string(settings, error_key(folder_id).c_str(), obs_module_text("ImageLimitError"));
}

void set_pose_defaults(obs_data_t *settings, const PoseKeys &keys)
{
	set_error_default(settings, keys.loop_folder);
	set_error_default(settings, keys.blink_folder);
	obs_data_set_default_double(settings, keys.loop_fps, kDefaultFps);
	obs_data_set_default_bool(settings, keys.loop_finish, false);
	obs_data_set_default_double(settings, keys.blink_fps, kDefaultFps);
	obs_data_set_default_bool(settings, keys.blink_finish, false);
	obs_data_set_default_int(settings, keys.blink_min_interval_ms, kDefaultBlinkMinIntervalMs);
	obs_data_set_default_int(settings, keys.blink_max_interval_ms, kDefaultBlinkMaxIntervalMs);
}

bool is_discord_mode(obs_data_t *settings)
{
	return obs_data_get_bool(settings, kDiscordMode);
}

obs_source_t *resolve_audio_source(const std::string &name)
{
	return name.empty() ? obs_get_output_source(kMicAuxChannel) : obs_get_source_by_name(name.c_str());
}

class EasyPngTuber {
public:
	EasyPngTuber(obs_data_t *settings, obs_source_t *source)
		: rng_(std::random_device{}()), source_(source)
	{
		update(settings);
	}

	~EasyPngTuber()
	{
		if (avatar_effect_) {
			obs_enter_graphics();
			gs_effect_destroy(avatar_effect_);
			obs_leave_graphics();
		}
	}

	void update(obs_data_t *settings, bool force_reload = false);
	void reload();
	obs_source_t *source() const { return source_; }
	void tick(float seconds);
	void render();
	void save(obs_data_t *settings);
	bool authorize_discord();
	std::unique_lock<std::mutex> lock_settings() { return std::unique_lock(settings_mutex_); }

	bool credential_error() const
	{
		std::lock_guard lock(mutex_);
		return credential_error_;
	}

	void clear_credential_error()
	{
		std::lock_guard lock(mutex_);
		credential_error_ = false;
	}

	std::shared_ptr<DiscordSession> discord() const
	{
		std::lock_guard lock(mutex_);
		return discord_;
	}

	void set_pending_credential(const char *key, const char *value)
	{
		std::lock_guard lock(mutex_);
		(std::strcmp(key, kDiscordClientSecret) == 0 ? pending_client_secret_ : pending_client_id_) = value;
		credential_error_ = false;
	}

	bool is_over_limit(const std::string &folder) const
	{
		std::lock_guard lock(mutex_);
		return std::find(over_limit_folders_.begin(), over_limit_folders_.end(), folder) !=
		       over_limit_folders_.end();
	}

	uint32_t width() const
	{
		std::lock_guard lock(mutex_);
		return width_ + 2 * motion_.padding().x;
	}

	uint32_t height() const
	{
		std::lock_guard lock(mutex_);
		return height_ + 2 * motion_.padding().y;
	}

private:
	bool wants_images_loaded(bool showing) const { return !unload_when_hidden_ || showing; }
	void load_poses(const std::array<PoseConfig, kLevelCount> &configs, bool force_reload, bool load_images);
	void sync_image_residency(bool showing);
	void suspend();
	void detach_audio();
	size_t detect_mic_level(double seconds);
	bool is_mute_source_muted(double seconds);
	void refresh_audio_source(double seconds);
	size_t detect_level(float peak_db) const;
	void update_held_level(size_t detected, double seconds);
	size_t delay_activation(size_t detected, double seconds);
	Pose *select_pose();
	gs_effect_t *avatar_effect();

	std::mutex update_mutex_;
	std::mutex settings_mutex_;
	mutable std::mutex mutex_;
	std::mt19937 rng_;
	obs_source_t *source_;

	std::array<Pose, kLevelCount> poses_;
	std::array<float, kLevelCount> thresholds_db_ = {};
	Pose *active_ = nullptr;
	Motion motion_;
	bool flip_horizontal_ = false;
	bool flip_vertical_ = false;
	bool idle_grey_enabled_ = false;
	float idle_grey_strength_ = 0.0f;
	float idle_dimness_ = 0.0f;
	double idle_delay_s_ = kDefaultIdleGreyDelayMs / 1000.0;
	double idle_elapsed_s_ = 0.0;
	double idle_transition_s_ = 0.0;
	float idle_blend_ = 0.0f;
	gs_effect_t *avatar_effect_ = nullptr;
	bool avatar_effect_failed_ = false;
	bool color_enabled_ = false;
	bool color_per_state_ = false;
	double color_transition_s_ = 0.0;
	double color_phase_ = 0.0;
	std::array<ColorParams, kLevelCount + 1> color_sets_{};
	ColorParams color_current_;
	ColorParams color_effective_;

	std::shared_ptr<DiscordSession> discord_;
	std::string discord_user_id_;
	bool discord_hide_absent_ = false;
	bool discord_mute_disable_ = false;
	std::string mute_source_name_;
	double mute_refresh_s_ = 0.0;
	OBSWeakSource mute_source_;
	bool hidden_ = false;
	bool absent_ = false;
	std::string pending_client_id_;
	std::string pending_client_secret_;
	bool credential_error_ = false;
	uint64_t discord_revision_ = 0;

	std::string audio_source_name_;
	double audio_refresh_s_ = 0.0;
	double release_delay_s_ = kDefaultReleaseDelayMs / 1000.0;
	double hold_s_ = 0.0;
	double activation_delay_s_ = 0.0;
	double rise_s_ = 0.0;
	double rise_gap_s_ = 0.0;
	size_t rise_level_ = kIdle;
	bool rising_ = false;
	size_t held_level_ = kIdle;
	size_t shown_level_ = kIdle;

	std::vector<std::string> over_limit_folders_;
	bool unload_when_hidden_ = false;
	bool images_loaded_ = false;
	bool suspended_ = false;

	uint32_t width_ = 0;
	uint32_t height_ = 0;

	AudioLevel audio_;
	OBSWeakSource attached_source_;
};

void EasyPngTuber::load_poses(const std::array<PoseConfig, kLevelCount> &configs, bool force_reload, bool load_images)
{
	std::array<PoseAssets, kLevelCount> assets;
	if (load_images) {
		const bool force = force_reload || !images_loaded_;
		std::vector<const Animation *> outgoing;
		for (size_t level = 0; level < kLevelCount; ++level) {
			poses_[level].append_replaced(configs[level], force, outgoing);
		}
		Reclaimable reclaimable = Animation::find_reclaimable(outgoing);
		for (size_t level = 0; level < kLevelCount; ++level) {
			assets[level] = poses_[level].load_assets(configs[level], force, reclaimable);
		}
	}

	std::array<PoseAssets, kLevelCount> replaced;

	std::lock_guard lock(mutex_);

	for (size_t level = 0; level < kLevelCount; ++level) {
		replaced[level] = poses_[level].replace(configs[level], std::move(assets[level]), rng_);
	}
	images_loaded_ = load_images;

	over_limit_folders_.clear();
	for (const Pose &pose : poses_) {
		pose.append_over_limit_folders(over_limit_folders_);
	}

	if (load_images) {
		width_ = 0;
		height_ = 0;
		for (const Pose &pose : poses_) {
			width_ = std::max(width_, pose.width());
			height_ = std::max(height_, pose.height());
		}
		motion_.set_canvas(width_, height_);
	}
}

void EasyPngTuber::update(obs_data_t *settings, bool force_reload)
{
	std::lock_guard update_lock(update_mutex_);
	std::unique_lock settings_lock(settings_mutex_);

	const bool discord_mode = is_discord_mode(settings);
	std::shared_ptr<DiscordSession> discord = discord_mode ? DiscordSession::acquire() : nullptr;

	std::array<PoseConfig, kLevelCount> configs;
	for (size_t level = 0; level < kLevelCount; ++level) {
		if (discord_mode && level > kNormal) {
			continue;
		}
		configs[level] = read_pose_config(settings, kLevels[level].keys);
		if (level == kIdle) {
			read_idle_config(settings, configs[level]);
		}
	}

	unload_when_hidden_ = obs_data_get_bool(settings, kUnloadWhenHidden);
	settings_lock.unlock();
	load_poses(configs, force_reload, wants_images_loaded(obs_source_showing(source_)));
	settings_lock.lock();

	const MotionConfig motion = read_motion_config(settings, kMotionKeys);
	std::optional<MotionConfig> yelling_motion;
	if (!discord_mode && obs_data_get_bool(settings, kYellingMotionOverride)) {
		yelling_motion = read_motion_config(settings, kYellingMotionKeys);
	}

	std::lock_guard lock(mutex_);

	for (size_t level = kNormal; level < kLevelCount; ++level) {
		const double threshold_db = obs_data_get_double(settings, kLevels[level].threshold_key);
		thresholds_db_[level] = static_cast<float>(
			std::isfinite(threshold_db) ? threshold_db : kLevels[level].default_threshold_db);
	}
	if (discord_ != discord) {
		discord_revision_ = 0;
	}
	discord_.swap(discord);
	discord_user_id_ = obs_data_get_string(settings, kDiscordUserId);
	discord_hide_absent_ = obs_data_get_bool(settings, kDiscordHideAbsent);
	discord_mute_disable_ = obs_data_get_bool(settings, kDiscordMuteDisable);
	mute_source_name_ = obs_data_get_string(settings, kDiscordMuteSource);
	mute_refresh_s_ = 0.0;
	audio_source_name_ = obs_data_get_string(settings, kAudioSource);
	audio_refresh_s_ = 0.0;
	activation_delay_s_ =
		std::clamp<long long>(obs_data_get_int(settings, kActivationDelayMs), 0, kMaxActivationDelayMs) / 1000.0;
	release_delay_s_ =
		std::clamp<long long>(obs_data_get_int(settings, kReleaseDelayMs), kMinReleaseDelayMs, kMaxReleaseDelayMs) /
		1000.0;
	motion_.configure(motion, yelling_motion);
	flip_horizontal_ = obs_data_get_bool(settings, kFlipHorizontal);
	flip_vertical_ = obs_data_get_bool(settings, kFlipVertical);
	idle_grey_enabled_ = obs_data_get_bool(settings, kIdleGreyEnabled);
	idle_grey_strength_ = read_percent(settings, kIdleGreyStrength);
	idle_dimness_ = read_percent(settings, kIdleGreyDimness);
	idle_delay_s_ = std::clamp<long long>(obs_data_get_int(settings, kIdleGreyDelayMs), 0, kMaxIdleGreyDelayMs) / 1000.0;
	idle_transition_s_ = obs_data_get_bool(settings, kIdleGreySmooth)
				     ? std::clamp<long long>(obs_data_get_int(settings, kIdleGreyTransitionMs), 0, kMaxIdleGreyTransitionMs) / 1000.0
				     : 0.0;
	color_enabled_ = obs_data_get_bool(settings, kColorEnabled);
	color_per_state_ = obs_data_get_bool(settings, kColorPerState);
	color_transition_s_ = std::clamp<long long>(obs_data_get_int(settings, kColorTransitionMs), 0, kMaxColorTransitionMs) / 1000.0;
	for (size_t set = 0; set < color_sets_.size(); ++set) {
		color_sets_[set] = read_color_params(settings, color_keys(set));
	}
}

void EasyPngTuber::sync_image_residency(bool showing)
{
	// try_lock so the graphics thread never stalls behind a settings update.
	std::unique_lock update_lock(update_mutex_, std::try_to_lock);
	const bool want_loaded = wants_images_loaded(showing);
	if (!update_lock || images_loaded_ == want_loaded) {
		return;
	}

	std::array<PoseConfig, kLevelCount> configs;
	{
		std::lock_guard lock(mutex_);
		for (size_t level = 0; level < kLevelCount; ++level) {
			configs[level] = poses_[level].config();
		}
	}
	load_poses(configs, false, want_loaded);
}

void EasyPngTuber::suspend()
{
	if (suspended_) {
		return;
	}
	suspended_ = true;

	detach_audio();

	std::lock_guard lock(mutex_);
	audio_refresh_s_ = 0.0;
	held_level_ = kIdle;
	shown_level_ = kIdle;
	hold_s_ = 0.0;
	rising_ = false;
}

bool EasyPngTuber::is_mute_source_muted(double seconds)
{
	std::string name;
	bool refresh = false;
	{
		std::lock_guard lock(mutex_);
		mute_refresh_s_ -= seconds;
		if (mute_refresh_s_ <= 0.0) {
			mute_refresh_s_ = kAudioRefreshIntervalS;
			name = mute_source_name_;
			refresh = true;
		}
	}
	if (refresh) {
		OBSSourceAutoRelease found = resolve_audio_source(name);
		mute_source_ = found ? OBSGetWeakRef(found) : OBSWeakSource();
	}
	OBSSourceAutoRelease source = obs_weak_source_get_source(mute_source_);
	return source && obs_source_muted(source);
}

void EasyPngTuber::detach_audio()
{
	audio_.detach();
	attached_source_ = nullptr;
	audio_.consume_peak_db();
}

void EasyPngTuber::save(obs_data_t *settings)
{
	const auto settings_lock = lock_settings();
	obs_data_erase(settings, kDiscordClientId);
	obs_data_erase(settings, kDiscordClientSecret);

	if (const auto session = discord()) {
		const std::string name = session->name_of(obs_data_get_string(settings, kDiscordUserId));
		if (!name.empty()) {
			obs_data_set_string(settings, kDiscordUserName, name.c_str());
		}
	}
}

bool EasyPngTuber::authorize_discord()
{
	const auto session = discord();
	if (!session) {
		return false;
	}
	const bool has_login = session->snapshot().status != DiscordStatus::NeedsSetup;

	std::string client_id;
	std::string client_secret;
	bool valid = false;
	{
		std::lock_guard lock(mutex_);
		valid = pending_client_id_.empty() == pending_client_secret_.empty() &&
			(has_login || !pending_client_id_.empty());
		credential_error_ = !valid;
		if (valid) {
			client_id.swap(pending_client_id_);
			client_secret.swap(pending_client_secret_);
		} else {
			client_id = pending_client_id_;
			client_secret = pending_client_secret_;
		}
	}
	if (valid) {
		session->authorize(std::move(client_id), std::move(client_secret));
		return false;
	}
	OBSDataAutoRelease settings = obs_source_get_settings(source_);
	const auto settings_lock = lock_settings();
	obs_data_set_string(settings, kDiscordClientId, client_id.c_str());
	obs_data_set_string(settings, kDiscordClientSecret, client_secret.c_str());
	return true;
}

void EasyPngTuber::reload()
{
	log_message(LOG_INFO, "reloading all images");
	OBSDataAutoRelease settings = obs_source_get_settings(source_);
	if (settings) {
		update(settings, true);
	}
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

size_t EasyPngTuber::detect_level(float peak_db) const
{
	for (size_t level = kYelling; level > kIdle; --level) {
		if (peak_db >= thresholds_db_[level]) {
			return level;
		}
	}
	return kIdle;
}

size_t EasyPngTuber::delay_activation(size_t detected, double seconds)
{
	if (rising_) {
		rise_s_ += seconds;
	}
	if (detected <= held_level_) {
		rise_gap_s_ += seconds;
		rising_ = rising_ && rise_gap_s_ <= kActivationGapS;
		return detected;
	}
	if (!rising_) {
		rising_ = true;
		rise_s_ = 0.0;
		rise_level_ = detected;
	}
	rise_gap_s_ = 0.0;
	rise_level_ = std::min(rise_level_, detected);
	if (rise_s_ < activation_delay_s_) {
		return held_level_;
	}
	rising_ = false;
	return rise_level_;
}

void EasyPngTuber::update_held_level(size_t detected, double seconds)
{
	detected = delay_activation(detected, seconds);
	if (detected != kIdle && detected >= held_level_) {
		held_level_ = detected;
		hold_s_ = release_delay_s_;
		return;
	}

	hold_s_ -= seconds;
	if (hold_s_ <= 0.0) {
		held_level_ = detected;
	}
}

Pose *EasyPngTuber::select_pose()
{
	for (size_t level = shown_level_; level > kIdle; --level) {
		if (poses_[level].has_frames()) {
			return &poses_[level];
		}
	}
	return &poses_[kIdle];
}

size_t EasyPngTuber::detect_mic_level(double seconds)
{
	refresh_audio_source(seconds);
	float peak_db = audio_.consume_peak_db();
	if (attached_source_) {
		OBSSourceAutoRelease attached = obs_weak_source_get_source(attached_source_);
		if (attached && obs_source_muted(attached)) {
			peak_db = -std::numeric_limits<float>::infinity();
		}
	}

	std::lock_guard lock(mutex_);
	return detect_level(peak_db);
}

void EasyPngTuber::tick(float seconds)
{
	const bool showing = obs_source_showing(source_);
	sync_image_residency(showing);
	if (!showing) {
		suspend();
		return;
	}

	std::shared_ptr<DiscordSession> discord;
	std::string user_id;
	bool discord_changed = false;
	bool hide_absent = false;
	bool mute_disable = false;
	{
		std::lock_guard lock(mutex_);
		discord = discord_;
		user_id = discord_user_id_;
		hide_absent = discord_hide_absent_;
		mute_disable = discord_mute_disable_;
		if (discord && discord_revision_ != discord->revision()) {
			discord_revision_ = discord->revision();
			discord_changed = true;
		}
	}
	if (discord_changed) {
		obs_source_update_properties(source_);
	}

	const bool muted = discord && mute_disable && is_mute_source_muted(seconds);
	const bool absent = discord && (muted || !discord->is_present(user_id));
	const bool hidden = absent && hide_absent;
	if (hidden) {
		suspend();
		std::lock_guard lock(mutex_);
		hidden_ = true;
		absent_ = true;
		idle_elapsed_s_ = 0.0;
		idle_blend_ = 0.0f;
		return;
	}

	suspended_ = false;

	size_t detected = kIdle;
	if (discord) {
		if (attached_source_) {
			detach_audio();
		}
		detected = discord->is_speaking(user_id) ? kNormal : kIdle;
	} else {
		detected = detect_mic_level(seconds);
	}

	std::lock_guard lock(mutex_);

	const bool became_absent = absent && (!absent_ || hidden_);
	absent_ = absent;
	hidden_ = false;

	update_held_level(detected, seconds);
	if (absent || !active_ || !active_->must_finish(seconds)) {
		shown_level_ = held_level_;
	}
	idle_elapsed_s_ = shown_level_ == kIdle ? idle_elapsed_s_ + seconds : 0.0;
	const float grey_target = idle_grey_enabled_ && shown_level_ == kIdle && idle_elapsed_s_ >= idle_delay_s_ ? 1.0f : 0.0f;
	if (idle_transition_s_ > 0.0) {
		const float step = static_cast<float>(seconds / idle_transition_s_);
		idle_blend_ += std::clamp(grey_target - idle_blend_, -step, step);
	} else {
		idle_blend_ = grey_target;
	}

	const ColorParams color_target = color_enabled_ ? color_sets_[color_per_state_ ? shown_level_ + 1 : 0] : ColorParams{};
	const float color_blend = color_transition_s_ > 0.0 ? 1.0f - std::exp(-5.0f * seconds / static_cast<float>(color_transition_s_)) : 1.0f;
	color_current_ = blend_color_params(color_current_, color_target, color_blend);
	color_phase_ = absent ? 0.0 : color_phase_ + kTwoPi * color_current_.pulse_hz * seconds;
	color_effective_ = apply_color_pulse(color_current_, color_phase_);

	Pose *target = select_pose();
	if (target != active_ || became_absent) {
		active_ = target;
		active_->restart(rng_);
	}
	if (absent) {
		motion_.reset();
		return;
	}
	active_->tick(seconds, rng_, held_level_ != shown_level_);
	motion_.tick(seconds, shown_level_ != kIdle, shown_level_ == kYelling);
}

gs_effect_t *EasyPngTuber::avatar_effect()
{
	if (!avatar_effect_ && !avatar_effect_failed_) {
		char *error = nullptr;
		avatar_effect_ = gs_effect_create(kAvatarEffect, "easy-pngtuber-avatar.effect", &error);
		if (!avatar_effect_) {
			avatar_effect_failed_ = true;
			log_message(LOG_ERROR, std::string("avatar effect failed: ") + (error ? error : "unknown error"));
		}
		bfree(error);
	}
	return avatar_effect_;
}

void EasyPngTuber::render()
{
	std::lock_guard lock(mutex_);

	if (hidden_ || !active_ || !active_->has_frames()) {
		return;
	}

	gs_texture_t *texture = active_->current_texture();
	gs_effect_t *custom_effect = idle_blend_ > 0.0f || !color_effective_.is_identity() ? avatar_effect() : nullptr;
	gs_effect_t *effect = custom_effect ? custom_effect : obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_eparam_t *image = effect ? gs_effect_get_param_by_name(effect, "image") : nullptr;
	if (!texture || !image) {
		return;
	}

	if (custom_effect) {
		const auto set_float = [effect](const char *name, float value) {
			gs_effect_set_float(gs_effect_get_param_by_name(effect, name), value);
		};
		const ColorParams &color = color_effective_;
		vec3 tint;
		vec3_set(&tint, color.tint_r, color.tint_g, color.tint_b);
		gs_effect_set_vec3(gs_effect_get_param_by_name(effect, "tint_color"), &tint);
		set_float("tint_amount", color.tint_strength);
		set_float("brightness", color.brightness);
		set_float("opacity", color.opacity);
		set_float("hue_cos", std::cos(color.hue));
		set_float("hue_sin", std::sin(color.hue));
		set_float("saturation", color.saturation);
		set_float("grey_amount", idle_grey_strength_ * idle_blend_);
		set_float("dim_amount", idle_dimness_ * idle_blend_);
	}

	const uint32_t texture_width = gs_texture_get_width(texture);
	const uint32_t texture_height = gs_texture_get_height(texture);

	const bool previous_srgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(true);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

	gs_effect_set_texture_srgb(image, texture);

	const MotionPadding padding = motion_.padding();
	const MotionTransform &motion = motion_.transform();
	const float pivot_x = padding.x + width_ / 2.0f;
	const float pivot_y = padding.y + motion.pivot * static_cast<float>(height_);
	gs_matrix_push();
	const float center_y = padding.y + height_ / 2.0f;
	gs_matrix_translate3f(pivot_x, center_y, 0.0f);
	gs_matrix_scale3f(flip_horizontal_ ? -1.0f : 1.0f, flip_vertical_ ? -1.0f : 1.0f, 1.0f);
	gs_matrix_translate3f(-pivot_x, -center_y, 0.0f);
	gs_matrix_translate3f(pivot_x + motion.x, pivot_y + motion.y, 0.0f);
	gs_matrix_rotaa4f(0.0f, 0.0f, 1.0f, motion.rotation_rad);
	gs_matrix_scale3f(motion.scale_x, motion.scale_y, 1.0f);
	gs_matrix_translate3f(-static_cast<float>(texture_width) / 2.0f,
			      padding.y + (static_cast<float>(height_) - static_cast<float>(texture_height)) / 2.0f - pivot_y,
			      0.0f);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(texture, 0, texture_width, texture_height);
	}
	gs_matrix_pop();

	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(previous_srgb);
}

struct PropertyContext {
	obs_data_t *settings;
	EasyPngTuber *tuber;
};

bool on_clear_folder_clicked(obs_properties_t *, obs_property_t *button, void *data);

bool on_folder_modified(obs_properties_t *, obs_property_t *, obs_data_t *)
{
	return true;
}

obs_properties_t *add_animation_group(obs_properties_t *parent, const PropertyContext &context, const char *group_id,
				      const char *group_text, const char *folder_id, const char *fps_id,
				      const char *finish_id)
{
	obs_properties_t *group = obs_properties_create();
	obs_property_t *folder = obs_properties_add_path(group, folder_id, obs_module_text("Folder"), OBS_PATH_DIRECTORY, nullptr, nullptr);
	obs_property_set_modified_callback(folder, on_folder_modified);
	obs_properties_add_button2(group, (std::string(folder_id) + kClearSuffix).c_str(), obs_module_text("ClearFolder"), on_clear_folder_clicked, context.tuber);

	const bool over_limit = context.tuber && context.tuber->is_over_limit(obs_data_get_string(context.settings, folder_id));
	obs_property_t *error = obs_properties_add_text(group, error_key(folder_id).c_str(), "", OBS_TEXT_INFO);
	obs_property_text_set_info_type(error, OBS_TEXT_INFO_ERROR);
	obs_property_text_set_info_word_wrap(error, true);
	obs_property_set_visible(error, over_limit);

	obs_properties_add_bool(group, finish_id, obs_module_text("FinishAnimation"));
	obs_properties_add_float(group, fps_id, obs_module_text("Fps"), kMinFps, kMaxFps, kFpsStep);
	obs_properties_add_group(parent, group_id, obs_module_text(group_text), OBS_GROUP_NORMAL, group);
	return group;
}

std::string interval_suffix(long long total_ms)
{
	constexpr std::array<std::pair<long long, const char *>, 5> units = {{
		{24LL * 60 * 60 * 1000, "d"},
		{60LL * 60 * 1000, "h"},
		{60LL * 1000, "m"},
		{1000, "s"},
		{1, "ms"},
	}};

	if (total_ms < 1000) {
		return " ms";
	}

	std::string readable;
	for (const auto &[unit_ms, label] : units) {
		const long long count = total_ms / unit_ms;
		total_ms %= unit_ms;
		if (count > 0) {
			readable += (readable.empty() ? "" : ":") + std::to_string(count) + label;
		}
	}
	return " ms  (" + readable + ")";
}

bool on_interval_modified(void *, obs_properties_t *, obs_property_t *property, obs_data_t *settings)
{
	const long long value = obs_data_get_int(settings, obs_property_name(property));
	obs_property_int_set_suffix(property, interval_suffix(value).c_str());
	return true;
}

void add_interval(obs_properties_t *props, obs_data_t *settings, const char *id, const char *text, int min_ms,
		  int max_ms)
{
	obs_property_t *property = obs_properties_add_int(props, id, obs_module_text(text), min_ms, max_ms, 1);
	obs_property_int_set_suffix(property, interval_suffix(obs_data_get_int(settings, id)).c_str());
	obs_property_set_modified_callback2(property, on_interval_modified, nullptr);
}

void add_idle_group(obs_properties_t *props, const PropertyContext &context)
{
	obs_properties_t *idle = add_animation_group(props, context, kIdleGroup, "IdleGroup", kIdleFolder, kIdleFps,
						     kIdleFinish);
	add_interval(idle, context.settings, kIdleMinIntervalMs, "MinInterval", kMinIdleIntervalMs, kMaxIdleIntervalMs);
	add_interval(idle, context.settings, kIdleMaxIntervalMs, "MaxInterval", kMinIdleIntervalMs, kMaxIdleIntervalMs);
}

bool add_audio_source(void *param, obs_source_t *source)
{
	const bool is_audio_input = obs_source_get_type(source) == OBS_SOURCE_TYPE_INPUT && (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO);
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

template<typename Fn>
void with_tuber(void *data, const char *where, Fn &&fn)
{
	if (data) {
		guarded(where, [&] { fn(*static_cast<EasyPngTuber *>(data)); });
	}
}

bool on_clear_folder_clicked(obs_properties_t *, obs_property_t *button, void *data)
{
	std::string folder_id = obs_property_name(button);
	folder_id.resize(folder_id.size() - std::strlen(kClearSuffix));
	with_tuber(data, "clear folder", [&](EasyPngTuber &tuber) {
		OBSDataAutoRelease settings = obs_source_get_settings(tuber.source());
		{
			const auto settings_lock = tuber.lock_settings();
			obs_data_set_string(settings, folder_id.c_str(), "");
		}
		obs_source_update(tuber.source(), settings);
	});
	return true;
}

bool on_reload_clicked(obs_properties_t *, obs_property_t *, void *data)
{
	with_tuber(data, "reload", [](EasyPngTuber &tuber) { tuber.reload(); });
	return true;
}

void add_motion_options(obs_properties_t *group, const MotionKeys &keys)
{
	obs_property_t *type = obs_properties_add_list(group, keys.type, obs_module_text("MotionType"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(type, obs_module_text("MotionNone"), "none");
	obs_property_list_add_string(type, obs_module_text("MotionUpDown"), "up_down");
	obs_property_list_add_string(type, obs_module_text("MotionLeftRight"), "left_right");
	obs_property_list_add_string(type, obs_module_text("MotionChaotic"), "chaotic");
	obs_property_list_add_string(type, obs_module_text("MotionHop"), "hop");
	obs_property_list_add_string(type, obs_module_text("MotionCircle"), "circle");
	obs_property_list_add_string(type, obs_module_text("MotionSway"), "sway");
	obs_property_list_add_string(type, obs_module_text("MotionSwayTop"), "sway_top");
	obs_property_list_add_string(type, obs_module_text("MotionPulse"), "pulse");
	obs_property_list_add_string(type, obs_module_text("MotionSquashStretch"), "squash_stretch");
	obs_property_list_add_string(type, obs_module_text("MotionShake"), "shake");
	obs_property_list_add_string(type, obs_module_text("MotionBounce"), "bounce");
	obs_property_list_add_string(type, obs_module_text("MotionWobble"), "wobble");
	obs_property_list_add_string(type, obs_module_text("MotionHeartbeat"), "heartbeat");
	obs_property_list_add_string(type, obs_module_text("MotionRock"), "rock");
	obs_property_list_add_string(type, obs_module_text("MotionSpin"), "spin");
	obs_property_list_add_string(type, obs_module_text("MotionFloat"), "float");

	obs_property_t *speed = obs_properties_add_int_slider(group, keys.speed, obs_module_text("MotionSpeed"), kMinMotionSpeed, kMaxMotionSpeed, 1);
	obs_property_set_long_description(speed, obs_module_text("MotionSpeedTooltip"));

	obs_property_t *strength = obs_properties_add_int_slider(group, keys.strength, obs_module_text("MotionStrength"), 0, kMaxMotionStrength, 1);
	obs_property_set_long_description(strength, obs_module_text("MotionStrengthTooltip"));
}

void add_motion_group(obs_properties_t *props)
{
	obs_properties_t *group = obs_properties_create();
	add_motion_options(group, kMotionKeys);
	obs_properties_add_group(props, kMotionGroup, obs_module_text("MotionGroup"), OBS_GROUP_NORMAL, group);
}

bool set_options_enabled(obs_properties_t *group, const std::vector<const char *> &keys, bool enabled)
{
	bool changed = false;
	for (const char *key : keys) {
		obs_property_t *property = obs_properties_get(group, key);
		if (property && obs_property_enabled(property) != enabled) {
			obs_property_set_enabled(property, enabled);
			changed = true;
		}
	}
	return changed;
}

bool set_options_visible(obs_properties_t *group, const std::vector<const char *> &keys, bool visible)
{
	bool changed = false;
	for (const char *key : keys) {
		obs_property_t *property = obs_properties_get(group, key);
		if (property && obs_property_visible(property) != visible) {
			obs_property_set_visible(property, visible);
			changed = true;
		}
	}
	return changed;
}

bool set_yelling_options_enabled(obs_properties_t *group, bool enabled)
{
	return set_options_enabled(group, {kYellingMotionKeys.type, kYellingMotionKeys.speed, kYellingMotionKeys.strength}, enabled);
}

bool on_yelling_override_modified(obs_properties_t *group, obs_property_t *, obs_data_t *settings)
{
	return set_yelling_options_enabled(group, obs_data_get_bool(settings, kYellingMotionOverride));
}

void add_yelling_motion_group(obs_properties_t *props, obs_data_t *settings)
{
	obs_properties_t *group = obs_properties_create();
	obs_property_t *override_toggle = obs_properties_add_bool(group, kYellingMotionOverride, obs_module_text("YellingMotionOverride"));
	obs_property_set_modified_callback(override_toggle, on_yelling_override_modified);

	add_motion_options(group, kYellingMotionKeys);
	set_yelling_options_enabled(group, obs_data_get_bool(settings, kYellingMotionOverride));
	obs_properties_add_group(props, kYellingMotionGroup, obs_module_text("YellingMotionGroup"), OBS_GROUP_NORMAL, group);
}

enum class SettingType { Int,
			 Bool,
			 String,
			 Double };

struct SettingKey {
	const char *name;
	SettingType type;
};

std::vector<SettingKey> backup_keys()
{
	std::vector<SettingKey> keys = {
		{kAudioSource, SettingType::String},
		{kDiscordMode, SettingType::Bool},
		{kDiscordUserId, SettingType::String},
		{kDiscordUserName, SettingType::String},
		{kDiscordHideAbsent, SettingType::Bool},
		{kDiscordMuteDisable, SettingType::Bool},
		{kDiscordMuteSource, SettingType::String},
		{kReleaseDelayMs, SettingType::Int},
		{kActivationDelayMs, SettingType::Int},
		{kAvatarRoot, SettingType::String},
		{kUnloadWhenHidden, SettingType::Bool},
		{kFlipHorizontal, SettingType::Bool},
		{kFlipVertical, SettingType::Bool},
		{kIdleFolder, SettingType::String},
		{kIdleFps, SettingType::Double},
		{kIdleFinish, SettingType::Bool},
		{kIdleMinIntervalMs, SettingType::Int},
		{kIdleMaxIntervalMs, SettingType::Int},
		{kYellingMotionOverride, SettingType::Bool},
		{kIdleGreyEnabled, SettingType::Bool},
		{kIdleGreyStrength, SettingType::Int},
		{kIdleGreyDimness, SettingType::Int},
		{kIdleGreyDelayMs, SettingType::Int},
		{kIdleGreySmooth, SettingType::Bool},
		{kIdleGreyTransitionMs, SettingType::Int},
		{kColorEnabled, SettingType::Bool},
		{kColorPerState, SettingType::Bool},
		{kColorTransitionMs, SettingType::Int},
	};
	for (size_t set = 0; set < kColorSets.size(); ++set) {
		for (const char *key : color_keys(set).all()) {
			keys.push_back({key, SettingType::Int});
		}
	}
	for (const MotionKeys *motion : {&kMotionKeys, &kYellingMotionKeys}) {
		keys.push_back({motion->type, SettingType::String});
		keys.push_back({motion->speed, SettingType::Int});
		keys.push_back({motion->strength, SettingType::Int});
	}
	for (const LevelSpec &spec : kLevels) {
		keys.push_back({spec.keys.loop_folder, SettingType::String});
		keys.push_back({spec.keys.loop_fps, SettingType::Double});
		keys.push_back({spec.keys.loop_finish, SettingType::Bool});
		keys.push_back({spec.keys.blink_folder, SettingType::String});
		keys.push_back({spec.keys.blink_fps, SettingType::Double});
		keys.push_back({spec.keys.blink_finish, SettingType::Bool});
		keys.push_back({spec.keys.blink_min_interval_ms, SettingType::Int});
		keys.push_back({spec.keys.blink_max_interval_ms, SettingType::Int});
		if (spec.threshold_key) {
			keys.push_back({spec.threshold_key, SettingType::Double});
		}
	}
	return keys;
}

void copy_setting(obs_data_t *from, obs_data_t *to, const SettingKey &key)
{
	switch (key.type) {
	case SettingType::Int:
		obs_data_set_int(to, key.name, obs_data_get_int(from, key.name));
		break;
	case SettingType::Bool:
		obs_data_set_bool(to, key.name, obs_data_get_bool(from, key.name));
		break;
	case SettingType::String:
		obs_data_set_string(to, key.name, obs_data_get_string(from, key.name));
		break;
	case SettingType::Double:
		obs_data_set_double(to, key.name, obs_data_get_double(from, key.name));
		break;
	}
}

std::string with_json_extension(std::string path)
{
	const char *ext = os_get_path_extension(path.c_str());
	if (ext && astrcmpi(ext, ".json") == 0) {
		return path;
	}
	if (ext) {
		path.resize(ext - path.c_str());
	}
	return path + ".json";
}

bool on_export_settings_modified(obs_properties_t *, obs_property_t *, obs_data_t *settings)
{
	return guarded<bool>("export settings", false, [&] {
		std::string path = obs_data_get_string(settings, kExportSettingsPath);
		if (path.empty()) {
			return false;
		}
		obs_data_set_string(settings, kExportSettingsPath, "");
		path = with_json_extension(std::move(path));

		OBSDataAutoRelease out = obs_data_create();
		for (const SettingKey &key : backup_keys()) {
			copy_setting(settings, out, key);
		}
		if (!obs_data_save_json_pretty_safe(out, path.c_str(), "tmp", "bak")) {
			log_message(LOG_ERROR, "failed to export settings to " + path);
		}
		return true;
	});
}

bool update_discord_visibility(obs_properties_t *props, obs_data_t *settings);

bool on_import_settings_modified(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
	return guarded<bool>("import settings", false, [&] {
		const std::string path = obs_data_get_string(settings, kImportSettingsPath);
		if (path.empty()) {
			return false;
		}
		obs_data_set_string(settings, kImportSettingsPath, "");

		OBSDataAutoRelease imported = obs_data_create_from_json_file(path.c_str());
		if (!imported) {
			log_message(LOG_ERROR, "failed to import settings from " + path);
			return true;
		}
		for (const SettingKey &key : backup_keys()) {
			if (obs_data_has_user_value(imported, key.name)) {
				copy_setting(imported, settings, key);
			}
		}
		update_discord_visibility(props, settings);
		return true;
	});
}

bool update_idle_grey_options(obs_properties_t *group, obs_data_t *settings)
{
	const bool enabled = obs_data_get_bool(settings, kIdleGreyEnabled);
	const bool smooth = enabled && obs_data_get_bool(settings, kIdleGreySmooth);
	const bool options_changed = set_options_visible(group, {kIdleGreyStrength, kIdleGreyDimness, kIdleGreyDelayMs, kIdleGreySmooth}, enabled);
	const bool transition_changed = set_options_visible(group, {kIdleGreyTransitionMs}, smooth);
	return options_changed || transition_changed;
}

bool on_idle_grey_modified(obs_properties_t *group, obs_property_t *, obs_data_t *settings)
{
	return update_idle_grey_options(group, settings);
}

void add_idle_grey_group(obs_properties_t *props, obs_data_t *settings)
{
	obs_properties_t *group = obs_properties_create();
	obs_property_t *toggle = obs_properties_add_bool(group, kIdleGreyEnabled, obs_module_text("IdleGreyEnabled"));
	obs_property_set_modified_callback(toggle, on_idle_grey_modified);

	obs_property_t *strength = obs_properties_add_int_slider(group, kIdleGreyStrength, obs_module_text("IdleGreyStrength"), 0, 100, 1);
	obs_property_int_set_suffix(strength, "%");
	obs_property_t *dimness = obs_properties_add_int_slider(group, kIdleGreyDimness, obs_module_text("IdleGreyDimness"), 0, 100, 1);
	obs_property_int_set_suffix(dimness, "%");
	obs_properties_add_int_slider(group, kIdleGreyDelayMs, obs_module_text("IdleGreyDelay"), 0, kMaxIdleGreyDelayMs, 1);

	obs_property_t *smooth = obs_properties_add_bool(group, kIdleGreySmooth, obs_module_text("IdleGreySmooth"));
	obs_property_set_modified_callback(smooth, on_idle_grey_modified);
	obs_properties_add_int_slider(group, kIdleGreyTransitionMs, obs_module_text("IdleGreyTransition"), 0, kMaxIdleGreyTransitionMs, 1);

	update_idle_grey_options(group, settings);
	obs_properties_add_group(props, kIdleGreyGroup, obs_module_text("IdleGreyGroup"), OBS_GROUP_NORMAL, group);
}

void add_color_options(obs_properties_t *group, const ColorKeys &keys)
{
	obs_properties_add_color(group, keys.tint_color.c_str(), obs_module_text("ColorTint"));
	obs_property_t *tint = obs_properties_add_int_slider(group, keys.tint_strength.c_str(), obs_module_text("ColorTintStrength"), 0, 100, 1);
	obs_property_int_set_suffix(tint, "%");
	obs_property_t *brightness = obs_properties_add_int_slider(group, keys.brightness.c_str(), obs_module_text("ColorBrightness"), 0, 200, 1);
	obs_property_int_set_suffix(brightness, "%");
	obs_property_t *opacity = obs_properties_add_int_slider(group, keys.opacity.c_str(), obs_module_text("ColorOpacity"), 0, 100, 1);
	obs_property_int_set_suffix(opacity, "%");
	obs_property_t *hue = obs_properties_add_int_slider(group, keys.hue.c_str(), obs_module_text("ColorHue"), -180, 180, 1);
	obs_property_int_set_suffix(hue, "\xC2\xB0");
	obs_property_t *saturation = obs_properties_add_int_slider(group, keys.saturation.c_str(), obs_module_text("ColorSaturation"), 0, 200, 1);
	obs_property_int_set_suffix(saturation, "%");
	obs_property_t *pulse_amount = obs_properties_add_int_slider(group, keys.pulse_amount.c_str(), obs_module_text("ColorPulseAmount"), 0, 100, 1);
	obs_property_int_set_suffix(pulse_amount, "%");
	obs_property_set_long_description(pulse_amount, obs_module_text("ColorPulseTooltip"));
	obs_properties_add_int_slider(group, keys.pulse_speed.c_str(), obs_module_text("ColorPulseSpeed"), kMinMotionSpeed, kMaxMotionSpeed, 1);
}

bool set_group_visible(obs_properties_t *parent, const char *id, bool visible)
{
	obs_property_t *group = obs_properties_get(parent, id);
	if (!group || obs_property_visible(group) == visible) {
		return false;
	}
	obs_property_set_visible(group, visible);
	return true;
}

bool update_color_options(obs_properties_t *group, obs_data_t *settings)
{
	const bool enabled = obs_data_get_bool(settings, kColorEnabled);
	const bool per_state = obs_data_get_bool(settings, kColorPerState);
	bool changed = set_options_visible(group, color_keys(0).all(), enabled && !per_state);
	changed = set_options_visible(group, {kColorPerState, kColorTransitionMs}, enabled) || changed;
	for (size_t level = 0; level < kLevelCount; ++level) {
		const bool available = !(is_discord_mode(settings) && level > kNormal);
		changed = set_group_visible(group, kColorSets[level + 1].group_id, enabled && per_state && available) || changed;
	}
	return changed;
}

bool on_color_modified(obs_properties_t *group, obs_property_t *, obs_data_t *settings)
{
	return update_color_options(group, settings);
}

void add_color_group(obs_properties_t *props, obs_data_t *settings)
{
	obs_properties_t *group = obs_properties_create();
	obs_property_t *enabled = obs_properties_add_bool(group, kColorEnabled, obs_module_text("ColorEnabled"));
	obs_property_set_modified_callback(enabled, on_color_modified);
	add_color_options(group, color_keys(0));
	obs_properties_add_int_slider(group, kColorTransitionMs, obs_module_text("ColorTransition"), 0, kMaxColorTransitionMs, 1);
	obs_property_t *per_state = obs_properties_add_bool(group, kColorPerState, obs_module_text("ColorPerState"));
	obs_property_set_modified_callback(per_state, on_color_modified);

	for (size_t level = 0; level < kLevelCount; ++level) {
		const ColorSetSpec &spec = kColorSets[level + 1];
		obs_properties_t *state_group = obs_properties_create();
		add_color_options(state_group, color_keys(level + 1));
		obs_properties_add_group(group, spec.group_id, obs_module_text(spec.group_text), OBS_GROUP_NORMAL, state_group);
	}

	update_color_options(group, settings);
	obs_properties_add_group(props, kColorGroup, obs_module_text("ColorGroup"), OBS_GROUP_NORMAL, group);
}

std::string escape_html(const std::string &text)
{
	std::string escaped;
	for (const char c : text) {
		if (c == '<') {
			escaped += "&lt;";
		} else if (c == '>') {
			escaped += "&gt;";
		} else if (c == '&') {
			escaped += "&amp;";
		} else {
			escaped += c;
		}
	}
	return escaped;
}

std::string colored_text(const char *color, const std::string &text)
{
	return std::string("<span style=\"color:") + color + "\">" + text + "</span>";
}

std::string discord_status_text(const DiscordSnapshot &snapshot)
{
	const char *key = "DiscordConnecting";
	switch (snapshot.status) {
	case DiscordStatus::NeedsSetup:
		key = "DiscordNeedsSetup";
		break;
	case DiscordStatus::NotRunning:
		key = "DiscordNotRunning";
		break;
	case DiscordStatus::Connecting:
		break;
	case DiscordStatus::NeedsAuthorization:
		key = "DiscordNeedsAuthorization";
		break;
	case DiscordStatus::Authorizing:
		key = "DiscordAuthorizing";
		break;
	case DiscordStatus::NotInChannel:
		key = "DiscordNotInChannel";
		break;
	case DiscordStatus::InChannel:
		key = "DiscordInChannel";
		break;
	}
	const bool failed = snapshot.status == DiscordStatus::NotRunning || !snapshot.error.empty();
	const char *color = failed                                        ? "#f85149"
			    : snapshot.status == DiscordStatus::InChannel ? "#3fb950"
									  : "#d29922";
	std::string text = obs_module_text(key);
	if (!snapshot.error.empty()) {
		text += " (" + escape_html(snapshot.error) + ")";
	}
	return colored_text(color, text);
}

bool update_discord_visibility(obs_properties_t *props, obs_data_t *settings)
{
	const bool discord = is_discord_mode(settings);
	set_options_visible(props,
			    {kDiscordStatus, kDiscordClientId, kDiscordClientSecret, kDiscordAuthorize,
			     kDiscordForget, kDiscordUserPick, kDiscordRefresh, kDiscordUserId, kDiscordHideAbsent, kDiscordMuteDisable},
			    discord);
	set_options_visible(props, {kDiscordMuteSource},
			    discord && obs_data_get_bool(settings, kDiscordMuteDisable));
	set_options_visible(props, {kAudioSource, kLevels[kNormal].threshold_key, kYellingMotionGroup}, !discord);
	for (size_t level = kLoud; level < kLevelCount; ++level) {
		const LevelSpec &spec = kLevels[level];
		set_options_visible(props, {spec.activation_group_id, spec.pose_group_id, spec.blink_group_id}, !discord);
	}
	if (obs_property_t *color = obs_properties_get(props, kColorGroup)) {
		update_color_options(obs_property_group_content(color), settings);
	}
	return true;
}

std::unique_lock<std::mutex> lock_settings(void *data)
{
	return data ? static_cast<EasyPngTuber *>(data)->lock_settings() : std::unique_lock<std::mutex>();
}

bool on_discord_mute_disable_modified(obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
	return guarded<bool>("discord mute toggle", false, [&] {
		set_options_visible(props, {kDiscordMuteSource},
				    is_discord_mode(settings) && obs_data_get_bool(settings, kDiscordMuteDisable));
		return true;
	});
}

bool on_discord_mode_modified(void *props, obs_properties_t *, obs_property_t *, obs_data_t *settings)
{
	return guarded<bool>("discord mode", false, [&] {
		return update_discord_visibility(static_cast<obs_properties_t *>(props), settings);
	});
}

bool on_discord_credential_modified(void *data, obs_properties_t *, obs_property_t *property, obs_data_t *settings)
{
	return guarded<bool>("discord credential", false, [&] {
		const char *key = obs_property_name(property);
		if (data && obs_data_has_user_value(settings, key)) {
			auto *tuber = static_cast<EasyPngTuber *>(data);
			tuber->set_pending_credential(key, obs_data_get_string(settings, key));
			const auto settings_lock = tuber->lock_settings();
			obs_data_erase(settings, key);
		}
		return false;
	});
}

bool on_discord_authorize_clicked(obs_properties_t *props, obs_property_t *, void *data)
{
	return guarded<bool>("discord authorize", false, [&] {
		auto *tuber = static_cast<EasyPngTuber *>(data);
		if (!tuber || !tuber->authorize_discord()) {
			return false;
		}
		if (obs_property_t *status = obs_properties_get(props, kDiscordStatus)) {
			obs_property_set_description(
				status, colored_text("#f85149", obs_module_text("DiscordBothRequired")).c_str());
		}
		return true;
	});
}

bool on_discord_forget_clicked(obs_properties_t *, obs_property_t *, void *data)
{
	with_tuber(data, "discord forget", [](EasyPngTuber &tuber) {
		if (const auto session = tuber.discord()) {
			tuber.clear_credential_error();
			session->forget_login();
		}
	});
	return false;
}

bool on_discord_user_picked(void *data, obs_properties_t *, obs_property_t *, obs_data_t *settings)
{
	return guarded<bool>("discord user pick", false, [&] {
		const std::string id = obs_data_get_string(settings, kDiscordUserPick);
		if (id == obs_data_get_string(settings, kDiscordUserId)) {
			return false;
		}
		const auto session = data ? static_cast<EasyPngTuber *>(data)->discord() : nullptr;
		{
			const auto settings_lock = lock_settings(data);
			obs_data_set_string(settings, kDiscordUserId, id.c_str());
			obs_data_set_string(settings, kDiscordUserName, session ? session->name_of(id).c_str() : "");
		}
		if (data) {
			obs_source_update(static_cast<EasyPngTuber *>(data)->source(), nullptr);
		}
		return true;
	});
}

bool on_discord_user_id_modified(void *data, obs_properties_t *, obs_property_t *, obs_data_t *settings)
{
	return guarded<bool>("discord user id", false, [&] {
		const std::string id = obs_data_get_string(settings, kDiscordUserId);
		if (id == obs_data_get_string(settings, kDiscordUserPick)) {
			return false;
		}
		const auto session = data ? static_cast<EasyPngTuber *>(data)->discord() : nullptr;
		{
			const auto settings_lock = lock_settings(data);
			obs_data_set_string(settings, kDiscordUserPick, id.c_str());
			obs_data_set_string(settings, kDiscordUserName, session ? session->name_of(id).c_str() : "");
		}
		return false;
	});
}

void fill_user_list(obs_property_t *pick, const DiscordSnapshot &snapshot, obs_data_t *settings, void *tuber)
{
	const std::string tracked = obs_data_get_string(settings, kDiscordUserId);
	{
		const auto settings_lock = lock_settings(tuber);
		obs_data_set_string(settings, kDiscordUserPick, tracked.c_str());
	}

	obs_property_list_clear(pick);
	obs_property_list_add_string(pick, obs_module_text("DiscordNoUser"), "");
	for (const auto &[id, name] : snapshot.members) {
		obs_property_list_add_string(pick, name.c_str(), id.c_str());
	}
	if (!tracked.empty() && !snapshot.members.count(tracked)) {
		const std::string saved = obs_data_get_string(settings, kDiscordUserName);
		const std::string label = (saved.empty() ? tracked : saved) + " " + obs_module_text("DiscordAbsent");
		obs_property_list_add_string(pick, label.c_str(), tracked.c_str());
	}
}

bool on_discord_refresh_clicked(obs_properties_t *props, obs_property_t *, void *data)
{
	return guarded<bool>("discord refresh", false, [&] {
		auto *tuber = static_cast<EasyPngTuber *>(data);
		const auto session = tuber ? tuber->discord() : nullptr;
		obs_property_t *pick = obs_properties_get(props, kDiscordUserPick);
		if (!session || !pick) {
			return false;
		}
		OBSDataAutoRelease settings = obs_source_get_settings(tuber->source());
		fill_user_list(pick, session->snapshot(), settings, tuber);
		return true;
	});
}

void add_discord_options(obs_properties_t *group, const PropertyContext &context)
{
	const auto session = context.tuber ? context.tuber->discord() : nullptr;
	const DiscordSnapshot snapshot = session ? session->snapshot() : DiscordSnapshot{};

	const std::string status_text = context.tuber && context.tuber->credential_error()
						? colored_text("#f85149", obs_module_text("DiscordBothRequired"))
						: discord_status_text(snapshot);
	obs_property_t *status =
		obs_properties_add_text(group, kDiscordStatus, status_text.c_str(), OBS_TEXT_INFO);
	obs_property_text_set_info_word_wrap(status, true);

	obs_property_t *client_id = obs_properties_add_text(group, kDiscordClientId, obs_module_text("DiscordClientId"), OBS_TEXT_DEFAULT);
	obs_property_set_modified_callback2(client_id, on_discord_credential_modified, context.tuber);
	obs_property_t *secret = obs_properties_add_text(group, kDiscordClientSecret, obs_module_text("DiscordClientSecret"), OBS_TEXT_PASSWORD);
	obs_property_set_modified_callback2(secret, on_discord_credential_modified, context.tuber);
	obs_properties_add_button2(group, kDiscordAuthorize, obs_module_text("DiscordAuthorize"), on_discord_authorize_clicked, context.tuber);
	obs_properties_add_button2(group, kDiscordForget, obs_module_text("DiscordForget"), on_discord_forget_clicked, context.tuber);

	obs_property_t *pick = obs_properties_add_list(group, kDiscordUserPick, obs_module_text("DiscordUser"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	fill_user_list(pick, snapshot, context.settings, context.tuber);
	obs_property_set_modified_callback2(pick, on_discord_user_picked, context.tuber);
	obs_properties_add_button2(group, kDiscordRefresh, obs_module_text("DiscordRefresh"), on_discord_refresh_clicked,
				   context.tuber);

	obs_property_t *user_id = obs_properties_add_text(group, kDiscordUserId, obs_module_text("DiscordUserId"), OBS_TEXT_DEFAULT);
	obs_property_set_modified_callback2(user_id, on_discord_user_id_modified, context.tuber);
	obs_properties_add_bool(group, kDiscordHideAbsent, obs_module_text("DiscordHideAbsent"));
	obs_property_t *mute_disable =
		obs_properties_add_bool(group, kDiscordMuteDisable, obs_module_text("DiscordMuteDisable"));
	obs_property_set_modified_callback(mute_disable, on_discord_mute_disable_modified);
	obs_property_t *mute_source = obs_properties_add_list(group, kDiscordMuteSource,
							      obs_module_text("DiscordMuteSource"), OBS_COMBO_TYPE_LIST,
							      OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(mute_source, obs_module_text("DefaultMicAux"), "");
	obs_enum_sources(add_audio_source, mute_source);
}

std::string folder_match_name(const char *name)
{
	std::string result;
	for (const char *c = name; *c; ++c) {
		if (std::isalnum(static_cast<unsigned char>(*c))) {
			result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
		}
	}
	return result;
}

std::map<std::string, std::string> list_folders(std::string root)
{
	while (!root.empty() && (root.back() == '/' || root.back() == '\\')) {
		root.pop_back();
	}
	std::map<std::string, std::string> folders;
	const std::unique_ptr<os_dir_t, void (*)(os_dir_t *)> dir(root.empty() ? nullptr : os_opendir(root.c_str()),
								  &os_closedir);
	if (!dir) {
		return folders;
	}
	std::set<std::string> names;
	while (const os_dirent *entry = os_readdir(dir.get())) {
		if (entry->directory && entry->d_name[0] != '.') {
			names.insert(entry->d_name);
		}
	}
	for (const std::string &name : names) {
		folders.emplace(folder_match_name(name.c_str()), root + "/" + name);
	}
	return folders;
}

int fill_avatar_folders(obs_data_t *settings, const std::map<std::string, std::string> &folders)
{
	const std::pair<const char *, std::vector<const char *>> slots[] = {
		{kLevels[kIdle].keys.loop_folder, {"base", "baseavatar", "idle"}},
		{kLevels[kIdle].keys.blink_folder, {"blink", "baseblink", "idleblink", "blinking", "blinkanimation"}},
		{kIdleFolder, {"idleanimation", "idle"}},
		{kLevels[kNormal].keys.loop_folder, {"talking", "talk", "normal", "talkingnormal"}},
		{kLevels[kNormal].keys.blink_folder, {"talkingblink", "talkblink", "normalblink", "talkingnormalblink"}},
		{kLevels[kLoud].keys.loop_folder, {"loud", "talkingloud"}},
		{kLevels[kLoud].keys.blink_folder, {"loudblink", "talkingloudblink"}},
		{kLevels[kYelling].keys.loop_folder, {"yelling", "yell", "talkingyelling"}},
		{kLevels[kYelling].keys.blink_folder, {"yellingblink", "yellblink", "talkingyellingblink"}},
	};

	std::set<std::string> used;
	std::vector<std::pair<const char *, std::string>> chosen;
	int filled = 0;
	for (const auto &[key, names] : slots) {
		std::string path;
		for (const char *name : names) {
			const auto found = folders.find(name);
			if (found != folders.end() && used.insert(found->second).second) {
				path = found->second;
				++filled;
				break;
			}
		}
		chosen.emplace_back(key, std::move(path));
	}
	if (filled) {
		for (const auto &[key, path] : chosen) {
			obs_data_set_string(settings, key, path.c_str());
		}
	}
	return filled;
}

bool on_fill_folders_clicked(obs_properties_t *props, obs_property_t *, void *data)
{
	return guarded<bool>("fill folders", false, [&] {
		auto *tuber = static_cast<EasyPngTuber *>(data);
		if (!tuber) {
			return false;
		}
		OBSDataAutoRelease settings = obs_source_get_settings(tuber->source());
		const auto folders = list_folders(obs_data_get_string(settings, kAvatarRoot));
		int filled = 0;
		{
			const auto settings_lock = tuber->lock_settings();
			filled = fill_avatar_folders(settings, folders);
		}
		if (filled) {
			obs_source_update(tuber->source(), nullptr);
		}
		if (obs_property_t *result = obs_properties_get(props, kAvatarRootResult)) {
			const std::string text =
				filled ? obs_module_text("AvatarFoldersFilled") + (" " + std::to_string(filled))
				       : std::string(obs_module_text("AvatarFoldersNone"));
			obs_property_set_description(result, text.c_str());
			obs_property_set_visible(result, true);
		}
		return true;
	});
}

void add_avatar_setup(obs_properties_t *props, const PropertyContext &context)
{
	obs_properties_t *group = obs_properties_create();
	obs_property_t *root = obs_properties_add_path(group, kAvatarRoot, obs_module_text("AvatarFolder"),
						       OBS_PATH_DIRECTORY, nullptr, nullptr);
	obs_property_set_long_description(root, obs_module_text("AvatarFolderTooltip"));
	obs_properties_add_button2(group, kAvatarRootFill, obs_module_text("AvatarFolderFill"), on_fill_folders_clicked,
				   context.tuber);
	obs_property_t *result = obs_properties_add_text(group, kAvatarRootResult, "", OBS_TEXT_INFO);
	obs_property_set_visible(result, false);
	obs_properties_add_group(props, "avatar_setup_group", obs_module_text("AvatarSetupGroup"), OBS_GROUP_NORMAL,
				 group);
}

void add_settings_backup(obs_properties_t *props)
{
	obs_property_t *export_path = obs_properties_add_path(props, kExportSettingsPath, obs_module_text("ExportSettings"), OBS_PATH_FILE_SAVE, "JSON (*.json)", nullptr);
	obs_property_set_modified_callback(export_path, on_export_settings_modified);

	obs_property_t *import_path = obs_properties_add_path(props, kImportSettingsPath, obs_module_text("ImportSettings"), OBS_PATH_FILE, "JSON (*.json)", nullptr);
	obs_property_set_modified_callback(import_path, on_import_settings_modified);
}

void add_attribution(obs_properties_t *props)
{
	obs_properties_add_text(props, kAttributionDivider, "--------------------------------------------------------------------------", OBS_TEXT_INFO);

	obs_property_t *attribution = obs_properties_add_text(props, kAttributionText, obs_module_text("AttributionText"), OBS_TEXT_INFO);
	obs_property_text_set_info_word_wrap(attribution, true);

	obs_property_t *github = obs_properties_add_text(props, kGithubInfo, "", OBS_TEXT_INFO);
	obs_property_text_set_info_type(github, OBS_TEXT_INFO_NORMAL);
}

void *source_create(obs_data_t *settings, obs_source_t *source)
{
	return guarded<void *>("create", nullptr, [&]() -> void * { return new EasyPngTuber(settings, source); });
}

void source_destroy(void *data)
{
	guarded("destroy", [&] { delete static_cast<EasyPngTuber *>(data); });
}

void source_update(void *data, obs_data_t *settings)
{
	with_tuber(data, "update", [&](EasyPngTuber &tuber) { tuber.update(settings); });
}

void source_save(void *data, obs_data_t *settings)
{
	with_tuber(data, "save", [&](EasyPngTuber &tuber) { tuber.save(settings); });
}

void set_defaults(obs_data_t *settings)
{
	obs_data_set_default_bool(settings, kDiscordMode, false);
	obs_data_set_default_bool(settings, kDiscordHideAbsent, false);
	obs_data_set_default_bool(settings, kDiscordMuteDisable, false);
	obs_data_set_default_int(settings, kReleaseDelayMs, kDefaultReleaseDelayMs);
	obs_data_set_default_int(settings, kActivationDelayMs, 0);
	obs_data_set_default_bool(settings, kUnloadWhenHidden, false);
	set_error_default(settings, kIdleFolder);
	obs_data_set_default_double(settings, kIdleFps, kDefaultFps);
	obs_data_set_default_bool(settings, kIdleFinish, false);
	obs_data_set_default_int(settings, kIdleMinIntervalMs, kDefaultIdleMinIntervalMs);
	obs_data_set_default_int(settings, kIdleMaxIntervalMs, kDefaultIdleMaxIntervalMs);
	obs_data_set_default_string(settings, kGithubInfo, kGithubInfoHtml);
	obs_data_set_default_string(settings, kExportSettingsPath, "");
	obs_data_set_default_string(settings, kImportSettingsPath, "");
	obs_data_set_default_bool(settings, kYellingMotionOverride, false);
	obs_data_set_default_bool(settings, kIdleGreyEnabled, false);
	obs_data_set_default_int(settings, kIdleGreyStrength, kDefaultIdleGreyStrength);
	obs_data_set_default_int(settings, kIdleGreyDimness, kDefaultIdleGreyDimness);
	obs_data_set_default_int(settings, kIdleGreyDelayMs, kDefaultIdleGreyDelayMs);
	obs_data_set_default_bool(settings, kIdleGreySmooth, true);
	obs_data_set_default_bool(settings, kColorEnabled, false);
	obs_data_set_default_bool(settings, kColorPerState, false);
	obs_data_set_default_int(settings, kColorTransitionMs, kDefaultColorTransitionMs);
	for (size_t set = 0; set < kColorSets.size(); ++set) {
		const ColorKeys &keys = color_keys(set);
		obs_data_set_default_int(settings, keys.tint_color.c_str(), kDefaultTintColor);
		obs_data_set_default_int(settings, keys.tint_strength.c_str(), 0);
		obs_data_set_default_int(settings, keys.brightness.c_str(), 100);
		obs_data_set_default_int(settings, keys.opacity.c_str(), 100);
		obs_data_set_default_int(settings, keys.hue.c_str(), 0);
		obs_data_set_default_int(settings, keys.saturation.c_str(), 100);
		obs_data_set_default_int(settings, keys.pulse_amount.c_str(), 0);
		obs_data_set_default_int(settings, keys.pulse_speed.c_str(), kDefaultColorPulseSpeed);
	}
	obs_data_set_default_int(settings, kIdleGreyTransitionMs, kDefaultIdleGreyTransitionMs);
	set_motion_defaults(settings, kMotionKeys);
	set_motion_defaults(settings, kYellingMotionKeys);
	for (const LevelSpec &spec : kLevels) {
		if (spec.threshold_key) {
			obs_data_set_default_double(settings, spec.threshold_key, spec.default_threshold_db);
		}
		set_pose_defaults(settings, spec.keys);
	}
}

obs_properties_t *build_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();

	OBSDataAutoRelease settings = data ? obs_source_get_settings(static_cast<EasyPngTuber *>(data)->source()) : obs_data_create();
	const PropertyContext context{settings, static_cast<EasyPngTuber *>(data)};

	obs_properties_t *general = obs_properties_create();
	obs_property_t *discord_mode = obs_properties_add_bool(general, kDiscordMode, obs_module_text("DiscordMode"));
	obs_property_t *sources = obs_properties_add_list(general, kAudioSource, obs_module_text("Microphone"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(sources, obs_module_text("DefaultMicAux"), "");
	obs_enum_sources(add_audio_source, sources);
	add_discord_options(general, context);
	obs_properties_add_bool(general, kFlipHorizontal, obs_module_text("FlipHorizontal"));
	obs_properties_add_bool(general, kFlipVertical, obs_module_text("FlipVertical"));
	obs_property_t *unload = obs_properties_add_bool(general, kUnloadWhenHidden, obs_module_text("UnloadWhenHidden"));
	obs_property_set_long_description(unload, obs_module_text("UnloadWhenHiddenTooltip"));
	obs_property_t *reload = obs_properties_add_button2(general, kReloadImages, obs_module_text("ReloadImages"), on_reload_clicked, data);
	obs_property_set_long_description(reload, obs_module_text("ReloadImagesTooltip"));
	obs_properties_add_group(props, kGeneralGroup, obs_module_text("GeneralGroup"), OBS_GROUP_NORMAL, general);
	add_avatar_setup(props, context);

	for (size_t level = kNormal; level < kLevelCount; ++level) {
		const LevelSpec &spec = kLevels[level];

		obs_properties_t *activation = obs_properties_create();
		obs_property_t *threshold = obs_properties_add_float_slider(activation, spec.threshold_key, obs_module_text("Threshold"), -60.0, 0.0, 0.1);
		obs_property_set_long_description(threshold, obs_module_text("ThresholdTooltip"));

		if (level == kNormal) {
			obs_property_t *delay = obs_properties_add_int_slider(activation, kActivationDelayMs,
									      obs_module_text("ActivationDelay"), 0,
									      kMaxActivationDelayMs, 1);
			obs_property_set_long_description(delay, obs_module_text("ActivationDelayTooltip"));
			obs_property_t *release = obs_properties_add_int_slider(activation, kReleaseDelayMs, obs_module_text("ReleaseDelay"), kMinReleaseDelayMs, kMaxReleaseDelayMs, 1);
			obs_property_set_long_description(release, obs_module_text("ReleaseDelayTooltip"));
		}

		obs_properties_add_group(props, spec.activation_group_id, obs_module_text(spec.activation_group_text), OBS_GROUP_NORMAL, activation);
	}

	for (size_t level = 0; level < kLevelCount; ++level) {
		const LevelSpec &spec = kLevels[level];
		add_animation_group(props, context, spec.pose_group_id, spec.pose_group_text, spec.keys.loop_folder, spec.keys.loop_fps, spec.keys.loop_finish);
		obs_properties_t *blink = add_animation_group(props, context, spec.blink_group_id, spec.blink_group_text, spec.keys.blink_folder, spec.keys.blink_fps, spec.keys.blink_finish);
		add_interval(blink, settings, spec.keys.blink_min_interval_ms, "MinInterval", 0, kMaxIntervalMs);
		add_interval(blink, settings, spec.keys.blink_max_interval_ms, "MaxInterval", 0, kMaxIntervalMs);

		if (level == kIdle) {
			add_idle_group(props, context);
		}
	}

	add_motion_group(props);
	add_yelling_motion_group(props, settings);
	add_idle_grey_group(props, settings);
	add_color_group(props, settings);
	add_settings_backup(props);
	add_attribution(props);

	obs_property_set_modified_callback2(discord_mode, on_discord_mode_modified, props);
	update_discord_visibility(props, settings);

	return props;
}

void source_get_defaults(obs_data_t *settings)
{
	guarded("defaults", [&] { set_defaults(settings); });
}

obs_properties_t *source_get_properties(void *data)
{
	return guarded<obs_properties_t *>("properties", nullptr, [&] { return build_properties(data); });
}

void source_video_tick(void *data, float seconds)
{
	with_tuber(data, "tick", [&](EasyPngTuber &tuber) { tuber.tick(seconds); });
}

void source_video_render(void *data, gs_effect_t *)
{
	with_tuber(data, "render", [&](EasyPngTuber &tuber) { tuber.render(); });
}

uint32_t source_get_width(void *data)
{
	return data ? guarded<uint32_t>("width", 0, [&] { return static_cast<EasyPngTuber *>(data)->width(); }) : 0;
}

uint32_t source_get_height(void *data)
{
	return data ? guarded<uint32_t>("height", 0, [&] { return static_cast<EasyPngTuber *>(data)->height(); }) : 0;
}

} // namespace

void register_easy_pngtuber_source()
{
	obs_source_info info = {};
	info.id = "easy_pngtuber_source";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	info.icon_type = OBS_ICON_TYPE_IMAGE;
	info.get_name = source_get_name;
	info.create = source_create;
	info.destroy = source_destroy;
	info.update = source_update;
	info.save = source_save;
	info.get_defaults = source_get_defaults;
	info.get_properties = source_get_properties;
	info.video_tick = source_video_tick;
	info.video_render = source_video_render;
	info.get_width = source_get_width;
	info.get_height = source_get_height;

	obs_register_source(&info);
}
