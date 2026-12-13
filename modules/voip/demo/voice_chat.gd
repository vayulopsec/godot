extends Node
## Start with --host, --server, or --connect=IP after the engine's -- separator.

const PORT := 7000
const FRAME_SIZE := 960
const FRAME_USEC := 20000
const JITTER_USEC := 60000
const MAX_QUEUED_PACKETS := 16
const MAX_PEERS := 8

class Speaker:
	var decoder := AudioOpusDecoder.new()
	var packets: Dictionary[int, PackedByteArray] = {}
	var player: AudioStreamPlayer
	var playback: AudioStreamGeneratorPlayback
	var expected := 0
	var deadline := 0
	var last_received := 0
	var consecutive_losses := 0
	var playing := false

var encoder := AudioOpusEncoder.new()
var capture: AudioEffectCapture
var microphone: AudioStreamPlayer
var speakers: Dictionary[int, Speaker] = {}
var sequence := 0
var transmit := true
var relay_only := false
var status_label: Label
var capture_bus_name := "VoiceCapture"


func _ready() -> void:
	var address := ""
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--connect="):
			address = argument.trim_prefix("--connect=")
		elif argument == "--server":
			relay_only = true
	_build_ui()
	multiplayer.peer_disconnected.connect(_remove_speaker)
	multiplayer.connected_to_server.connect(func(): _set_status("Connected. Speak into your microphone."))
	multiplayer.connection_failed.connect(func(): _set_status("Connection failed."))
	multiplayer.server_disconnected.connect(_server_disconnected)
	var peer := ENetMultiplayerPeer.new()
	var error: Error
	if address.is_empty():
		error = peer.create_server(PORT, MAX_PEERS, 2)
	else:
		error = peer.create_client(address, PORT, 2)
	if error != OK:
		_set_status("ENet failed: %s" % error_string(error))
		set_process(false)
		return
	multiplayer.multiplayer_peer = peer
	_set_status("Listening on UDP %d" % PORT if address.is_empty() else "Connecting to %s" % address)
	if not relay_only:
		if int(AudioServer.get_mix_rate()) != AudioOpusEncoder.SAMPLE_RATE:
			_set_status("Set the project's audio mix rate to 48000 Hz and restart.")
			return
		_start_microphone()


func _build_ui() -> void:
	if DisplayServer.get_name() == "headless":
		return
	var box := VBoxContainer.new()
	box.position = Vector2(24, 24)
	add_child(box)
	var title := Label.new()
	title.text = "Opus + RNNoise voice chat"
	box.add_child(title)
	status_label = Label.new()
	box.add_child(status_label)
	var toggle := CheckButton.new()
	toggle.text = "Transmit microphone (use headphones)"
	toggle.button_pressed = true
	toggle.toggled.connect(func(enabled: bool): transmit = enabled)
	box.add_child(toggle)
	var info := Label.new()
	info.text = "48 kHz · mono · 24 kbit/s · RNNoise · FEC\nLaunch another instance with -- --connect=IP"
	box.add_child(info)


func _set_status(text: String) -> void:
	print(text)
	if is_instance_valid(status_label):
		status_label.text = text


func _start_microphone() -> void:
	AudioServer.add_bus()
	var bus := AudioServer.bus_count - 1
	AudioServer.set_bus_name(bus, capture_bus_name)
	capture = AudioEffectCapture.new()
	capture.buffer_length = 0.2
	AudioServer.add_bus_effect(bus, capture)
	AudioServer.set_bus_mute(bus, true)
	microphone = AudioStreamPlayer.new()
	microphone.stream = AudioStreamMicrophone.new()
	microphone.bus = capture_bus_name
	add_child(microphone)
	microphone.play()


func _process(_delta: float) -> void:
	var connected := multiplayer.multiplayer_peer.get_connection_status() == MultiplayerPeer.CONNECTION_CONNECTED
	if capture != null:
		if not connected:
			capture.clear_buffer()
		else:
			# Drop stale capture after a long application stall.
			if capture.get_frames_available() > FRAME_SIZE * 5:
				capture.clear_buffer()
			while capture.can_get_buffer(FRAME_SIZE):
				var frames := capture.get_buffer(FRAME_SIZE)
				# Keep the codec and network timeline continuous while muted.
				if not transmit:
					frames.fill(Vector2.ZERO)
				var packet := encoder.encode(frames)
				if not packet.is_empty():
					if multiplayer.is_server():
						for peer_id in multiplayer.get_peers():
							_receive_voice.rpc_id(peer_id, 1, sequence, packet)
					else:
						_submit_voice.rpc_id(1, sequence, packet)
					sequence += 1
	var now := Time.get_ticks_usec()
	for peer_id in speakers.keys():
		var speaker: Speaker = speakers[peer_id]
		if now - speaker.last_received > 1000000:
			_remove_speaker(peer_id)
			continue
		# Bound catch-up work and accumulated latency after a local stall.
		if now - speaker.deadline > JITTER_USEC + FRAME_USEC * 3:
			_remove_speaker(peer_id)
			continue
		if not speaker.playing:
			if now < speaker.deadline:
				continue
			speaker.playing = true
		var processed := 0
		# Queue PCM ahead of the audio thread to tolerate the main frame cadence.
		while now + FRAME_USEC * 2 >= speaker.deadline and processed < 4:
			if not speaker.playback.can_push_buffer(FRAME_SIZE):
				break
			var pcm: PackedVector2Array
			if speaker.packets.has(speaker.expected):
				pcm = speaker.decoder.decode(speaker.packets[speaker.expected])
				speaker.packets.erase(speaker.expected)
				speaker.consecutive_losses = 0
			elif speaker.packets.has(speaker.expected + 1):
				pcm = speaker.decoder.decode_fec(speaker.packets[speaker.expected + 1], FRAME_SIZE)
				speaker.consecutive_losses += 1
			else:
				pcm = speaker.decoder.decode_missing(FRAME_SIZE)
				speaker.consecutive_losses += 1
			if pcm.size() != FRAME_SIZE:
				pcm = speaker.decoder.decode_missing(FRAME_SIZE)
			speaker.playback.push_buffer(pcm)
			speaker.expected += 1
			speaker.deadline += FRAME_USEC
			processed += 1
		if speaker.consecutive_losses >= MAX_QUEUED_PACKETS:
			_remove_speaker(peer_id)


@rpc("any_peer", "call_remote", "unreliable", 1)
func _submit_voice(packet_sequence: int, packet: PackedByteArray) -> void:
	if not multiplayer.is_server() or not _valid_packet(packet_sequence, packet):
		return
	var sender := multiplayer.get_remote_sender_id()
	if not multiplayer.get_peers().has(sender):
		return
	_queue_packet(sender, packet_sequence, packet)
	for peer_id in multiplayer.get_peers():
		if peer_id != sender:
			_receive_voice.rpc_id(peer_id, sender, packet_sequence, packet)


@rpc("authority", "call_remote", "unreliable", 1)
func _receive_voice(speaker_id: int, packet_sequence: int, packet: PackedByteArray) -> void:
	if speaker_id != multiplayer.get_unique_id() and _valid_packet(packet_sequence, packet):
		_queue_packet(speaker_id, packet_sequence, packet)


func _valid_packet(packet_sequence: int, packet: PackedByteArray) -> bool:
	return packet_sequence >= 0 and packet_sequence < 0x7FFFFFFFFFFFFF00 and AudioOpusDecoder.get_packet_frame_count(packet) == FRAME_SIZE


func _queue_packet(peer_id: int, packet_sequence: int, packet: PackedByteArray) -> void:
	if relay_only:
		return
	if not speakers.has(peer_id):
		if speakers.size() >= MAX_PEERS:
			return
		var new_speaker := Speaker.new()
		new_speaker.player = AudioStreamPlayer.new()
		var stream := AudioStreamGenerator.new()
		stream.mix_rate = AudioOpusDecoder.SAMPLE_RATE
		stream.buffer_length = 0.12
		new_speaker.player.stream = stream
		add_child(new_speaker.player)
		new_speaker.player.play()
		new_speaker.playback = new_speaker.player.get_stream_playback()
		new_speaker.expected = packet_sequence
		new_speaker.deadline = Time.get_ticks_usec() + JITTER_USEC
		speakers[peer_id] = new_speaker
	var speaker: Speaker = speakers[peer_id]
	if packet_sequence < speaker.expected or packet_sequence >= speaker.expected + MAX_QUEUED_PACKETS:
		return
	speaker.packets[packet_sequence] = packet
	speaker.last_received = Time.get_ticks_usec()


func _remove_speaker(peer_id: int) -> void:
	if speakers.has(peer_id):
		var speaker: Speaker = speakers[peer_id]
		speaker.player.stop()
		speaker.playback = null
		speaker.player.queue_free()
		speakers.erase(peer_id)


func _server_disconnected() -> void:
	for peer_id in speakers.keys():
		_remove_speaker(peer_id)
	_set_status("Server disconnected.")


func _exit_tree() -> void:
	for peer_id in speakers.keys():
		_remove_speaker(peer_id)
	if is_instance_valid(microphone):
		microphone.stop()
	var bus := AudioServer.get_bus_index(capture_bus_name)
	if bus > 0:
		AudioServer.remove_bus(bus)
