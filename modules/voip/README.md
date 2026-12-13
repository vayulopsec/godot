# Opus and RNNoise voice chat

This optional engine module exposes the same three classes to GDScript, C#,
C++ engine modules, and C++ GDExtensions:

- `AudioOpusEncoder`: mono Opus at 48 kHz, with RNNoise enabled by default.
- `AudioOpusDecoder`: decoding, packet loss concealment (PLC), and in-band FEC.
- `AudioRNNoise`: standalone noise suppression and speech probability.

Opus 1.5.2, RNNoise 0.2, and RNNoise's default model are included in `thirdparty/`.
They are linked into editor and export template builds; no additional DLLs or
model downloads are required. The portable floating-point implementations work
without architecture-specific assembly. The module is enabled by default;
disable it with `module_voip_enabled=no` to omit the libraries and model.

## Build

Build the editor and the export templates with the same module enabled:

```sh
python -m pip install scons zstandard
python -m SCons platform=windows target=editor module_voip_enabled=yes
python -m SCons platform=windows target=template_debug module_voip_enabled=yes
python -m SCons platform=windows target=template_release module_voip_enabled=yes
```

On Windows, `accesskit=no d3d12=no` can be added if the optional AccessKit and
Direct3D 12 SDKs are not installed. The module also participates in the normal
SCons builds for other Godot platforms.

For the module's unit tests, compile with `tests=yes` and run the resulting
executable with `--headless --test --test-case="[VoIP]*"`. Tests cover codec
round trips, supported packet durations, invalid network data, PLC/FEC,
RNNoise state reset, nonfinite samples, and the integrated denoising pipeline.

## Language bindings

All methods, properties, and constants are registered in Godot's `ClassDB`.
The audio implementation and Opus packet format are shared across languages.

| Language / integration | Audio input and output | Opus packets | Requirement |
| --- | --- | --- | --- |
| GDScript | `PackedVector2Array` | `PackedByteArray` | Custom editor and templates with `voip` enabled |
| C# | `Godot.Vector2[]` or generated span overloads | `byte[]` | Custom .NET editor, templates, and matching generated GodotSharp packages |
| C++ engine module | `PackedVector2Array` | `PackedByteArray` | Include the module headers in the same engine build |
| C++ GDExtension | `godot::PackedVector2Array` | `godot::PackedByteArray` | Generate godot-cpp against this engine's `extension_api.json` |

GDScript uses `AudioOpusEncoder.new()` and `encoder.encode(frames)`.
C# uses the typed generated API without `Call()` or P/Invoke:

```csharp
using var encoder = new Godot.AudioOpusEncoder();
using var decoder = new Godot.AudioOpusDecoder();
encoder.Bitrate = 24000;
byte[] packet = encoder.Encode(frames); // frames: Godot.Vector2[960]
Godot.Vector2[] decoded = decoder.Decode(packet);
```

C# class names remain `AudioOpusEncoder`, `AudioOpusDecoder`, and `AudioRNNoise`.
Properties use PascalCase: `FrameSize`, `Bitrate`, `DenoiseEnabled`,
`FecEnabled`, `DtxEnabled`, `PacketLossPercent`, and `Complexity`.
The methods include `DecodeMissing()`, `DecodeFec(packet)`, `Reset()`,
`GetVoiceProbability()`, and static `AudioOpusDecoder.GetPacketFrameCount(packet)`.

Build a .NET editor, then regenerate its managed API and packages. This source
checkout targets .NET 10; install the corresponding SDK, not only the runtime.
From the engine root:

```sh
python -m SCons platform=windows target=editor module_voip_enabled=yes module_mono_enabled=yes accesskit=no d3d12=no
python modules/voip/build_bindings.py --godot bin/godot.windows.editor.x86_64.mono.console.exe --csharp
```

`build_bindings.py` uses Godot's standard glue generator and assembly builder,
then builds the C# example against the local packages in
`bin/GodotSharp/Tools/nupkgs`. Use `--dotnet=/path/to/dotnet` to select an SDK.
It also updates the example's standard `Project Sdk` attribute to the package
version generated from this checkout, so the editor can open it without migration.
In your own C# project, reference these generated packages and the matching
`Godot.NET.Sdk` version. Stock GodotSharp packages do not contain custom module
classes. The C# example has a project-local `NuGet.Config` for the custom feed;
it does not change the user's global NuGet sources.

Build .NET export templates with both `module_voip_enabled=yes` and
`module_mono_enabled=yes`. C# export availability follows Godot's .NET platform
support; adding an audio module does not provide C# support on platforms where
Godot itself does not support it.

For an engine C++ module, include `modules/voip/audio_opus_encoder.h`,
`modules/voip/audio_opus_decoder.h`, and `modules/voip/audio_rnnoise.h`, then use
`Ref<AudioOpusEncoder>` / `Ref<AudioOpusDecoder>` as in `tests/test_voip.h`.
An external GDExtension includes the generated godot-cpp headers instead:

```cpp
#include <godot_cpp/classes/audio_opus_encoder.hpp>
#include <godot_cpp/classes/audio_opus_decoder.hpp>

godot::Ref<godot::AudioOpusEncoder> encoder;
encoder.instantiate();
godot::PackedByteArray packet = encoder->encode(frames);
```

Generate the custom extension API and build the C++ example:

```sh
python modules/voip/build_bindings.py --godot bin/godot.windows.editor.x86_64.mono.console.exe --godot-cpp /path/to/godot-cpp
```

For another GDExtension, pass
`custom_api_file=/path/to/godot/modules/voip/.bindings/extension_api.json` to
its godot-cpp SCons build. Use godot-cpp compatible with the engine version.
Do not include the engine's internal headers in a GDExtension.

`examples/gdscript`, `examples/csharp`, and `examples/cpp/project` are runnable
binding checks. They test typed construction, properties, constants, arrays,
RNNoise, Opus, FEC/PLC, and default arguments. Each accepts `--input=FILE` and
`--output=FILE` after `--` to exchange a raw 20 ms packet between languages.
Import each project with the compiled editor before running it:

```sh
godot --headless --editor --path modules/voip/examples/gdscript --import
godot --headless --path modules/voip/examples/gdscript -- --output=packet.opus
godot --headless --path modules/voip/examples/csharp -- --input=packet.opus
godot --headless --path modules/voip/examples/cpp/project -- --input=packet.opus
```

Use an absolute packet path when exchanging files between projects. After
building the C# and C++ examples, run the complete language check with:

```sh
python modules/voip/verify_bindings.py --godot bin/godot.windows.editor.x86_64.mono.console.exe
```

It checks each API and all six producer/consumer combinations between
GDScript, C#, and C++ GDExtension. `--dotnet=/path/to/dotnet` selects a local SDK.

The Opus/RNNoise module is portable, but actual microphone access and platform
exports require the usual Godot platform SDKs and permissions. Windows x86_64
is the local verification platform.

Verified on Windows x86_64:

- All six native C++ test cases passed (66,348 assertions).
- GDScript, C#, and C++ GDExtension binding checks passed, including generated
  C# span overloads and all six cross-language Opus packet exchanges.
- The ENet loopback check relayed 21 packets and advanced playback over
  deliberate FEC/PLC gaps.

## Audio format and usage

Set these project settings **before starting the application**:

```ini
[audio]
driver/enable_input=true
driver/mix_rate=48000
driver/mix_rate.web=48000
```

`AudioEffectCapture` receives audio at the engine's output mix rate. The
microphone stream already resamples hardware input to that rate. The new API
expects 48 kHz and does not perform a second resampling step. Verify
`AudioServer.get_mix_rate() == AudioOpusEncoder.SAMPLE_RATE` at runtime.

Route an `AudioStreamMicrophone` player to a dedicated bus. Add
`AudioEffectCapture` to the bus and mute its output to prevent local monitoring.
Read exactly `encoder.frame_size` frames per packet:

```gdscript
var encoder := AudioOpusEncoder.new()
var decoder := AudioOpusDecoder.new() # One decoder per remote speaker.

# AudioEffectCapture outputs PackedVector2Array with normalized stereo PCM.
if capture.can_get_buffer(encoder.frame_size):
    var packet := encoder.encode(capture.get_buffer(encoder.frame_size))
    # Send packet, a sequence number, and its audio duration over your transport.

# At the receiver, with packets in audio sequence:
var pcm := decoder.decode(packet)
if playback.can_push_buffer(pcm.size()):
    playback.push_buffer(pcm)
```

Use `AudioStreamGenerator` with `mix_rate_mode = MIX_RATE_CUSTOM` and
`mix_rate = 48000`. Opus audio is mono and duplicated into the two components
of each returned `Vector2`, so decoded audio can also feed a positional
`AudioStreamPlayer3D` through an `AudioStreamGenerator`.

Defaults are 20 ms / 960 frames, 24 kbit/s VBR, complexity 5, FEC enabled, an
expected packet loss of 10%, and DTX disabled. Frame sizes 480, 960, 1920,
and 2880 select 10, 20, 40, and 60 ms packets. RNNoise processes each packet
in 10 ms blocks and adds approximately 20 ms of algorithmic delay.

For standalone denoising, call `AudioRNNoise.process()` on a nonempty multiple
of 480 frames. When feeding that output into the encoder, set
`encoder.denoise_enabled = false`. `get_voice_probability()` returns the
speech probability of the last processed 10 ms block. Keep a separate state
for each audio stream and use an instance from only one thread at a time.

## Network playback

Packets are raw Opus, without Ogg, transport headers, or peer identifiers.
Use a separate unreliable channel for voice and keep a small jitter buffer
per speaker. Validate packet size and duration before queuing network data;
`AudioOpusDecoder.get_packet_frame_count()` returns zero for invalid framing.

At a missing packet's playback deadline:

- If the following packet is available, call `decode_fec(next_packet, frame_size)`
  to recover the missing audio. Decode the same packet with `decode()` at its
  own deadline. FEC falls back to PLC when no recovery data is available.
- Otherwise call `decode_missing(frame_size)` and continue advancing the
  audio timeline. Drop packets that arrive after their playback deadline.

Keep sequence numbers advancing for every encoded packet, including DTX
packets. FEC is selected by Opus according to the voice mode, bitrate, frame
duration, and expected loss; enabling it does not guarantee recovery data in
every packet. Never interleave different speakers through one decoder.

Microphone permissions, echo cancellation, automatic gain control, transport
encryption, and bandwidth policy belong to the application or platform.
RNNoise suppresses noise; it does not cancel sound from local speakers.

## Runnable example

`demo/` is a small ENet voice chat project with server relay, a bounded
60 ms jitter buffer, one decoder and player per speaker, PLC/FEC, a muted
capture bus, and a microphone transmit switch. Use headphones.

Run a host and clients using your compiled Godot executable:

```sh
godot --path modules/voip/demo -- --host
godot --path modules/voip/demo -- --connect=127.0.0.1
```

The example uses UDP port 7000 and channel 1 for voice. The node must have
the same path on all peers. `--headless` can be added for a console session.
The host also captures its microphone unless started with `--server`, which
runs only the relay. The demo is a starting point: it uses a fixed 20 ms
packet duration and does not implement authentication or adaptive jitter.

When running directly with an export template, compile it with
`disable_path_overrides=no` to load the example project from disk. Normal
exported games use their packaged project data and do not need this option.
Import the example once with the compiled editor before using a template
directly, so Godot creates its generated project and script caches:

```sh
godot-editor --headless --editor --path modules/voip/demo --import
```

The example also includes a microphone-free loopback check. It starts an ENet
relay and two clients on localhost, sends synthetic Opus audio with deliberate
packet losses, and checks relay delivery and jitter-buffer advancement:

```sh
godot --headless --audio-driver Dummy --path modules/voip/demo --script res://test_loopback.gd
```
