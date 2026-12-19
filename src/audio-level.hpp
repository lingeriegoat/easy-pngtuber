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

#include <obs-audio-controls.h>

#include <atomic>

class AudioLevel {
public:
	AudioLevel();
	~AudioLevel();
	AudioLevel(const AudioLevel &) = delete;
	AudioLevel &operator=(const AudioLevel &) = delete;

	bool attach(obs_source_t *source);
	void detach();

	float consume_peak_db();

private:
	static void on_levels(void *param, const float magnitude[MAX_AUDIO_CHANNELS],
			      const float peak[MAX_AUDIO_CHANNELS], const float input_peak[MAX_AUDIO_CHANNELS]);

	obs_volmeter_t *volmeter_ = nullptr;
	std::atomic<float> peak_db_;
};
