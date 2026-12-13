/**************************************************************************/
/*  audio_opus_decoder.cpp                                                */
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

#include "audio_opus_decoder.h"

#include "core/object/class_db.h"

#include <opus.h>

int AudioOpusDecoder::get_packet_frame_count(const PackedByteArray &p_packet) {
	if (p_packet.is_empty() || p_packet.size() > MAX_PACKET_SIZE) {
		return 0;
	}
	// Parse the complete packet, rather than trusting only the duration in its header.
	const unsigned char *frames[48];
	opus_int16 sizes[48];
	int count = opus_packet_parse(p_packet.ptr(), p_packet.size(), nullptr, frames, sizes, nullptr);
	if (count < 0) {
		return 0;
	}
	int samples = opus_packet_get_nb_samples(p_packet.ptr(), p_packet.size(), SAMPLE_RATE);
	return samples > 0 && samples <= MAX_FRAME_SIZE ? samples : 0;
}

PackedVector2Array AudioOpusDecoder::_decode(const uint8_t *p_packet, int p_packet_size, int p_frame_size, bool p_fec) {
	ERR_FAIL_NULL_V(decoder, PackedVector2Array());
	float samples[MAX_FRAME_SIZE];
	int count = opus_decode_float(decoder, p_packet, p_packet_size, samples, p_frame_size, p_fec);
	ERR_FAIL_COND_V_MSG(count < 0, PackedVector2Array(), vformat("Opus decoding failed: %s.", opus_strerror(count)));

	PackedVector2Array output;
	output.resize(count);
	Vector2 *dst = output.ptrw();
	for (int i = 0; i < count; i++) {
		dst[i] = Vector2(samples[i], samples[i]);
	}
	return output;
}

PackedVector2Array AudioOpusDecoder::decode(const PackedByteArray &p_packet) {
	int frame_count = get_packet_frame_count(p_packet);
	ERR_FAIL_COND_V_MSG(frame_count == 0, PackedVector2Array(), "Invalid or oversized Opus voice packet.");
	return _decode(p_packet.ptr(), p_packet.size(), frame_count, false);
}

PackedVector2Array AudioOpusDecoder::decode_missing(int p_frame_size) {
	ERR_FAIL_COND_V_MSG(p_frame_size <= 0 || p_frame_size > MAX_FRAME_SIZE || p_frame_size % 120 != 0, PackedVector2Array(), "Missing frame size must be a positive multiple of 120, up to 5760 (120 ms).");
	return _decode(nullptr, 0, p_frame_size, false);
}

PackedVector2Array AudioOpusDecoder::decode_fec(const PackedByteArray &p_next_packet, int p_frame_size) {
	ERR_FAIL_COND_V_MSG(p_frame_size <= 0 || p_frame_size > MAX_FRAME_SIZE || p_frame_size % 120 != 0, PackedVector2Array(), "Missing frame size must be a positive multiple of 120, up to 5760 (120 ms).");
	ERR_FAIL_COND_V_MSG(get_packet_frame_count(p_next_packet) == 0, PackedVector2Array(), "Invalid or oversized Opus voice packet.");
	return _decode(p_next_packet.ptr(), p_next_packet.size(), p_frame_size, true);
}

void AudioOpusDecoder::reset() {
	ERR_FAIL_NULL(decoder);
	int error = opus_decoder_ctl(decoder, OPUS_RESET_STATE);
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not reset Opus: %s.", opus_strerror(error)));
}

AudioOpusDecoder::AudioOpusDecoder() {
	int error = OPUS_OK;
	decoder = opus_decoder_create(SAMPLE_RATE, 1, &error);
	ERR_FAIL_COND_MSG(error != OPUS_OK || !decoder, vformat("Could not create Opus decoder: %s.", opus_strerror(error)));
}

AudioOpusDecoder::~AudioOpusDecoder() {
	if (decoder) {
		opus_decoder_destroy(decoder);
	}
}

void AudioOpusDecoder::_bind_methods() {
	ClassDB::bind_static_method("AudioOpusDecoder", D_METHOD("get_packet_frame_count", "packet"), &AudioOpusDecoder::get_packet_frame_count);
	ClassDB::bind_method(D_METHOD("decode", "packet"), &AudioOpusDecoder::decode);
	ClassDB::bind_method(D_METHOD("decode_missing", "frame_size"), &AudioOpusDecoder::decode_missing, DEFVAL(960));
	ClassDB::bind_method(D_METHOD("decode_fec", "next_packet", "frame_size"), &AudioOpusDecoder::decode_fec, DEFVAL(960));
	ClassDB::bind_method(D_METHOD("reset"), &AudioOpusDecoder::reset);

	BIND_CONSTANT(SAMPLE_RATE);
	BIND_CONSTANT(MAX_PACKET_SIZE);
	BIND_CONSTANT(MAX_FRAME_SIZE);
}
