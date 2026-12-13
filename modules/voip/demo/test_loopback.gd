extends SceneTree
## Synthetic audio only: checks the demo's RPC relay and jitter buffer locally.

class TestVoice:
	extends "res://voice_chat.gd"

	var received := 0
	var decoded_until := 0

	func _ready() -> void:
		pass # The test supplies separate multiplayer APIs and does not open a microphone.

	func _queue_packet(peer_id: int, packet_sequence: int, packet: PackedByteArray) -> void:
		received += 1
		super._queue_packet(peer_id, packet_sequence, packet)

	func _process(delta: float) -> void:
		super._process(delta)
		for speaker in speakers.values():
			decoded_until = maxi(decoded_until, speaker.expected)

var server: TestVoice
var sender: TestVoice
var listener: TestVoice
var encoder := AudioOpusEncoder.new()
var start_time := 0
var connected_time := 0
var sent := 0
var started := false
var failures := 0


func _initialize() -> void:
	call_deferred("_start")


func _start() -> void:
	encoder.denoise_enabled = false
	server = _make_branch("Server")
	sender = _make_branch("Sender")
	listener = _make_branch("Listener")
	server.relay_only = true
	var server_peer := ENetMultiplayerPeer.new()
	server_peer.set_bind_ip("127.0.0.1")
	if server_peer.create_server(17001, 2, 2) != OK:
		push_error("Could not bind the loopback test server to port 17001.")
		quit(1)
		return
	server.multiplayer.multiplayer_peer = server_peer
	for voice in [sender, listener]:
		var peer := ENetMultiplayerPeer.new()
		if peer.create_client("127.0.0.1", 17001, 2) != OK:
			push_error("Could not create a loopback test client.")
			quit(1)
			return
		voice.multiplayer.multiplayer_peer = peer
	start_time = Time.get_ticks_usec()
	started = true


func _make_branch(branch_name: String) -> TestVoice:
	var branch := Node.new()
	branch.name = branch_name
	root.add_child(branch)
	var api := SceneMultiplayer.new()
	set_multiplayer(api, branch.get_path())
	var voice := TestVoice.new()
	voice.name = "VoiceChat"
	branch.add_child(voice)
	return voice


func _process(_delta: float) -> bool:
	if not started:
		return false
	var now := Time.get_ticks_usec()
	if connected_time == 0:
		if server.multiplayer.get_peers().size() == 2 and sender.multiplayer.get_peers().size() == 2 and listener.multiplayer.get_peers().size() == 2:
			connected_time = now
		elif now - start_time > 5000000:
			push_error("Loopback clients did not connect.")
			quit(1)
		return false
	if sent < 24 and now - connected_time >= sent * 20000:
		var frames := PackedVector2Array()
		frames.resize(960)
		for i in frames.size():
			var sample := 0.25 * sin(TAU * 440.0 * (sent * 960 + i) / 48000.0)
			frames[i] = Vector2(sample, sample)
		var packet := encoder.encode(frames)
		_check(not packet.is_empty(), "Synthetic Opus encoding failed.")
		# Leave one gap for FEC and two consecutive gaps for PLC.
		if sent != 4 and sent != 10 and sent != 11:
			sender._submit_voice.rpc_id(1, sent, packet)
		sent += 1
	if sent == 24 and now - connected_time > 700000:
		_check(server.received == 21, "The relay did not receive every transmitted packet.")
		_check(listener.received == 21, "The listener did not receive the relayed packets.")
		_check(sender.received == 0, "The relay sent the speaker's audio back to itself.")
		_check(listener.decoded_until >= 24, "The jitter buffer did not advance over packet loss.")
		_check(listener.speakers.size() <= 1, "Unexpected remote speaker state.")
		if failures == 0:
			print("VoIP loopback passed: 21 Opus packets relayed, FEC/PLC gaps played.")
		_finish()
	return false


func _finish() -> void:
	started = false
	for voice in [server, sender, listener]:
		voice.set_process(false)
		for peer_id in voice.speakers.keys():
			voice._remove_speaker(peer_id)
		voice.multiplayer.multiplayer_peer.close()
	# AudioStreamPlayer stops asynchronously; let the mixer release its references.
	await create_timer(0.1).timeout
	quit(0 if failures == 0 else 1)


func _check(condition: bool, message: String) -> void:
	if not condition:
		failures += 1
		push_error(message)
