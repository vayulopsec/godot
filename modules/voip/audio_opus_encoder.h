/**************************************************************************/
/*  audio_opus_encoder.h                                                  */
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

#include "audio_rnnoise.h"

struct OpusEncoder;

class AudioOpusEncoder : public RefCounted {
	GDCLASS(AudioOpusEncoder, RefCounted);

	OpusEncoder *encoder = nullptr;
	Ref<AudioRNNoise> denoiser;
	int frame_size = 960;
	int bitrate = 24000;
	int complexity = 5;
	int packet_loss_percent = 10;
	bool fec_enabled = true;
	bool dtx_enabled = false;
	bool denoise_enabled = true;

protected:
	static void _bind_methods();

public:
	static constexpr int SAMPLE_RATE = 48000;
	static constexpr int MAX_PACKET_SIZE = 1275;

	PackedByteArray encode(const PackedVector2Array &p_frames);
	void reset();

	void set_frame_size(int p_frame_size);
	int get_frame_size() const;
	void set_bitrate(int p_bitrate);
	int get_bitrate() const;
	void set_complexity(int p_complexity);
	int get_complexity() const;
	void set_packet_loss_percent(int p_percent);
	int get_packet_loss_percent() const;
	void set_fec_enabled(bool p_enabled);
	bool is_fec_enabled() const;
	void set_dtx_enabled(bool p_enabled);
	bool is_dtx_enabled() const;
	void set_denoise_enabled(bool p_enabled);
	bool is_denoise_enabled() const;
	float get_voice_probability() const;

	AudioOpusEncoder();
	~AudioOpusEncoder();
};
