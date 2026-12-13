/**************************************************************************/
/*  test_voip.h                                                           */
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

#include "tests/test_macros.h"

#include "modules/voip/audio_opus_decoder.h"
#include "modules/voip/audio_opus_encoder.h"
#include "modules/voip/audio_rnnoise.h"

#include <limits>

namespace TestVoIP {

PackedVector2Array make_tone(int p_frame_count, int p_offset = 0) {
	PackedVector2Array frames;
	frames.resize(p_frame_count);
	for (int i = 0; i < p_frame_count; i++) {
		real_t sample = 0.25 * Math::sin(Math::TAU * 440.0 * (i + p_offset) / 48000.0);
		frames.set(i, Vector2(sample, sample));
	}
	return frames;
}

void check_audio(const PackedVector2Array &p_frames, int p_expected_count) {
	REQUIRE(p_frames.size() == p_expected_count);
	for (const Vector2 &frame : p_frames) {
		CHECK(Math::is_finite(frame.x));
		CHECK(frame.x == frame.y);
	}
}

TEST_CASE("[VoIP] Opus round trip preserves duration and signal") {
	AudioOpusEncoder encoder;
	AudioOpusDecoder decoder;
	encoder.set_denoise_enabled(false);
	for (int frame_size : { 480, 960, 1920, 2880 }) {
		encoder.reset();
		decoder.reset();
		encoder.set_frame_size(frame_size);
		double energy = 0.0;
		for (int packet_index = 0; packet_index < 4; packet_index++) {
			PackedByteArray packet = encoder.encode(make_tone(frame_size, packet_index * frame_size));
			REQUIRE(!packet.is_empty());
			CHECK(packet.size() <= AudioOpusEncoder::MAX_PACKET_SIZE);
			CHECK(AudioOpusDecoder::get_packet_frame_count(packet) == frame_size);
			PackedVector2Array decoded = decoder.decode(packet);
			check_audio(decoded, frame_size);
			for (const Vector2 &frame : decoded) {
				energy += frame.x * frame.x;
			}
		}
		CHECK(energy > 1.0);
	}
}

TEST_CASE("[VoIP] Lost packets support PLC and FEC followed by normal decoding") {
	AudioOpusEncoder encoder;
	AudioOpusDecoder decoder;
	encoder.set_denoise_enabled(false);
	PackedByteArray first = encoder.encode(make_tone(960));
	encoder.encode(make_tone(960, 960)); // Simulate a dropped packet.
	PackedByteArray next = encoder.encode(make_tone(960, 1920));
	check_audio(decoder.decode(first), 960);
	check_audio(decoder.decode_fec(next, 960), 960);
	check_audio(decoder.decode(next), 960);
	check_audio(decoder.decode_missing(960), 960);
	check_audio(decoder.decode_missing(480), 480);
	decoder.reset();
	check_audio(decoder.decode_missing(), 960);
}

TEST_CASE("[VoIP] Invalid packets and frame sizes are rejected") {
	AudioOpusEncoder encoder;
	AudioOpusDecoder decoder;
	PackedByteArray oversized;
	oversized.resize(AudioOpusDecoder::MAX_PACKET_SIZE + 1);
	PackedByteArray truncated;
	truncated.push_back(3); // An Opus code 3 packet requires a second header byte.
	CHECK(AudioOpusDecoder::get_packet_frame_count(PackedByteArray()) == 0);
	CHECK(AudioOpusDecoder::get_packet_frame_count(oversized) == 0);
	CHECK(AudioOpusDecoder::get_packet_frame_count(truncated) == 0);

	ERR_PRINT_OFF;
	CHECK(encoder.encode(make_tone(480)).is_empty());
	CHECK(decoder.decode(PackedByteArray()).is_empty());
	CHECK(decoder.decode(oversized).is_empty());
	CHECK(decoder.decode(truncated).is_empty());
	CHECK(decoder.decode_missing(0).is_empty());
	CHECK(decoder.decode_missing(121).is_empty());
	CHECK(decoder.decode_missing(5880).is_empty());
	CHECK(decoder.decode_fec(truncated).is_empty());
	encoder.set_frame_size(481);
	encoder.set_bitrate(-1);
	encoder.set_complexity(11);
	encoder.set_packet_loss_percent(101);
	ERR_PRINT_ON;
	CHECK(encoder.get_frame_size() == 960);
	CHECK(encoder.get_bitrate() == 24000);
	CHECK(encoder.get_complexity() == 5);
	CHECK(encoder.get_packet_loss_percent() == 10);
}

TEST_CASE("[VoIP] RNNoise processes normalized audio and resets its history") {
	AudioRNNoise denoiser;
	PackedVector2Array input = make_tone(960);
	PackedVector2Array first = denoiser.process(input);
	check_audio(first, 960);
	CHECK(denoiser.get_voice_probability() >= 0.0f);
	CHECK(denoiser.get_voice_probability() <= 1.0f);
	denoiser.process(make_tone(960, 960));
	denoiser.reset();
	CHECK(denoiser.get_voice_probability() == 0.0f);
	CHECK(denoiser.process(input) == first);

	ERR_PRINT_OFF;
	CHECK(denoiser.process(PackedVector2Array()).is_empty());
	CHECK(denoiser.process(make_tone(481)).is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[VoIP] Encoder denoising matches the standalone RNNoise pipeline") {
	AudioOpusEncoder integrated;
	AudioOpusEncoder separate;
	AudioRNNoise denoiser;
	separate.set_denoise_enabled(false);
	for (int i = 0; i < 4; i++) {
		PackedVector2Array input = make_tone(960, i * 960);
		CHECK(integrated.encode(input) == separate.encode(denoiser.process(input)));
		CHECK(integrated.get_voice_probability() == denoiser.get_voice_probability());
	}
	integrated.reset();
	CHECK(integrated.get_voice_probability() == 0.0f);
}

TEST_CASE("[VoIP] Nonfinite capture samples do not corrupt codec state") {
	PackedVector2Array input = make_tone(960);
	input.set(0, Vector2(std::numeric_limits<real_t>::quiet_NaN(), 0));
	input.set(1, Vector2(std::numeric_limits<real_t>::infinity(), 0));
	input.set(2, Vector2(-std::numeric_limits<real_t>::infinity(), 0));
	AudioOpusEncoder encoder;
	AudioOpusDecoder decoder;
	PackedByteArray packet = encoder.encode(input);
	REQUIRE(!packet.is_empty());
	check_audio(decoder.decode(packet), 960);
	check_audio(decoder.decode(encoder.encode(make_tone(960, 960))), 960);
}

} // namespace TestVoIP
