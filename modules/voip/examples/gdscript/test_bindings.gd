extends Node
## Optional --input=FILE and --output=FILE exchange one raw Opus packet.

var failures := 0


func _ready() -> void:
	var encoder := AudioOpusEncoder.new()
	var decoder := AudioOpusDecoder.new()
	var denoiser := AudioRNNoise.new()
	_check(AudioOpusEncoder.SAMPLE_RATE == 48000, "Encoder sample-rate constant")
	_check(AudioOpusDecoder.SAMPLE_RATE == 48000, "Decoder sample-rate constant")
	_check(AudioRNNoise.FRAME_SIZE == 480, "RNNoise frame-size constant")
	encoder.bitrate = 32000
	encoder.complexity = 6
	encoder.packet_loss_percent = 15
	encoder.fec_enabled = true
	encoder.dtx_enabled = false
	encoder.denoise_enabled = false
	encoder.frame_size = 960
	_check(encoder.bitrate == 32000 and encoder.complexity == 6, "Integer properties")
	_check(encoder.packet_loss_percent == 15 and encoder.fec_enabled, "FEC properties")
	_check(not encoder.dtx_enabled and not encoder.denoise_enabled, "Boolean properties")
	var frames := PackedVector2Array()
	frames.resize(encoder.frame_size)
	for i in frames.size():
		var sample := 0.25 * sin(TAU * 440.0 * i / 48000.0)
		frames[i] = Vector2(sample, sample)
	_check_audio(denoiser.process(frames), 960)
	_check(denoiser.get_voice_probability() >= 0.0 and denoiser.get_voice_probability() <= 1.0, "Speech probability")
	denoiser.reset()
	_check(denoiser.get_voice_probability() == 0.0, "RNNoise reset")
	var packet := encoder.encode(frames)
	_check(not packet.is_empty() and packet.size() <= AudioOpusEncoder.MAX_PACKET_SIZE, "Packed byte-array return")
	_check(AudioOpusDecoder.get_packet_frame_count(packet) == 960, "Static method")
	_check_audio(decoder.decode(packet), 960)
	var next_packet := encoder.encode(frames)
	_check_audio(decoder.decode_fec(next_packet), 960)
	_check_audio(decoder.decode(next_packet), 960)
	_check_audio(decoder.decode_missing(), 960)
	decoder.reset()
	encoder.reset()
	encoder.denoise_enabled = true
	_check(not encoder.encode(frames).is_empty(), "Integrated RNNoise")
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--input="):
			var incoming := FileAccess.get_file_as_bytes(argument.trim_prefix("--input="))
			decoder.reset()
			_check_audio(decoder.decode(incoming), 960)
		elif argument.begins_with("--output="):
			var file := FileAccess.open(argument.trim_prefix("--output="), FileAccess.WRITE)
			_check(file != null, "Packet output file")
			if file != null:
				file.store_buffer(packet)
	if failures == 0:
		print("VoIP GDScript bindings passed.")
	get_tree().quit(0 if failures == 0 else 1)


func _check_audio(frames: PackedVector2Array, expected: int) -> void:
	_check(frames.size() == expected, "Packed vector-array length")
	for frame in frames:
		if not frame.is_finite() or frame.x != frame.y:
			_check(false, "Finite mono PCM samples")
			break


func _check(condition: bool, message: String) -> void:
	if not condition:
		failures += 1
		push_error(message)
