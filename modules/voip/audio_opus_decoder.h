/**************************************************************************/
/*  audio_opus_decoder.h                                                  */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/variant.h"

struct OpusDecoder;

class AudioOpusDecoder : public RefCounted {
	GDCLASS(AudioOpusDecoder, RefCounted);

	OpusDecoder *decoder = nullptr;

	PackedVector2Array _decode(const uint8_t *p_packet, int p_packet_size, int p_frame_size, bool p_fec);

protected:
	static void _bind_methods();

public:
	static constexpr int SAMPLE_RATE = 48000;
	static constexpr int MAX_PACKET_SIZE = 1275;
	static constexpr int MAX_FRAME_SIZE = 5760;

	static int get_packet_frame_count(const PackedByteArray &p_packet);
	PackedVector2Array decode(const PackedByteArray &p_packet);
	PackedVector2Array decode_missing(int p_frame_size = 960);
	PackedVector2Array decode_fec(const PackedByteArray &p_next_packet, int p_frame_size = 960);
	void reset();

	AudioOpusDecoder();
	~AudioOpusDecoder();
};
