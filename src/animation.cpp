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

#include "animation.hpp"
#include "guard.hpp"
#include "image-header.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <optional>
#include <mutex>
#include <cstdio>
#include <string_view>

struct ImageFrame {
	ImageFrame() = default;
	~ImageFrame();
	ImageFrame(const ImageFrame &) = delete;
	ImageFrame &operator=(const ImageFrame &) = delete;

	gs_image_file_ex_t image{};
	uint64_t bytes = 0;
};

namespace {

class GraphicsScope {
public:
	GraphicsScope() { obs_enter_graphics(); }
	~GraphicsScope() { obs_leave_graphics(); }
	GraphicsScope(const GraphicsScope &) = delete;
	GraphicsScope &operator=(const GraphicsScope &) = delete;
};

constexpr uint64_t kMaxLoadedBytes = 2ULL * 1024 * 1024 * 1024;

std::atomic<uint64_t> loaded_bytes{0};

uint64_t estimated_bytes(const ImageDimensions &dimensions)
{
	return static_cast<uint64_t>(dimensions.width) * dimensions.height * 4;
}

bool has_image_extension(const std::string &name)
{
	static const std::array<std::string_view, 6> extensions = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".webp"};

	const size_t dot = name.rfind('.');
	if (dot == std::string::npos) {
		return false;
	}

	std::string extension = name.substr(dot);
	std::transform(extension.begin(), extension.end(), extension.begin(),
		       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	return std::find(extensions.begin(), extensions.end(), extension) != extensions.end();
}

size_t digit_run_end(const std::string &text, size_t start)
{
	size_t end = start;
	while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]))) {
		++end;
	}
	return end;
}

std::string_view trim_leading_zeros(std::string_view digits)
{
	const size_t first = digits.find_first_not_of('0');
	return first == std::string_view::npos ? std::string_view() : digits.substr(first);
}

bool natural_less(const std::string &a, const std::string &b)
{
	size_t i = 0;
	size_t j = 0;

	while (i < a.size() && j < b.size()) {
		const unsigned char char_a = static_cast<unsigned char>(a[i]);
		const unsigned char char_b = static_cast<unsigned char>(b[j]);

		if (std::isdigit(char_a) && std::isdigit(char_b)) {
			const size_t end_a = digit_run_end(a, i);
			const size_t end_b = digit_run_end(b, j);
			const std::string_view number_a = trim_leading_zeros(std::string_view(a).substr(i, end_a - i));
			const std::string_view number_b = trim_leading_zeros(std::string_view(b).substr(j, end_b - j));

			if (number_a.size() != number_b.size()) {
				return number_a.size() < number_b.size();
			}
			if (const int order = number_a.compare(number_b)) {
				return order < 0;
			}

			i = end_a;
			j = end_b;
			continue;
		}

		const int lower_a = std::tolower(char_a);
		const int lower_b = std::tolower(char_b);
		if (lower_a != lower_b) {
			return lower_a < lower_b;
		}

		++i;
		++j;
	}

	return a.size() - i < b.size() - j;
}

bool frame_name_less(const std::string &a, const std::string &b)
{
	if (natural_less(a, b)) {
		return true;
	}
	if (natural_less(b, a)) {
		return false;
	}
	return a < b;
}

using ContentKey = std::pair<uint64_t, uint64_t>;

std::optional<ContentKey> content_key(const std::string &path)
{
	const std::unique_ptr<FILE, int (*)(FILE *)> file(os_fopen(path.c_str(), "rb"), &std::fclose);
	if (!file) {
		return std::nullopt;
	}
	uint64_t size = 0;
	uint64_t hash = 14695981039346656037ULL;
	std::array<unsigned char, 16384> chunk;
	for (size_t read; (read = std::fread(chunk.data(), 1, chunk.size(), file.get())) > 0;) {
		size += read;
		for (size_t index = 0; index < read; ++index) {
			hash = (hash ^ chunk[index]) * 1099511628211ULL;
		}
	}
	return ContentKey{size, hash};
}

std::mutex cache_mutex;
std::map<ContentKey, std::weak_ptr<const ImageFrame>> frame_cache;

std::shared_ptr<const ImageFrame> find_frame(const ContentKey &key)
{
	std::lock_guard lock(cache_mutex);
	const auto found = frame_cache.find(key);
	return found == frame_cache.end() ? nullptr : found->second.lock();
}

std::shared_ptr<const ImageFrame> cache_frame(const ContentKey &key, std::shared_ptr<const ImageFrame> frame)
{
	std::lock_guard lock(cache_mutex);
	auto &entry = frame_cache[key];
	if (auto existing = entry.lock()) {
		return existing;
	}
	entry = frame;
	return frame;
}

void prune_frame_cache()
{
	std::lock_guard lock(cache_mutex);
	for (auto entry = frame_cache.begin(); entry != frame_cache.end();) {
		entry = entry->second.expired() ? frame_cache.erase(entry) : std::next(entry);
	}
}

std::shared_ptr<const ImageFrame> decode_frame(const std::string &path)
{
	std::shared_ptr<ImageFrame> frame(new ImageFrame);
	gs_image_file_ex_t &image = frame->image;

	gs_image_file_ex_init(&image, path.c_str(), GS_IMAGE_ALPHA_PREMULTIPLY);
	if (!image.loaded) {
		log_message(LOG_WARNING, "failed to decode '" + path + "'");
		return nullptr;
	}
	{
		GraphicsScope graphics;
		gs_image_file_ex_init_texture(&image);
	}
	if (!image.texture) {
		log_message(LOG_WARNING, "failed to create a texture for '" + path + "'");
		return nullptr;
	}

	frame->bytes = static_cast<uint64_t>(image.cx) * image.cy * gs_get_format_bpp(image.format) / 8;
	loaded_bytes += frame->bytes;
	return frame;
}

} // namespace

ImageFrame::~ImageFrame()
{
	loaded_bytes -= bytes;
	GraphicsScope graphics;
	gs_image_file_ex_free(&image);
}

gs_texture_t *Animation::texture(size_t index) const
{
	return frames_[index]->image.texture;
}

Reclaimable Animation::find_reclaimable(const std::vector<const Animation *> &replaced)
{
	std::map<const ImageFrame *, std::pair<long, long>> counts;
	for (const Animation *animation : replaced) {
		for (const auto &frame : animation->frames_) {
			auto &[held, total] = counts[frame.get()];
			++held;
			total = frame.use_count();
		}
	}
	Reclaimable reclaimable;
	for (const auto &[frame, count] : counts) {
		if (count.first == count.second) {
			reclaimable.frames.emplace(frame, frame->bytes);
			reclaimable.bytes += frame->bytes;
		}
	}
	return reclaimable;
}

std::unique_ptr<Animation> Animation::load(const std::string &folder, Reclaimable &reclaimable, bool &over_limit)
{
	return guarded<std::unique_ptr<Animation>>("image load", nullptr,
						   [&] { return load_frames(folder, reclaimable, over_limit); });
}

std::unique_ptr<Animation> Animation::load_frames(const std::string &folder, Reclaimable &reclaimable,
						  bool &over_limit)
{
	if (folder.empty()) {
		return nullptr;
	}

	os_dir_t *dir = os_opendir(folder.c_str());
	if (!dir) {
		log_message(LOG_WARNING, "cannot open folder '" + folder + "'");
		return nullptr;
	}

	std::vector<std::string> names;
	while (const os_dirent *entry = os_readdir(dir)) {
		if (!entry->directory && has_image_extension(entry->d_name)) {
			names.emplace_back(entry->d_name);
		}
	}
	os_closedir(dir);

	if (names.empty()) {
		log_message(LOG_WARNING, "no images found in '" + folder + "'");
		return nullptr;
	}

	std::sort(names.begin(), names.end(), frame_name_less);
	log_message(LOG_INFO, "loading " + std::to_string(names.size()) + " image(s) from '" + folder + "'");

	const auto exceeds_limit = [&](uint64_t extra) {
		const uint64_t loaded = loaded_bytes.load();
		return loaded - std::min(loaded, reclaimable.bytes) + extra > kMaxLoadedBytes;
	};
	const auto reject = [&] {
		log_message(LOG_ERROR,
			    "loading '" + folder + "' would exceed the 2 GB image limit, nothing was loaded from it");
		over_limit = true;
		return std::unique_ptr<Animation>();
	};

	prune_frame_cache();
	std::unique_ptr<Animation> animation(new Animation);
	auto &frames = animation->frames_;
	for (const std::string &name : names) {
		const std::string path = folder + "/" + name;
		const auto key = content_key(path);
		if (!key) {
			log_message(LOG_WARNING, "cannot read '" + path + "'");
			continue;
		}

		auto frame = find_frame(*key);
		if (frame) {
			const auto kept = reclaimable.frames.find(frame.get());
			if (kept != reclaimable.frames.end()) {
				reclaimable.bytes -= kept->second;
				reclaimable.frames.erase(kept);
			}
		} else {
			const auto dimensions = read_image_dimensions(path);
			if (dimensions && exceeds_limit(estimated_bytes(*dimensions))) {
				return reject();
			}
			frame = decode_frame(path);
			if (!frame) {
				continue;
			}
			if (exceeds_limit(0)) {
				return reject();
			}
			frame = cache_frame(*key, std::move(frame));
		}

		log_message(LOG_INFO, "  " + name + " (" + std::to_string(frame->image.cx) + "x" +
					      std::to_string(frame->image.cy) + ")");
		animation->width_ = std::max(animation->width_, frame->image.cx);
		animation->height_ = std::max(animation->height_, frame->image.cy);
		frames.push_back(std::move(frame));
	}

	if (frames.empty()) {
		return nullptr;
	}

	log_message(LOG_INFO, "loaded " + std::to_string(frames.size()) + " of " + std::to_string(names.size()) +
				      " image(s) from '" + folder + "'");
	return animation;
}

Animation::~Animation() = default;
