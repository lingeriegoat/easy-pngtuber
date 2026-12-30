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

#include <graphics/image-file.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct ImageFrame;

struct Reclaimable {
	std::map<const ImageFrame *, uint64_t> frames;
	uint64_t bytes = 0;
};

class Animation {
public:
	static std::unique_ptr<Animation> load(const std::string &folder, Reclaimable &reclaimable, bool &over_limit);
	static Reclaimable find_reclaimable(const std::vector<const Animation *> &replaced);

	~Animation();
	Animation(const Animation &) = delete;
	Animation &operator=(const Animation &) = delete;

	size_t frame_count() const { return frames_.size(); }
	uint32_t width() const { return width_; }
	uint32_t height() const { return height_; }
	gs_texture_t *texture(size_t index) const;

private:
	Animation() = default;
	static std::unique_ptr<Animation> load_frames(const std::string &folder, Reclaimable &reclaimable,
						      bool &over_limit);

	std::vector<std::shared_ptr<const ImageFrame>> frames_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
};
