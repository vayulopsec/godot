/**************************************************************************/
/*  audio_rnnoise.cpp                                                     */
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

#include "audio_rnnoise.h"

#include "core/object/class_db.h"

#include <rnnoise.h>

bool AudioRNNoise::_ensure_state() {
	if (!state) {
		state = rnnoise_create(nullptr);
	}
	return state != nullptr;
}

void AudioRNNoise::_process_frame(float *p_frame) {
	// RNNoise uses floating point samples in the signed 16-bit PCM range.
	for (int i = 0; i < FRAME_SIZE; i++) {
		p_frame[i] *= 32768.0f;
	}
	voice_probability = rnnoise_process_frame(state, p_frame, p_frame);
	for (int i = 0; i < FRAME_SIZE; i++) {
		p_frame[i] = CLAMP(p_frame[i] / 32768.0f, -1.0f, 1.0f);
	}
}

PackedVector2Array AudioRNNoise::process(const PackedVector2Array &p_frames) {
	ERR_FAIL_COND_V_MSG(p_frames.is_empty() || p_frames.size() % FRAME_SIZE != 0, PackedVector2Array(), "RNNoise requires a nonempty multiple of 480 frames at 48000 Hz.");
	ERR_FAIL_COND_V_MSG(!_ensure_state(), PackedVector2Array(), "Could not create the RNNoise state.");

	PackedVector2Array output;
	output.resize(p_frames.size());
	Vector2 *dst = output.ptrw();
	const Vector2 *src = p_frames.ptr();
	float frame[FRAME_SIZE];
	for (int offset = 0; offset < p_frames.size(); offset += FRAME_SIZE) {
		for (int i = 0; i < FRAME_SIZE; i++) {
			real_t sample = src[offset + i].x * 0.5 + src[offset + i].y * 0.5;
			frame[i] = Math::is_finite(sample) ? CLAMP(sample, -1.0, 1.0) : 0.0;
		}
		_process_frame(frame);
		for (int i = 0; i < FRAME_SIZE; i++) {
			dst[offset + i] = Vector2(frame[i], frame[i]);
		}
	}
	return output;
}

float AudioRNNoise::get_voice_probability() const {
	return voice_probability;
}

void AudioRNNoise::reset() {
	if (state) {
		rnnoise_destroy(state);
		state = nullptr;
	}
	voice_probability = 0.0f;
}

AudioRNNoise::~AudioRNNoise() {
	reset();
}

void AudioRNNoise::_bind_methods() {
	ClassDB::bind_method(D_METHOD("process", "frames"), &AudioRNNoise::process);
	ClassDB::bind_method(D_METHOD("get_voice_probability"), &AudioRNNoise::get_voice_probability);
	ClassDB::bind_method(D_METHOD("reset"), &AudioRNNoise::reset);

	BIND_CONSTANT(SAMPLE_RATE);
	BIND_CONSTANT(FRAME_SIZE);
}
