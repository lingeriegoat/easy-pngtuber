// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2026 lingeriegoat

#include "easy-pngtuber-source.hpp"

#include <obs-module.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("easy-pngtuber", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Easy PNGTuber";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Description");
}

MODULE_EXPORT const char *obs_module_author(void)
{
	return "lingeriegoat";
}

bool obs_module_load(void)
{
	register_easy_pngtuber_source();
	return true;
}
