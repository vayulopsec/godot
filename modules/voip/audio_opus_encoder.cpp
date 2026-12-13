/**************************************************************************/
/*  audio_opus_encoder.cpp                                                */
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

#include "audio_opus_encoder.h"

#include "core/object/class_db.h"

#include <opus.h>

PackedByteArray AudioOpusEncoder::encode(const PackedVector2Array &p_frames) {
	ERR_FAIL_NULL_V(encoder, PackedByteArray());
	ERR_FAIL_COND_V_MSG(p_frames.size() != frame_size, PackedByteArray(), "The input must contain exactly frame_size frames at 48000 Hz.");
	if (denoise_enabled) {
		if (denoiser.is_null()) {
			denoiser.instantiate();
		}
		ERR_FAIL_COND_V_MSG(!denoiser->_ensure_state(), PackedByteArray(), "Could not create the RNNoise state.");
	}

	float samples[2880];
	const Vector2 *src = p_frames.ptr();
	for (int i = 0; i < frame_size; i++) {
		real_t sample = src[i].x * 0.5 + src[i].y * 0.5;
		samples[i] = Math::is_finite(sample) ? CLAMP(sample, -1.0, 1.0) : 0.0;
	}
	if (denoise_enabled) {
		for (int offset = 0; offset < frame_size; offset += AudioRNNoise::FRAME_SIZE) {
			denoiser->_process_frame(samples + offset);
		}
	}

	PackedByteArray packet;
	packet.resize(MAX_PACKET_SIZE);
	int size = opus_encode_float(encoder, samples, frame_size, packet.ptrw(), MAX_PACKET_SIZE);
	ERR_FAIL_COND_V_MSG(size < 0, PackedByteArray(), vformat("Opus encoding failed: %s.", opus_strerror(size)));
	packet.resize(size);
	return packet;
}

void AudioOpusEncoder::reset() {
	ERR_FAIL_NULL(encoder);
	int error = opus_encoder_ctl(encoder, OPUS_RESET_STATE);
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not reset Opus: %s.", opus_strerror(error)));
	if (denoiser.is_valid()) {
		denoiser->reset();
	}
}

void AudioOpusEncoder::set_frame_size(int p_frame_size) {
	ERR_FAIL_COND_MSG(p_frame_size != 480 && p_frame_size != 960 && p_frame_size != 1920 && p_frame_size != 2880, "Frame size must be 480, 960, 1920, or 2880 (10, 20, 40, or 60 ms at 48000 Hz).");
	frame_size = p_frame_size;
}

int AudioOpusEncoder::get_frame_size() const {
	return frame_size;
}

void AudioOpusEncoder::set_bitrate(int p_bitrate) {
	ERR_FAIL_COND_MSG(p_bitrate < 500 || p_bitrate > 512000, "Bitrate must be between 500 and 512000 bits per second.");
	ERR_FAIL_NULL(encoder);
	int error = opus_encoder_ctl(encoder, OPUS_SET_BITRATE(p_bitrate));
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not set Opus bitrate: %s.", opus_strerror(error)));
	bitrate = p_bitrate;
}

int AudioOpusEncoder::get_bitrate() const {
	return bitrate;
}

void AudioOpusEncoder::set_complexity(int p_complexity) {
	ERR_FAIL_COND_MSG(p_complexity < 0 || p_complexity > 10, "Complexity must be between 0 and 10.");
	ERR_FAIL_NULL(encoder);
	int error = opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(p_complexity));
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not set Opus complexity: %s.", opus_strerror(error)));
	complexity = p_complexity;
}

int AudioOpusEncoder::get_complexity() const {
	return complexity;
}

void AudioOpusEncoder::set_packet_loss_percent(int p_percent) {
	ERR_FAIL_COND_MSG(p_percent < 0 || p_percent > 100, "Packet loss must be between 0 and 100 percent.");
	ERR_FAIL_NULL(encoder);
	int error = opus_encoder_ctl(encoder, OPUS_SET_PACKET_LOSS_PERC(p_percent));
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not set Opus packet loss: %s.", opus_strerror(error)));
	packet_loss_percent = p_percent;
}

int AudioOpusEncoder::get_packet_loss_percent() const {
	return packet_loss_percent;
}

void AudioOpusEncoder::set_fec_enabled(bool p_enabled) {
	ERR_FAIL_NULL(encoder);
	int error = opus_encoder_ctl(encoder, OPUS_SET_INBAND_FEC(p_enabled));
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not set Opus FEC: %s.", opus_strerror(error)));
	fec_enabled = p_enabled;
}

bool AudioOpusEncoder::is_fec_enabled() const {
	return fec_enabled;
}

void AudioOpusEncoder::set_dtx_enabled(bool p_enabled) {
	ERR_FAIL_NULL(encoder);
	int error = opus_encoder_ctl(encoder, OPUS_SET_DTX(p_enabled));
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not set Opus DTX: %s.", opus_strerror(error)));
	dtx_enabled = p_enabled;
}

bool AudioOpusEncoder::is_dtx_enabled() const {
	return dtx_enabled;
}

void AudioOpusEncoder::set_denoise_enabled(bool p_enabled) {
	if (denoise_enabled == p_enabled) {
		return;
	}
	denoise_enabled = p_enabled;
	denoiser.unref();
}

bool AudioOpusEncoder::is_denoise_enabled() const {
	return denoise_enabled;
}

float AudioOpusEncoder::get_voice_probability() const {
	return denoiser.is_valid() ? denoiser->get_voice_probability() : 0.0f;
}

AudioOpusEncoder::AudioOpusEncoder() {
	int error = OPUS_OK;
	encoder = opus_encoder_create(SAMPLE_RATE, 1, OPUS_APPLICATION_VOIP, &error);
	ERR_FAIL_COND_MSG(error != OPUS_OK || !encoder, vformat("Could not create Opus encoder: %s.", opus_strerror(error)));
	set_bitrate(bitrate);
	set_complexity(complexity);
	set_packet_loss_percent(packet_loss_percent);
	set_fec_enabled(fec_enabled);
	set_dtx_enabled(dtx_enabled);
	error = opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
	ERR_FAIL_COND_MSG(error != OPUS_OK, vformat("Could not set Opus voice mode: %s.", opus_strerror(error)));
}

AudioOpusEncoder::~AudioOpusEncoder() {
	if (encoder) {
		opus_encoder_destroy(encoder);
	}
}

void AudioOpusEncoder::_bind_methods() {
	ClassDB::bind_method(D_METHOD("encode", "frames"), &AudioOpusEncoder::encode);
	ClassDB::bind_method(D_METHOD("reset"), &AudioOpusEncoder::reset);
	ClassDB::bind_method(D_METHOD("set_frame_size", "frames"), &AudioOpusEncoder::set_frame_size);
	ClassDB::bind_method(D_METHOD("get_frame_size"), &AudioOpusEncoder::get_frame_size);
	ClassDB::bind_method(D_METHOD("set_bitrate", "bits_per_second"), &AudioOpusEncoder::set_bitrate);
	ClassDB::bind_method(D_METHOD("get_bitrate"), &AudioOpusEncoder::get_bitrate);
	ClassDB::bind_method(D_METHOD("set_complexity", "complexity"), &AudioOpusEncoder::set_complexity);
	ClassDB::bind_method(D_METHOD("get_complexity"), &AudioOpusEncoder::get_complexity);
	ClassDB::bind_method(D_METHOD("set_packet_loss_percent", "percent"), &AudioOpusEncoder::set_packet_loss_percent);
	ClassDB::bind_method(D_METHOD("get_packet_loss_percent"), &AudioOpusEncoder::get_packet_loss_percent);
	ClassDB::bind_method(D_METHOD("set_fec_enabled", "enabled"), &AudioOpusEncoder::set_fec_enabled);
	ClassDB::bind_method(D_METHOD("is_fec_enabled"), &AudioOpusEncoder::is_fec_enabled);
	ClassDB::bind_method(D_METHOD("set_dtx_enabled", "enabled"), &AudioOpusEncoder::set_dtx_enabled);
	ClassDB::bind_method(D_METHOD("is_dtx_enabled"), &AudioOpusEncoder::is_dtx_enabled);
	ClassDB::bind_method(D_METHOD("set_denoise_enabled", "enabled"), &AudioOpusEncoder::set_denoise_enabled);
	ClassDB::bind_method(D_METHOD("is_denoise_enabled"), &AudioOpusEncoder::is_denoise_enabled);
	ClassDB::bind_method(D_METHOD("get_voice_probability"), &AudioOpusEncoder::get_voice_probability);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame_size", PROPERTY_HINT_ENUM, "10 ms:480,20 ms:960,40 ms:1920,60 ms:2880"), "set_frame_size", "get_frame_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bitrate", PROPERTY_HINT_RANGE, "500,512000,1,suffix:bit/s"), "set_bitrate", "get_bitrate");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "complexity", PROPERTY_HINT_RANGE, "0,10,1"), "set_complexity", "get_complexity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "packet_loss_percent", PROPERTY_HINT_RANGE, "0,100,1,suffix:%"), "set_packet_loss_percent", "get_packet_loss_percent");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fec_enabled"), "set_fec_enabled", "is_fec_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "dtx_enabled"), "set_dtx_enabled", "is_dtx_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "denoise_enabled"), "set_denoise_enabled", "is_denoise_enabled");

	BIND_CONSTANT(SAMPLE_RATE);
	BIND_CONSTANT(MAX_PACKET_SIZE);
}
