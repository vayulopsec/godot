/**************************************************************************/
/*  voip_bindings_test.cpp                                                */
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

#include "voip_bindings_test.h"

#include <godot_cpp/classes/audio_opus_decoder.hpp>
#include <godot_cpp/classes/audio_opus_encoder.hpp>
#include <godot_cpp/classes/audio_rn_noise.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

namespace godot {

void VoipBindingsTestCpp::check(bool p_condition, const String &p_message) {
	if (!p_condition) {
		failures++;
		UtilityFunctions::push_error(p_message);
	}
}

void VoipBindingsTestCpp::check_audio(const PackedVector2Array &p_frames, int p_expected) {
	check(p_frames.size() == p_expected, "Packed vector-array length");
	for (int64_t i = 0; i < p_frames.size(); i++) {
		Vector2 frame = p_frames[i];
		if (!frame.is_finite() || frame.x != frame.y) {
			check(false, "Finite mono PCM samples");
			break;
		}
	}
}

void VoipBindingsTestCpp::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	Ref<AudioOpusEncoder> encoder;
	Ref<AudioOpusDecoder> decoder;
	Ref<AudioRNNoise> denoiser;
	encoder.instantiate();
	decoder.instantiate();
	denoiser.instantiate();
	check(AudioOpusEncoder::SAMPLE_RATE == 48000, "Encoder sample-rate constant");
	check(AudioOpusDecoder::SAMPLE_RATE == 48000, "Decoder sample-rate constant");
	check(AudioRNNoise::FRAME_SIZE == 480, "RNNoise frame-size constant");
	encoder->set_bitrate(32000);
	encoder->set_complexity(6);
	encoder->set_packet_loss_percent(15);
	encoder->set_fec_enabled(true);
	encoder->set_dtx_enabled(false);
	encoder->set_denoise_enabled(false);
	encoder->set_frame_size(960);
	check(encoder->get_bitrate() == 32000 && encoder->get_complexity() == 6, "Integer properties");
	check(encoder->get_packet_loss_percent() == 15 && encoder->is_fec_enabled(), "FEC properties");
	check(!encoder->is_dtx_enabled() && !encoder->is_denoise_enabled(), "Boolean properties");

	PackedVector2Array frames;
	frames.resize(encoder->get_frame_size());
	for (int64_t i = 0; i < frames.size(); i++) {
		real_t sample = 0.25 * std::sin(6.283185307179586 * 440.0 * i / 48000.0);
		frames.set(i, Vector2(sample, sample));
	}
	check_audio(denoiser->process(frames), 960);
	check(denoiser->get_voice_probability() >= 0.0f && denoiser->get_voice_probability() <= 1.0f, "Speech probability");
	denoiser->reset();
	check(denoiser->get_voice_probability() == 0.0f, "RNNoise reset");
	PackedByteArray packet = encoder->encode(frames);
	check(!packet.is_empty() && packet.size() <= AudioOpusEncoder::MAX_PACKET_SIZE, "Packed byte-array return");
	check(AudioOpusDecoder::get_packet_frame_count(packet) == 960, "Static method");
	check_audio(decoder->decode(packet), 960);
	PackedByteArray next_packet = encoder->encode(frames);
	check_audio(decoder->decode_fec(next_packet), 960);
	check_audio(decoder->decode(next_packet), 960);
	check_audio(decoder->decode_missing(), 960);
	decoder->reset();
	encoder->reset();
	encoder->set_denoise_enabled(true);
	check(!encoder->encode(frames).is_empty(), "Integrated RNNoise");

	PackedStringArray arguments = OS::get_singleton()->get_cmdline_user_args();
	for (int64_t i = 0; i < arguments.size(); i++) {
		String argument = arguments[i];
		if (argument.begins_with("--input=")) {
			PackedByteArray incoming = FileAccess::get_file_as_bytes(argument.trim_prefix("--input="));
			decoder->reset();
			check_audio(decoder->decode(incoming), 960);
		} else if (argument.begins_with("--output=")) {
			Ref<FileAccess> file = FileAccess::open(argument.trim_prefix("--output="), FileAccess::WRITE);
			check(file.is_valid(), "Packet output file");
			if (file.is_valid()) {
				file->store_buffer(packet);
			}
		}
	}
	if (failures == 0) {
		UtilityFunctions::print("VoIP C++ GDExtension bindings passed.");
	}
	get_tree()->quit(failures == 0 ? 0 : 1);
}

} // namespace godot
