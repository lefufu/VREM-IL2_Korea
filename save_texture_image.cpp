///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
//  save texture for hunting mode
// ----------------------------------------------------------------------------------------
// 
// (c) Lefuneste.
//
// All rights reserved.
// https://github.com/xxx
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met :
//
//  * Redistributions of source code must retain the above copyright notice, this
//	  list of conditions and the following disclaimer.
//
//  * Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and / or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED.IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
// 
// This software is using part of code or algorithms provided by
// * Crosire https://github.com/crosire/reshade  
// * FransBouma https://github.com/FransBouma/ShaderToggler
// * ShortFuse https://github.com/clshortfuse/renodx
// 
/////////////////////////////////////////////////////////////////////////

// file coming from reshade repo : examples/utils/save_texture_image.cpp
// with small changes
// 
// lefuneste

/*
 * Copyright (C) 2021 Patrick Mours
 * SPDX-License-Identifier: BSD-3-Clause OR MIT
 */

#define _CRT_SECURE_NO_WARNINGS

#define STB_IMAGE_WRITE_IMPLEMENTATION

#include <reshade.hpp>
#include "config.hpp"
#include "crc32_hash.hpp"
#include <vector>
#include <filesystem>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <utility>

#include "stb_image_write.h"
#include "addon_objects.h"
#include "to_string.hpp"
#include "addon_logs.h"

#if RESHADE_ADDON_TEXTURE_SAVE_ENABLE_HASH_SET
#include <set>
#endif

using namespace reshade::api;

static std::filesystem::path make_texture_file_path(uint32_t texture_hash)
{
	// Prepend executable directory to image files
	/* wchar_t file_prefix[MAX_PATH] = L"";
	GetModuleFileNameW(nullptr, file_prefix, ARRAYSIZE(file_prefix));

	std::filesystem::path path = file_prefix;
	path = path.parent_path(); */

	std::filesystem::path  path = g_shared_state->g_vrem_base_path;
	path /= RESHADE_ADDON_TEXTURE_SAVE_DIR; 

	// Ensure target directory exists
	if (!std::filesystem::exists(path))
		std::filesystem::create_directory(path);

	wchar_t hash_string[11];
	swprintf_s(hash_string, L"0x%08X", texture_hash);

	path /= hash_string;
	path += RESHADE_ADDON_TEXTURE_SAVE_FORMAT;

	return path;
}

static void unpack_r5g6b5(uint16_t data, uint8_t rgb[3])
{
	uint32_t temp;
	temp =  (data           >> 11) * 255 + 16;
	rgb[0] = static_cast<uint8_t>((temp / 32 + temp) / 32);
	temp = ((data & 0x07E0) >>  5) * 255 + 32;
	rgb[1] = static_cast<uint8_t>((temp / 64 + temp) / 64);
	temp =  (data & 0x001F)        * 255 + 16;
	rgb[2] = static_cast<uint8_t>((temp / 32 + temp) / 32);
}
static void unpack_bc1_value(const uint8_t color_0[3], const uint8_t color_1[3], uint32_t color_index, uint8_t result[4], bool not_degenerate = true)
{
	switch (color_index)
	{
	case 0:
		for (int c = 0; c < 3; ++c)
			result[c] = color_0[c];
		result[3] = 255;
		break;
	case 1:
		for (int c = 0; c < 3; ++c)
			result[c] = color_1[c];
		result[3] = 255;
		break;
	case 2:
		for (int c = 0; c < 3; ++c)
			result[c] = not_degenerate ? (2 * color_0[c] + color_1[c]) / 3 : (color_0[c] + color_1[c]) / 2;
		result[3] = 255;
		break;
	case 3:
		for (int c = 0; c < 3; ++c)
			result[c] = not_degenerate ? (color_0[c] + 2 * color_1[c]) / 3 : 0;
		result[3] = not_degenerate ? 255 : 0;
		break;
	}
}
static void unpack_bc4_value(uint8_t alpha_0, uint8_t alpha_1, uint32_t alpha_index, uint8_t *result)
{
	const bool interpolation_type = alpha_0 > alpha_1;

	switch (alpha_index)
	{
	case 0:
		*result = alpha_0;
		break;
	case 1:
		*result = alpha_1;
		break;
	case 2:
		*result = interpolation_type ? (6 * alpha_0 + 1 * alpha_1) / 7 : (4 * alpha_0 + 1 * alpha_1) / 5;
		break;
	case 3:
		*result = interpolation_type ? (5 * alpha_0 + 2 * alpha_1) / 7 : (3 * alpha_0 + 2 * alpha_1) / 5;
		break;
	case 4:
		*result = interpolation_type ? (4 * alpha_0 + 3 * alpha_1) / 7 : (2 * alpha_0 + 3 * alpha_1) / 5;
		break;
	case 5:
		*result = interpolation_type ? (3 * alpha_0 + 4 * alpha_1) / 7 : (1 * alpha_0 + 4 * alpha_1) / 5;
		break;
	case 6:
		*result = interpolation_type ? (2 * alpha_0 + 5 * alpha_1) / 7 : 0;
		break;
	case 7:
		*result = interpolation_type ? (1 * alpha_0 + 6 * alpha_1) / 7 : 255;
		break;
	}
}

static float unpack_f11(uint32_t bits)
{
	const uint32_t exponent = (bits >> 6) & 0x1F;
	const uint32_t mantissa = bits & 0x3F;
	if (exponent == 0x1F) // Inf ou NaN
		return mantissa ? 0.0f : std::numeric_limits<float>::infinity();
	if (exponent == 0)
		return std::ldexp(static_cast<float>(mantissa), -20); // dénormalisé
	// Convertit en float 32 bits : signe=0, exposant rebiaisé, mantisse décalée
	const uint32_t f32 = ((exponent + (127 - 15)) << 23) | (mantissa << 17);
	float result;
	std::memcpy(&result, &f32, sizeof(result));
	return result;
}

// Décode un float 10 bits (B10) : 5 bits exposant, 5 bits mantisse, sans signe
static float unpack_f10(uint32_t bits)
{
	const uint32_t exponent = (bits >> 5) & 0x1F;
	const uint32_t mantissa = bits & 0x1F;
	if (exponent == 0x1F)
		return mantissa ? 0.0f : std::numeric_limits<float>::infinity();
	if (exponent == 0)
		return std::ldexp(static_cast<float>(mantissa), -19); // dénormalisé
	const uint32_t f32 = ((exponent + (127 - 15)) << 23) | (mantissa << 18);
	float result;
	std::memcpy(&result, &f32, sizeof(result));
	return result;
}

// ------------------------------------------------------------------------------------------------
// BC7 decoding
// See https://docs.microsoft.com/windows/win32/direct3d11/bc7-format-mode-reference
// ------------------------------------------------------------------------------------------------

// Partition tables: subset index of each of the 16 texels, for 2 subsets and 3 subsets (64 partitions each)
static const uint8_t bc7_partition_table[2][64][16] =
{
	{ // 2 subsets
		{0,0,1,1,0,0,1,1,0,0,1,1,0,0,1,1}, {0,0,0,1,0,0,0,1,0,0,0,1,0,0,0,1},
		{0,1,1,1,0,1,1,1,0,1,1,1,0,1,1,1}, {0,0,0,1,0,0,1,1,0,0,1,1,0,1,1,1},
		{0,0,0,0,0,0,0,1,0,0,0,1,0,0,1,1}, {0,0,1,1,0,1,1,1,0,1,1,1,1,1,1,1},
		{0,0,0,1,0,0,1,1,0,1,1,1,1,1,1,1}, {0,0,0,0,0,0,0,1,0,0,1,1,0,1,1,1},
		{0,0,0,0,0,0,0,0,0,0,0,1,0,0,1,1}, {0,0,1,1,0,1,1,1,1,1,1,1,1,1,1,1},
		{0,0,0,0,0,0,0,1,0,1,1,1,1,1,1,1}, {0,0,0,0,0,0,0,0,0,0,0,1,0,1,1,1},
		{0,0,0,1,0,1,1,1,1,1,1,1,1,1,1,1}, {0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1},
		{0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1}, {0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1},
		{0,0,0,0,1,0,0,0,1,1,1,0,1,1,1,1}, {0,1,1,1,0,0,0,1,0,0,0,0,0,0,0,0},
		{0,0,0,0,0,0,0,0,1,0,0,0,1,1,1,0}, {0,1,1,1,0,0,1,1,0,0,0,1,0,0,0,0},
		{0,0,1,1,0,0,0,1,0,0,0,0,0,0,0,0}, {0,0,0,0,1,0,0,0,1,1,0,0,1,1,1,0},
		{0,0,0,0,0,0,0,0,1,0,0,0,1,1,0,0}, {0,1,1,1,0,0,1,1,0,0,1,1,0,0,0,1},
		{0,0,1,1,0,0,0,1,0,0,0,1,0,0,0,0}, {0,0,0,0,1,0,0,0,1,0,0,0,1,1,0,0},
		{0,1,1,0,0,1,1,0,0,1,1,0,0,1,1,0}, {0,0,1,1,0,1,1,0,0,1,1,0,1,1,0,0},
		{0,0,0,1,0,1,1,1,1,1,1,0,1,0,0,0}, {0,0,0,0,1,1,1,1,1,1,1,1,0,0,0,0},
		{0,1,1,1,0,0,0,1,1,0,0,0,1,1,1,0}, {0,0,1,1,1,0,0,1,1,0,0,1,1,1,0,0},
		{0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1}, {0,0,0,0,1,1,1,1,0,0,0,0,1,1,1,1},
		{0,1,0,1,1,0,1,0,0,1,0,1,1,0,1,0}, {0,0,1,1,0,0,1,1,1,1,0,0,1,1,0,0},
		{0,0,1,1,1,1,0,0,0,0,1,1,1,1,0,0}, {0,1,0,1,0,1,0,1,1,0,1,0,1,0,1,0},
		{0,1,1,0,1,0,0,1,0,1,1,0,1,0,0,1}, {0,1,0,1,1,0,1,0,1,0,1,0,0,1,0,1},
		{0,1,1,1,0,0,1,1,1,1,0,0,1,1,1,0}, {0,0,0,1,0,0,1,1,1,1,0,0,1,0,0,0},
		{0,0,1,1,0,0,1,0,0,1,0,0,1,1,0,0}, {0,0,1,1,1,0,1,1,1,1,0,1,1,1,0,0},
		{0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0}, {0,0,1,1,1,1,0,0,1,1,0,0,0,0,1,1},
		{0,1,1,0,0,1,1,0,1,0,0,1,1,0,0,1}, {0,0,0,0,0,1,1,0,0,1,1,0,0,0,0,0},
		{0,1,0,0,1,1,1,0,0,1,0,0,0,0,0,0}, {0,0,1,0,0,1,1,1,0,0,1,0,0,0,0,0},
		{0,0,0,0,0,0,1,0,0,1,1,1,0,0,1,0}, {0,0,0,0,0,1,0,0,1,1,1,0,0,1,0,0},
		{0,1,1,0,1,1,0,0,1,0,0,1,0,0,1,1}, {0,0,1,1,0,1,1,0,1,1,0,0,1,0,0,1},
		{0,1,1,0,0,0,1,1,1,0,0,1,1,1,0,0}, {0,0,1,1,1,0,0,1,1,1,0,0,0,1,1,0},
		{0,1,1,0,1,1,0,0,1,1,0,0,1,0,0,1}, {0,1,1,0,0,0,1,1,0,0,1,1,1,0,0,1},
		{0,1,1,1,1,1,1,0,1,0,0,0,0,0,0,1}, {0,0,0,1,1,0,0,0,1,1,1,0,0,1,1,1},
		{0,0,0,0,1,1,1,1,0,0,1,1,0,0,1,1}, {0,0,1,1,0,0,1,1,1,1,1,1,0,0,0,0},
		{0,0,1,0,0,0,1,0,1,1,1,0,1,1,1,0}, {0,1,0,0,0,1,0,0,0,1,1,1,0,1,1,1}
	},
	{ // 3 subsets
		{0,0,1,1,0,0,1,1,0,2,2,1,2,2,2,2}, {0,0,0,1,0,0,1,1,2,2,1,1,2,2,2,1},
		{0,0,0,0,2,0,0,1,2,2,1,1,2,2,1,1}, {0,2,2,2,0,0,2,2,0,0,1,1,0,1,1,1},
		{0,0,0,0,0,0,0,0,1,1,2,2,1,1,2,2}, {0,0,1,1,0,0,1,1,0,0,2,2,0,0,2,2},
		{0,0,2,2,0,0,2,2,1,1,1,1,1,1,1,1}, {0,0,1,1,0,0,1,1,2,2,1,1,2,2,1,1},
		{0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2}, {0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2},
		{0,0,0,0,1,1,1,1,2,2,2,2,2,2,2,2}, {0,0,1,2,0,0,1,2,0,0,1,2,0,0,1,2},
		{0,1,1,2,0,1,1,2,0,1,1,2,0,1,1,2}, {0,1,2,2,0,1,2,2,0,1,2,2,0,1,2,2},
		{0,0,1,1,0,1,1,2,1,1,2,2,1,2,2,2}, {0,0,1,1,2,0,0,1,2,2,0,0,2,2,2,0},
		{0,0,0,1,0,0,1,1,0,1,1,2,1,1,2,2}, {0,1,1,1,0,0,1,1,2,0,0,1,2,2,0,0},
		{0,0,0,0,1,1,2,2,1,1,2,2,1,1,2,2}, {0,0,2,2,0,0,2,2,0,0,2,2,1,1,1,1},
		{0,1,1,1,0,1,1,1,0,2,2,2,0,2,2,2}, {0,0,0,1,0,0,0,1,2,2,2,1,2,2,2,1},
		{0,0,0,0,0,0,1,1,0,1,2,2,0,1,2,2}, {0,0,0,0,1,1,0,0,2,2,1,0,2,2,1,0},
		{0,1,2,2,0,1,2,2,0,0,1,1,0,0,0,0}, {0,0,1,2,0,0,1,2,1,1,2,2,2,2,2,2},
		{0,1,1,0,1,2,2,1,1,2,2,1,0,1,1,0}, {0,0,0,0,0,1,1,0,1,2,2,1,1,2,2,1},
		{0,0,2,2,1,1,0,2,1,1,0,2,0,0,2,2}, {0,1,1,0,0,1,1,0,2,0,0,2,2,2,2,2},
		{0,0,1,1,0,1,2,2,0,1,2,2,0,0,1,1}, {0,0,0,0,2,0,0,0,2,2,1,1,2,2,2,1},
		{0,0,0,0,0,0,0,2,1,1,2,2,1,2,2,2}, {0,2,2,2,0,0,2,2,0,0,1,2,0,0,1,1},
		{0,0,1,1,0,0,1,2,0,0,2,2,0,2,2,2}, {0,1,2,0,0,1,2,0,0,1,2,0,0,1,2,0},
		{0,0,0,0,1,1,1,1,2,2,2,2,0,0,0,0}, {0,1,2,0,1,2,0,1,2,0,1,2,0,1,2,0},
		{0,1,2,0,2,0,1,2,1,2,0,1,0,1,2,0}, {0,0,1,1,2,2,0,0,1,1,2,2,0,0,1,1},
		{0,0,1,1,1,1,2,2,2,2,0,0,0,0,1,1}, {0,1,0,1,0,1,0,1,2,2,2,2,2,2,2,2},
		{0,0,0,0,0,0,0,0,2,1,2,1,2,1,2,1}, {0,0,2,2,1,1,2,2,0,0,2,2,1,1,2,2},
		{0,0,2,2,0,0,1,1,0,0,2,2,0,0,1,1}, {0,2,2,0,1,2,2,1,0,2,2,0,1,2,2,1},
		{0,1,0,1,2,2,2,2,2,2,2,2,0,1,0,1}, {0,0,0,0,2,1,2,1,2,1,2,1,2,1,2,1},
		{0,1,0,1,0,1,0,1,0,1,0,1,2,2,2,2}, {0,2,2,2,0,1,1,1,0,2,2,2,0,1,1,1},
		{0,0,0,2,1,1,1,2,0,0,0,2,1,1,1,2}, {0,0,0,0,2,1,1,2,2,1,1,2,2,1,1,2},
		{0,2,2,2,0,1,1,1,0,1,1,1,0,2,2,2}, {0,0,0,2,1,1,1,2,1,1,1,2,0,0,0,2},
		{0,1,1,0,0,1,1,0,0,1,1,0,2,2,2,2}, {0,0,0,0,0,0,0,0,2,1,1,2,2,1,1,2},
		{0,1,1,0,0,1,1,0,2,2,2,2,2,2,2,2}, {0,0,2,2,0,0,1,1,0,0,1,1,0,0,2,2},
		{0,0,2,2,1,1,2,2,1,1,2,2,0,0,2,2}, {0,0,0,0,0,0,0,0,0,0,0,0,2,1,1,2},
		{0,0,0,2,0,0,0,1,0,0,0,2,0,0,0,1}, {0,2,2,2,1,2,2,2,0,2,2,2,1,2,2,2},
		{0,1,0,1,2,2,2,2,2,2,2,2,2,2,2,2}, {0,1,1,1,2,0,1,1,2,2,0,1,2,2,2,0}
	}
};

// Index of the "anchor" texel (whose index has an implicit MSB of 0) for the 2nd subset of 2-subset partitions
static const uint8_t bc7_anchor_index_2_subsets[64] =
{
	15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,
	15, 2, 8, 2, 2, 8, 8,15, 2, 8, 2, 2, 8, 8, 2, 2,
	15,15, 6, 8, 2, 8,15,15, 2, 8, 2, 2, 2,15,15, 6,
	 6, 2, 6, 8,15,15, 2, 2,15,15,15,15,15, 2, 2,15
};
// Index of the anchor texel for the 2nd and 3rd subsets of 3-subset partitions
static const uint8_t bc7_anchor_index_3_subsets_2[64] =
{
	 3, 3,15,15, 8, 3,15,15, 8, 8, 6, 6, 6, 5, 3, 3,
	 3, 3, 8,15, 3, 3, 6,10, 5, 8, 8, 6, 8, 5,15,15,
	 8,15, 3, 5, 6,10, 8,15,15, 3,15, 5,15,15,15,15,
	 3,15, 5, 5, 5, 8, 5,10, 5,10, 8,13,15,12, 3, 3
};
static const uint8_t bc7_anchor_index_3_subsets_3[64] =
{
	15, 8, 8, 3,15,15, 3, 8,15,15,15,15,15,15,15, 8,
	15, 8,15, 3,15, 8,15, 8, 3,15, 6,10,15,15,10, 8,
	15, 3,15,10,10, 8, 9,10, 6,15, 8,15, 3, 6, 6, 8,
	15, 3,15,15,15,15,15,15,15,15,15,15, 3,15,15, 8
};

static const uint8_t bc7_interpolation_weights_2[4]  = { 0, 21, 43, 64 };
static const uint8_t bc7_interpolation_weights_3[8]  = { 0, 9, 18, 27, 37, 46, 55, 64 };
static const uint8_t bc7_interpolation_weights_4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

struct bc7_mode_info
{
	uint8_t subsets;          // number of subsets
	uint8_t partition_bits;   // number of bits of the partition index
	uint8_t rotation_bits;    // number of bits of the channel rotation
	uint8_t index_sel_bits;   // number of bits of the index selection (mode 4 only)
	uint8_t color_bits;       // endpoint color precision (without p-bit)
	uint8_t alpha_bits;       // endpoint alpha precision (without p-bit)
	uint8_t endpoint_pbits;   // 1 if each endpoint has its own p-bit
	uint8_t shared_pbits;     // 1 if both endpoints of a subset share one p-bit
	uint8_t index_bits;       // bits per (color) index
	uint8_t index_bits_2;     // bits per alpha index (modes 4 and 5, separate alpha indices)
};

static const bc7_mode_info bc7_modes[8] =
{
	// NS  PB  RB  ISB  CB  AB  EPB SPB  IB  IB2
	{  3,  4,  0,  0,   4,  0,  1,  0,   3,  0 }, // mode 0
	{  2,  6,  0,  0,   6,  0,  0,  1,   3,  0 }, // mode 1
	{  3,  6,  0,  0,   5,  0,  0,  0,   2,  0 }, // mode 2
	{  2,  6,  0,  0,   7,  0,  1,  0,   2,  0 }, // mode 3
	{  1,  0,  2,  1,   5,  6,  0,  0,   2,  3 }, // mode 4
	{  1,  0,  2,  0,   7,  8,  0,  0,   2,  2 }, // mode 5
	{  1,  0,  0,  0,   7,  7,  1,  0,   4,  0 }, // mode 6
	{  2,  6,  0,  0,   5,  5,  1,  0,   2,  0 }  // mode 7
};

// Reads "count" bits (LSB first) from a 128-bit block
static uint32_t bc7_read_bits(const uint8_t *block, uint32_t &bit_pos, uint32_t count)
{
	uint32_t value = 0;
	for (uint32_t i = 0; i < count; ++i, ++bit_pos)
		value |= static_cast<uint32_t>((block[bit_pos >> 3] >> (bit_pos & 7)) & 1) << i;
	return value;
}

// Expands a value of "bits" bits to 8 bits by bit replication
static uint8_t bc7_expand_to_8_bits(uint32_t value, uint32_t bits)
{
	value <<= (8 - bits);
	return static_cast<uint8_t>(value | (value >> bits));
}

static uint8_t bc7_interpolate(uint8_t e0, uint8_t e1, uint32_t index, uint32_t index_bits)
{
	const uint32_t weight =
		index_bits == 2 ? bc7_interpolation_weights_2[index] :
		index_bits == 3 ? bc7_interpolation_weights_3[index] :
		                  bc7_interpolation_weights_4[index];
	return static_cast<uint8_t>(((64 - weight) * e0 + weight * e1 + 32) >> 6);
}

// Decodes one 16 bytes BC7 block into 16 RGBA texels (row major, 4x4)
static void unpack_bc7_block(const uint8_t src[16], uint8_t rgba[16][4])
{
	uint32_t bit_pos = 0;

	// The mode is given by the position of the first bit set to 1 (unary code)
	uint32_t mode = 0;
	while (mode < 8 && bc7_read_bits(src, bit_pos, 1) == 0)
		++mode;

	if (mode >= 8)
	{
		// Reserved mode : the spec says to return a zero block
		std::memset(rgba, 0, 16 * 4);
		return;
	}

	const bc7_mode_info &m = bc7_modes[mode];

	const uint32_t partition = bc7_read_bits(src, bit_pos, m.partition_bits);
	const uint32_t rotation  = bc7_read_bits(src, bit_pos, m.rotation_bits);
	const uint32_t index_sel = bc7_read_bits(src, bit_pos, m.index_sel_bits);

	// Endpoints : index = subset * 2 + (0 for the first endpoint, 1 for the second one)
	uint32_t endpoints[6][4] = {};
	const uint32_t num_endpoints = m.subsets * 2;

	for (uint32_t c = 0; c < 3; ++c)
		for (uint32_t e = 0; e < num_endpoints; ++e)
			endpoints[e][c] = bc7_read_bits(src, bit_pos, m.color_bits);
	if (m.alpha_bits != 0)
		for (uint32_t e = 0; e < num_endpoints; ++e)
			endpoints[e][3] = bc7_read_bits(src, bit_pos, m.alpha_bits);

	// P-bits : appended as the LSB of the endpoint values
	uint32_t color_precision = m.color_bits;
	uint32_t alpha_precision = m.alpha_bits;
	if (m.endpoint_pbits || m.shared_pbits)
	{
		uint32_t pbits[6];
		if (m.endpoint_pbits)
			for (uint32_t e = 0; e < num_endpoints; ++e)
				pbits[e] = bc7_read_bits(src, bit_pos, 1);
		else
			for (uint32_t s = 0; s < m.subsets; ++s)
				pbits[s * 2] = pbits[s * 2 + 1] = bc7_read_bits(src, bit_pos, 1);

		for (uint32_t e = 0; e < num_endpoints; ++e)
		{
			for (uint32_t c = 0; c < 3; ++c)
				endpoints[e][c] = (endpoints[e][c] << 1) | pbits[e];
			if (m.alpha_bits != 0)
				endpoints[e][3] = (endpoints[e][3] << 1) | pbits[e];
		}
		color_precision += 1;
		if (m.alpha_bits != 0)
			alpha_precision += 1;
	}

	// Expand the endpoints to 8 bits
	uint8_t ep[6][4];
	for (uint32_t e = 0; e < num_endpoints; ++e)
	{
		for (uint32_t c = 0; c < 3; ++c)
			ep[e][c] = bc7_expand_to_8_bits(endpoints[e][c], color_precision);
		ep[e][3] = m.alpha_bits != 0 ? bc7_expand_to_8_bits(endpoints[e][3], alpha_precision) : 255;
	}

	// Subset of each texel
	uint8_t subset_of[16];
	for (uint32_t i = 0; i < 16; ++i)
		subset_of[i] = m.subsets == 1 ? 0 : bc7_partition_table[m.subsets - 2][partition][i];

	// Anchor texel of each subset : its index is stored with one bit less
	uint32_t anchors[3] = { 0, 0, 0 };
	if (m.subsets == 2)
		anchors[1] = bc7_anchor_index_2_subsets[partition];
	else if (m.subsets == 3)
	{
		anchors[1] = bc7_anchor_index_3_subsets_2[partition];
		anchors[2] = bc7_anchor_index_3_subsets_3[partition];
	}

	auto is_anchor = [&](uint32_t texel) {
		for (uint32_t s = 0; s < m.subsets; ++s)
			if (anchors[s] == texel)
				return true;
		return false;
	};

	// First set of indices (color indices, or color + alpha indices when there is no separate alpha set)
	uint8_t indices[16];
	for (uint32_t i = 0; i < 16; ++i)
		indices[i] = static_cast<uint8_t>(bc7_read_bits(src, bit_pos, is_anchor(i) ? m.index_bits - 1 : m.index_bits));

	// Second set of indices (modes 4 and 5 only), only texel 0 is an anchor
	uint8_t indices_2[16] = {};
	if (m.index_bits_2 != 0)
		for (uint32_t i = 0; i < 16; ++i)
			indices_2[i] = static_cast<uint8_t>(bc7_read_bits(src, bit_pos, i == 0 ? m.index_bits_2 - 1 : m.index_bits_2));

	for (uint32_t i = 0; i < 16; ++i)
	{
		const uint32_t s = subset_of[i];
		const uint8_t *const e0 = ep[s * 2];
		const uint8_t *const e1 = ep[s * 2 + 1];

		uint8_t px[4];
		if (m.index_bits_2 == 0)
		{
			for (uint32_t c = 0; c < 4; ++c)
				px[c] = bc7_interpolate(e0[c], e1[c], indices[i], m.index_bits);
		}
		else
		{
			// Color and alpha use different index sets, which can be swapped in mode 4
			const uint32_t color_index_bits = index_sel ? m.index_bits_2 : m.index_bits;
			const uint32_t alpha_index_bits = index_sel ? m.index_bits   : m.index_bits_2;
			const uint8_t color_index = index_sel ? indices_2[i] : indices[i];
			const uint8_t alpha_index = index_sel ? indices[i]   : indices_2[i];

			for (uint32_t c = 0; c < 3; ++c)
				px[c] = bc7_interpolate(e0[c], e1[c], color_index, color_index_bits);
			px[3] = bc7_interpolate(e0[3], e1[3], alpha_index, alpha_index_bits);
		}

		// Channel rotation : 0 = none, 1 = swap R/A, 2 = swap G/A, 3 = swap B/A
		if (rotation != 0)
			std::swap(px[3], px[rotation - 1]);

		for (uint32_t c = 0; c < 4; ++c)
			rgba[i][c] = px[c];
	}
}

// Decode a half float (IEEE 754 binary16) : 1 bit sign, 5 bits exponent, 10 bits mantissa
static float unpack_f16(uint16_t bits)
{
	const uint32_t exponent = (bits >> 10) & 0x1F;
	const uint32_t mantissa = bits & 0x3FF;
	float result;
	if (exponent == 0x1F) // Inf ou NaN
		result = mantissa ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
	else if (exponent == 0)
		result = std::ldexp(static_cast<float>(mantissa), -24); // dénormalisé
	else
		result = std::ldexp(static_cast<float>(mantissa | 0x400), static_cast<int>(exponent) - 25);
	return (bits & 0x8000) ? -result : result;
}

// Half float to [0, 255] (values are clamped to [0, 1], NaN gives 0)
static uint8_t f16_to_unorm8(uint16_t bits)
{
	const float value = unpack_f16(bits);
	if (std::isnan(value))
		return 0;
	return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

// Float to [0, 255] (values are clamped to [0, 1], NaN and Inf give 0)
static uint8_t f32_to_unorm8(float value)
{
	if (!std::isfinite(value))
		return 0;
	return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}


// ************************************************************************************************************
bool save_texture_image(const resource_desc &desc, const subresource_data &data, const std::string& filepath)
{


#if RESHADE_ADDON_TEXTURE_SAVE_HASH_TEXMOD
	// Behavior of the original TexMod (see https://github.com/codemasher/texmod/blob/master/uMod_DX9/uMod_TextureFunction.cpp#L41)
	const uint32_t hash = ~compute_crc32(
		static_cast<const uint8_t *>(data.data),
		desc.texture.height * static_cast<size_t>(
			(desc.texture.format >= format::bc1_typeless && desc.texture.format <= format::bc1_unorm_srgb) || (desc.texture.format >= format::bc4_typeless && desc.texture.format <= format::bc4_snorm) ? (desc.texture.width * 4) / 8 :
			(desc.texture.format >= format::bc2_typeless && desc.texture.format <= format::bc2_unorm_srgb) || (desc.texture.format >= format::bc3_typeless && desc.texture.format <= format::bc3_unorm_srgb) || (desc.texture.format >= format::bc5_typeless && desc.texture.format <= format::bc7_unorm_srgb) ? desc.texture.width :
			format_row_pitch(desc.texture.format, desc.texture.width)));
#else
	// Correct hash calculation using entire resource data
	/*const uint32_t hash = compute_crc32(
		static_cast<const uint8_t *>(data.data),
		format_slice_pitch(desc.texture.format, data.row_pitch, desc.texture.height));
		*/
#endif

#if RESHADE_ADDON_TEXTURE_SAVE_ENABLE_HASH_SET
	static std::set<uint32_t> hash_set;
	if (hash_set.find(hash) != hash_set.end())
	{
		reshade::log::message(reshade::log::level::error, "Skipped texture that was already dumped.");
		return true;
	}
	else
	{
		hash_set.insert(hash);
	}
#endif

	const uint32_t block_count_x = (desc.texture.width + 3) / 4;
	const uint32_t block_count_y = (desc.texture.height + 3) / 4;

	uint8_t *data_p = static_cast<uint8_t *>(data.data);
	// Add sufficient padding for block compressed textures that are not a multiple of 4 in all dimensions
	std::vector<uint8_t> rgba_pixel_data((block_count_x * 4) * (block_count_y * 4) * 4);

	switch (desc.texture.format)
	{
	case format::l8_unorm:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				dst[0] = src[0];
				dst[1] = src[0];
				dst[2] = src[0];
				dst[3] = 255;
			}
		}
		break;
	case format::a8_unorm:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				dst[0] = 0;
				dst[1] = 0;
				dst[2] = 0;
				dst[3] = src[0];
			}
		}
		break;
	case format::r8_typeless:
	case format::r8_unorm:
	case format::r8_snorm:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				dst[0] = src[0];
				dst[1] = 0;
				dst[2] = 0;
				dst[3] = 255;
			}
		}
		break;
	case format::l8a8_unorm:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x * 2;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				dst[0] = src[0];
				dst[1] = src[0];
				dst[2] = src[0];
				dst[3] = src[1];
			}
		}
		break;
	case format::r8g8_typeless:
	case format::r8g8_unorm:
	case format::r8g8_snorm:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x * 2;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				dst[0] = src[0];
				dst[1] = src[1];
				dst[2] = 0;
				dst[3] = 255;
			}
		}
		break;
	case format::r8g8b8a8_typeless:
	case format::r8g8b8a8_unorm:
	case format::r8g8b8a8_unorm_srgb:
	case format::r8g8b8x8_unorm:
	case format::r8g8b8x8_unorm_srgb:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x * 4;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				dst[0] = src[0];
				dst[1] = src[1];
				dst[2] = src[2];
				dst[3] = src[3];
			}
		}
		break;
	case format::b8g8r8a8_typeless:
	case format::b8g8r8a8_unorm:
	case format::b8g8r8a8_unorm_srgb:
	case format::b8g8r8x8_typeless:
	case format::b8g8r8x8_unorm:
	case format::b8g8r8x8_unorm_srgb:
		for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
		{
			for (size_t x = 0; x < desc.texture.width; ++x)
			{
				const uint8_t *const src = data_p + x * 4;
				uint8_t *const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

				// Swap red and blue channel
				dst[0] = src[2];
				dst[1] = src[1];
				dst[2] = src[0];
				dst[3] = src[3];
			}
		}
		break;
	case format::bc1_typeless:
	case format::bc1_unorm:
	case format::bc1_unorm_srgb:
		// See https://docs.microsoft.com/windows/win32/direct3d10/d3d10-graphics-programming-guide-resources-block-compression#bc1
		for (size_t block_y = 0; block_y < block_count_y; ++block_y, data_p += data.row_pitch)
		{
			for (size_t block_x = 0; block_x < block_count_x; ++block_x)
			{
				const uint8_t *const src = data_p + block_x * 8;

				const uint16_t color_0 = *reinterpret_cast<const uint16_t *>(src);
				const uint16_t color_1 = *reinterpret_cast<const uint16_t *>(src + 2);
				const uint32_t color_i = *reinterpret_cast<const uint32_t *>(src + 4);

				uint8_t color_0_rgb[3];
				unpack_r5g6b5(color_0, color_0_rgb);
				uint8_t color_1_rgb[3];
				unpack_r5g6b5(color_1, color_1_rgb);
				const bool degenerate = color_0 > color_1;

				for (int y = 0; y < 4; ++y)
				{
					for (int x = 0; x < 4; ++x)
					{
						uint8_t *const dst = rgba_pixel_data.data() + ((block_y * 4 + y) * desc.texture.width + (block_x * 4 + x)) * 4;

						unpack_bc1_value(color_0_rgb, color_1_rgb, (color_i >> (2 * (y * 4 + x))) & 0x3, dst, degenerate);
					}
				}
			}
		}
		break;
	case format::bc3_typeless:
	case format::bc3_unorm:
	case format::bc3_unorm_srgb:
		// See https://docs.microsoft.com/windows/win32/direct3d10/d3d10-graphics-programming-guide-resources-block-compression#bc3
		for (size_t block_y = 0; block_y < block_count_y; ++block_y, data_p += data.row_pitch)
		{
			for (size_t block_x = 0; block_x < block_count_x; ++block_x)
			{
				const uint8_t *const src = data_p + block_x * 16;

				const uint8_t  alpha_0 = src[0];
				const uint8_t  alpha_1 = src[1];
				const uint64_t alpha_i =
					(static_cast<uint64_t>(src[2])      ) |
					(static_cast<uint64_t>(src[3]) <<  8) |
					(static_cast<uint64_t>(src[4]) << 16) |
					(static_cast<uint64_t>(src[5]) << 24) |
					(static_cast<uint64_t>(src[6]) << 32) |
					(static_cast<uint64_t>(src[7]) << 40);

				const uint16_t color_0 = *reinterpret_cast<const uint16_t *>(src + 8);
				const uint16_t color_1 = *reinterpret_cast<const uint16_t *>(src + 10);
				const uint32_t color_i = *reinterpret_cast<const uint32_t *>(src + 12);

				uint8_t color_0_rgb[3];
				unpack_r5g6b5(color_0, color_0_rgb);
				uint8_t color_1_rgb[3];
				unpack_r5g6b5(color_1, color_1_rgb);

				for (int y = 0; y < 4; ++y)
				{
					for (int x = 0; x < 4; ++x)
					{
						uint8_t *const dst = rgba_pixel_data.data() + ((block_y * 4 + y) * desc.texture.width + (block_x * 4 + x)) * 4;

						unpack_bc1_value(color_0_rgb, color_1_rgb, (color_i >> (2 * (y * 4 + x))) & 0x3, dst);
						unpack_bc4_value(alpha_0, alpha_1, (alpha_i >> (3 * (y * 4 + x))) & 0x7, dst + 3);
					}
				}
			}
		}
		break;
	case format::bc4_typeless:
	case format::bc4_unorm:
	case format::bc4_snorm:
		// See https://docs.microsoft.com/windows/win32/direct3d10/d3d10-graphics-programming-guide-resources-block-compression#bc4
		for (size_t block_y = 0; block_y < block_count_y; ++block_y, data_p += data.row_pitch)
		{
			for (size_t block_x = 0; block_x < block_count_x; ++block_x)
			{
				const uint8_t *const src = data_p + block_x * 8;

				const uint8_t  red_0 = src[0];
				const uint8_t  red_1 = src[1];
				const uint64_t red_i =
					(static_cast<uint64_t>(src[2])      ) |
					(static_cast<uint64_t>(src[3]) <<  8) |
					(static_cast<uint64_t>(src[4]) << 16) |
					(static_cast<uint64_t>(src[5]) << 24) |
					(static_cast<uint64_t>(src[6]) << 32) |
					(static_cast<uint64_t>(src[7]) << 40);

				for (int y = 0; y < 4; ++y)
				{
					for (int x = 0; x < 4; ++x)
					{
						uint8_t *const dst = rgba_pixel_data.data() + ((block_y * 4 + y) * desc.texture.width + (block_x * 4 + x)) * 4;

						unpack_bc4_value(red_0, red_1, (red_i >> (3 * (y * 4 + x))) & 0x7, dst);
						dst[1] = dst[0];
						dst[2] = dst[0];
						dst[3] = 255;
					}
				}
			}
		}
		break;
	case format::bc5_typeless:
	case format::bc5_unorm:
	case format::bc5_snorm:
		// See https://docs.microsoft.com/windows/win32/direct3d10/d3d10-graphics-programming-guide-resources-block-compression#bc5
		for (size_t block_y = 0; block_y < block_count_y; ++block_y, data_p += data.row_pitch)
		{
			for (size_t block_x = 0; block_x < block_count_x; ++block_x)
			{
				const uint8_t *const src = data_p + block_x * 16;

				const uint8_t  red_0 = src[0];
				const uint8_t  red_1 = src[1];
				const uint64_t red_i =
					(static_cast<uint64_t>(src[2])      ) |
					(static_cast<uint64_t>(src[3]) <<  8) |
					(static_cast<uint64_t>(src[4]) << 16) |
					(static_cast<uint64_t>(src[5]) << 24) |
					(static_cast<uint64_t>(src[6]) << 32) |
					(static_cast<uint64_t>(src[7]) << 40);

				const uint8_t  green_0 = src[8];
				const uint8_t  green_1 = src[9];
				const uint64_t green_i =
					(static_cast<uint64_t>(src[10])      ) |
					(static_cast<uint64_t>(src[11]) <<  8) |
					(static_cast<uint64_t>(src[12]) << 16) |
					(static_cast<uint64_t>(src[13]) << 24) |
					(static_cast<uint64_t>(src[14]) << 32) |
					(static_cast<uint64_t>(src[15]) << 40);

				for (int y = 0; y < 4; ++y)
				{
					for (int x = 0; x < 4; ++x)
					{
						uint8_t *const dst = rgba_pixel_data.data() + ((block_y * 4 + y) * desc.texture.width + (block_x * 4 + x)) * 4;

						unpack_bc4_value(red_0, red_1, (red_i >> (3 * (y * 4 + x))) & 0x7, dst);
						unpack_bc4_value(green_0, green_1, (green_i >> (3 * (y * 4 + x))) & 0x7, dst + 1);
						dst[2] = 0;
						dst[3] = 255;
					}
				}
			}
		}
		break;
	case format::bc7_typeless:
	case format::bc7_unorm:
	case format::bc7_unorm_srgb:
		// See https://docs.microsoft.com/windows/win32/direct3d11/bc7-format
		for (size_t block_y = 0; block_y < block_count_y; ++block_y, data_p += data.row_pitch)
		{
			for (size_t block_x = 0; block_x < block_count_x; ++block_x)
			{
				uint8_t texels[16][4];
				unpack_bc7_block(data_p + block_x * 16, texels);

				for (size_t y = 0; y < 4; ++y)
				{
					for (size_t x = 0; x < 4; ++x)
					{
						// Skip the padding texels of blocks that go beyond the texture size
						if (block_x * 4 + x >= desc.texture.width || block_y * 4 + y >= desc.texture.height)
							continue;

						uint8_t *const dst = rgba_pixel_data.data() + ((block_y * 4 + y) * desc.texture.width + (block_x * 4 + x)) * 4;
						std::memcpy(dst, texels[y * 4 + x], 4);
					}
				}
			}
		}
		break;
		//added from claude
		case format::r10g10b10a2_typeless:
		case format::r10g10b10a2_unorm:
		case format::r10g10b10a2_uint:
			for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
			{
				for (size_t x = 0; x < desc.texture.width; ++x)
				{
					const uint32_t* const src = reinterpret_cast<const uint32_t*>(data_p + x * 4);
					uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

					// Extraction des composants (10 bits R, 10 bits G, 10 bits B, 2 bits A)
					const uint32_t r10 = (*src) & 0x3FF;  // 10 premiers bits
					const uint32_t g10 = (*src >> 10) & 0x3FF;  // 10 bits suivants
					const uint32_t b10 = (*src >> 20) & 0x3FF;  // 10 bits suivants
					const uint32_t a2 = (*src >> 30) & 0x3;    // 2 derniers bits

					// Conversion de 10 bits vers 8 bits (0-1023 -> 0-255)
					// On divise par 1023 et multiplie par 255, ce qui équivaut à >> 2
					dst[0] = static_cast<uint8_t>((r10 * 255 + 511) / 1023);
					dst[1] = static_cast<uint8_t>((g10 * 255 + 511) / 1023);
					dst[2] = static_cast<uint8_t>((b10 * 255 + 511) / 1023);

					// Conversion de 2 bits vers 8 bits (0-3 -> 0-255)
					dst[3] = static_cast<uint8_t>(a2 * 85);  // 85 = 255/3
				}
			}
			break;

		case format::r16_typeless:
		case format::r16_unorm:
		case format::r16_uint:
		case format::r16_snorm:
		case format::r16_sint:
		case format::d16_unorm:
			for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
			{
				for (size_t x = 0; x < desc.texture.width; ++x)
				{
					const uint16_t* const src = reinterpret_cast<const uint16_t*>(data_p + x * 2);
					uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

					// Conversion de 16 bits vers 8 bits (0-65535 -> 0-255)
					dst[0] = static_cast<uint8_t>((*src * 255 + 32767) / 65535);
					dst[1] = 0;
					dst[2] = 0;
					dst[3] = 255;
				}
			}
			break;

		case format::r16g16_typeless:
		case format::r16g16_unorm:
		case format::r16g16_uint:
		case format::r16g16_snorm:
		case format::r16g16_sint:
			for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
			{
				for (size_t x = 0; x < desc.texture.width; ++x)
				{
					const uint16_t* const src = reinterpret_cast<const uint16_t*>(data_p + x * 4);
					uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

					// Conversion de 16 bits vers 8 bits pour R et G
					dst[0] = static_cast<uint8_t>((src[0] * 255 + 32767) / 65535);
					dst[1] = static_cast<uint8_t>((src[1] * 255 + 32767) / 65535);
					dst[2] = 0;
					dst[3] = 255;
				}
			}
			break;

			case format::r32_g8_typeless:
			case format::d32_float_s8_uint:
				// D3D12 : copying a depth-stencil texture to a buffer transfers ONE plane only.
				// Plane 0 = depth as R32_FLOAT, so 4 bytes per texel (not 8), and no stencil in the buffer.
				for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
				{
					for (size_t x = 0; x < desc.texture.width; ++x)
					{
						const uint8_t* const src = data_p + x * 4;
						uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

						float depth;
						std::memcpy(&depth, src, sizeof(depth));
						depth = std::isfinite(depth) ? std::clamp(depth, 0.0f, 1.0f) : 0.0f;

						// Depth is usually reversed-Z (close to 0 almost everywhere) : compress the range to make it visible
						const uint8_t v = static_cast<uint8_t>(std::pow(depth, 0.25f) * 255.0f + 0.5f);

						dst[0] = v;
						dst[1] = v;
						dst[2] = v;
						dst[3] = 255;
					}
				}
				break;

				case format::r16g16b16a16_typeless:
				case format::r16g16b16a16_unorm:
				case format::r16g16b16a16_uint:
				case format::r16g16b16a16_snorm:
				case format::r16g16b16a16_sint:
					for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
					{
						for (size_t x = 0; x < desc.texture.width; ++x)
						{
							const uint16_t* const src = reinterpret_cast<const uint16_t*>(data_p + x * 8);
							uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

							// Conversion de 16 bits vers 8 bits pour chaque canal (RGBA)
							dst[0] = static_cast<uint8_t>((src[0] * 255 + 32767) / 65535);
							dst[1] = static_cast<uint8_t>((src[1] * 255 + 32767) / 65535);
							dst[2] = static_cast<uint8_t>((src[2] * 255 + 32767) / 65535);
							dst[3] = static_cast<uint8_t>((src[3] * 255 + 32767) / 65535);
						}
					}
					break;

				case format::r24_g8_typeless:
				case format::d24_unorm_s8_uint:
					for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
					{
						for (size_t x = 0; x < desc.texture.width; ++x)
						{
							const uint32_t* const src = reinterpret_cast<const uint32_t*>(data_p + x * 4);
							uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

							// Extraction des composants (24 bits R, 8 bits G)
							const uint32_t r24 = (*src) & 0xFFFFFF;  // 24 premiers bits
							const uint32_t g8 = (*src >> 24) & 0xFF;      // 8 derniers bits

							// Conversion de 24 bits vers 8 bits (0-16777215 -> 0-255)
							dst[0] = static_cast<uint8_t>((r24 * 255 + 8388607) / 16777215);
							dst[1] = static_cast<uint8_t>(g8);
							dst[2] = 0;
							dst[3] = 255;
						}
					}
					break;

				case format::r16g16b16a16_float:
					for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
					{
						for (size_t x = 0; x < desc.texture.width; ++x)
						{
							const uint16_t* const src = reinterpret_cast<const uint16_t*>(data_p + x * 8);
							uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

							// 4 half floats (RGBA) -> [0, 1] -> [0, 255]
							dst[0] = f16_to_unorm8(src[0]);
							dst[1] = f16_to_unorm8(src[1]);
							dst[2] = f16_to_unorm8(src[2]);
							dst[3] = f16_to_unorm8(src[3]);
						}
					}
					break;

				case format::bc2_typeless:
				case format::bc2_unorm:
				case format::bc2_unorm_srgb:
					for (size_t block_y = 0; block_y < block_count_y; ++block_y, data_p += data.row_pitch)
					{
						for (size_t block_x = 0; block_x < block_count_x; ++block_x)
						{
							const uint8_t* const src = data_p + block_x * 16;

							// BC2 : 8 octets d'alpha explicite (4 bits par pixel) + 8 octets de couleur BC1
							// Les 8 premiers octets contiennent 16 valeurs alpha de 4 bits chacune
							const uint64_t alpha_data = *reinterpret_cast<const uint64_t*>(src);

							// Les 8 octets suivants sont identiques à BC1
							const uint16_t color_0 = *reinterpret_cast<const uint16_t*>(src + 8);
							const uint16_t color_1 = *reinterpret_cast<const uint16_t*>(src + 10);
							const uint32_t color_i = *reinterpret_cast<const uint32_t*>(src + 12);

							uint8_t color_0_rgb[3];
							unpack_r5g6b5(color_0, color_0_rgb);
							uint8_t color_1_rgb[3];
							unpack_r5g6b5(color_1, color_1_rgb);

							for (int y = 0; y < 4; ++y)
							{
								for (int x = 0; x < 4; ++x)
								{
									uint8_t* const dst = rgba_pixel_data.data() + ((block_y * 4 + y) * desc.texture.width + (block_x * 4 + x)) * 4;

									// Décodage de la couleur RGB (comme BC1, mais toujours non-dégénéré)
									unpack_bc1_value(color_0_rgb, color_1_rgb, (color_i >> (2 * (y * 4 + x))) & 0x3, dst, true);

									// Décodage de l'alpha (4 bits par pixel)
									const int pixel_index = y * 4 + x;
									const uint8_t alpha_4bit = static_cast<uint8_t>((alpha_data >> (4 * pixel_index)) & 0xF);

									// Conversion de 4 bits vers 8 bits (0-15 -> 0-255)
									dst[3] = static_cast<uint8_t>((alpha_4bit * 255 + 7) / 15);
								}
							}
						}
					}
					break;

				case format::r11g11b10_float:
					for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
					{
						for (size_t x = 0; x < desc.texture.width; ++x)
						{
							const uint32_t* const src = reinterpret_cast<const uint32_t*>(data_p + x * 4);
							uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

							// Extraction des composantes depuis le mot de 32 bits
							const uint32_t r11 = (*src) & 0x7FF;  // bits  0-10
							const uint32_t g11 = (*src >> 11) & 0x7FF;  // bits 11-21
							const uint32_t b10 = (*src >> 22) & 0x3FF;  // bits 22-31

							// Décodage en float puis conversion vers [0, 255]
							const float r = unpack_f11(r11);
							const float g = unpack_f11(g11);
							const float b = unpack_f10(b10);

							dst[0] = static_cast<uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255.0f + 0.5f);
							dst[1] = static_cast<uint8_t>(std::clamp(g, 0.0f, 1.0f) * 255.0f + 0.5f);
							dst[2] = static_cast<uint8_t>(std::clamp(b, 0.0f, 1.0f) * 255.0f + 0.5f);
							dst[3] = 255; // pas de canal alpha dans ce format
						}
					}
					break;

		case format::r16_float:
		case format::r16g16_float:
		case format::r32_float:
		case format::r32g32_float:
		case format::r32g32b32a32_float:
		{
			const bool is32 = desc.texture.format == format::r32_float || desc.texture.format == format::r32g32_float
				|| desc.texture.format == format::r32g32b32a32_float;
			const uint32_t channels =
				(desc.texture.format == format::r16_float || desc.texture.format == format::r32_float) ? 1 :
				(desc.texture.format == format::r16g16_float || desc.texture.format == format::r32g32_float) ? 2 : 4;
			const uint32_t texel_size = channels * (is32 ? 4 : 2);

			for (size_t y = 0; y < desc.texture.height; ++y, data_p += data.row_pitch)
			{
				for (size_t x = 0; x < desc.texture.width; ++x)
				{
					const uint8_t* const src = data_p + x * texel_size;
					uint8_t* const dst = rgba_pixel_data.data() + (y * desc.texture.width + x) * 4;

					dst[0] = dst[1] = dst[2] = 0;
					dst[3] = 255;
					for (uint32_t c = 0; c < channels; ++c)
					{
						if (is32) { float f; std::memcpy(&f, src + c * 4, 4); dst[c] = f32_to_unorm8(f); }
						else { uint16_t h; std::memcpy(&h, src + c * 2, 2); dst[c] = f16_to_unorm8(h); }
					}
				}
			}
			break;
		}
		default:
		// Unsupported format
		log_error_unsuported_format(desc, filepath);
		return false;
	}

	//const std::filesystem::path file_path = make_texture_file_path(hash);
	const std::filesystem::path file_path = filepath;

	if (file_path.extension() == L".bmp")
		return stbi_write_bmp(reinterpret_cast<const char*>(file_path.u8string().c_str()), desc.texture.width, desc.texture.height, 4, rgba_pixel_data.data()) != 0;
	else if (file_path.extension() == L".png")
		return stbi_write_png(reinterpret_cast<const char*>(file_path.u8string().c_str()), desc.texture.width, desc.texture.height, 4, rgba_pixel_data.data(), desc.texture.width * 4) != 0;
	else
		return false;
}
