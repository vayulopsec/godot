using System;
using Godot;

public partial class VoipBindings : Node
{
    private int _failures;

    public override void _Ready()
    {
        try
        {
            RunChecks();
        }
        catch (Exception exception)
        {
            _failures++;
            GD.PushError(exception.ToString());
        }

        if (_failures == 0)
        {
            GD.Print("VoIP C# bindings passed.");
        }
        GetTree().Quit(_failures == 0 ? 0 : 1);
    }

    private void RunChecks()
    {
        using var encoder = new AudioOpusEncoder();
        using var decoder = new AudioOpusDecoder();
        using var denoiser = new AudioRNNoise();
        Check(AudioOpusEncoder.SampleRate == 48000, "Encoder sample-rate constant");
        Check(AudioOpusDecoder.SampleRate == 48000, "Decoder sample-rate constant");
        Check(AudioRNNoise.FrameSize == 480, "RNNoise frame-size constant");

        encoder.Bitrate = 32000;
        encoder.Complexity = 6;
        encoder.PacketLossPercent = 15;
        encoder.FecEnabled = true;
        encoder.DtxEnabled = false;
        encoder.DenoiseEnabled = false;
        encoder.FrameSize = 960;
        Check(encoder.Bitrate == 32000 && encoder.Complexity == 6, "Integer properties");
        Check(encoder.PacketLossPercent == 15 && encoder.FecEnabled, "FEC properties");
        Check(!encoder.DtxEnabled && !encoder.DenoiseEnabled, "Boolean properties");

        var frames = new Vector2[encoder.FrameSize];
        for (int i = 0; i < frames.Length; i++)
        {
            float sample = 0.25f * Mathf.Sin(Mathf.Tau * 440.0f * i / 48000.0f);
            frames[i] = new Vector2(sample, sample);
        }
        CheckAudio(denoiser.Process(frames), 960);
        Check(denoiser.GetVoiceProbability() >= 0.0f && denoiser.GetVoiceProbability() <= 1.0f,
            "Speech probability");
        denoiser.Reset();
        Check(denoiser.GetVoiceProbability() == 0.0f, "RNNoise reset");

        byte[] packet = encoder.Encode(frames);
        Check(packet.Length > 0 && packet.Length <= AudioOpusEncoder.MaxPacketSize, "Byte-array return");
        Check(AudioOpusDecoder.GetPacketFrameCount(packet) == 960, "Static method");
        CheckAudio(decoder.Decode(packet), 960);
        byte[] nextPacket = encoder.Encode(frames);
        CheckAudio(decoder.DecodeFec(nextPacket), 960);
        CheckAudio(decoder.Decode(nextPacket), 960);
        CheckAudio(decoder.DecodeMissing(), 960);
        CheckAudio(denoiser.Process(frames.AsSpan()), 960);
        byte[] spanPacket = encoder.Encode(frames.AsSpan());
        Check(AudioOpusDecoder.GetPacketFrameCount(spanPacket.AsSpan()) == 960, "Span static method");
        CheckAudio(decoder.DecodeFec(spanPacket.AsSpan(), 960), 960);
        CheckAudio(decoder.Decode(spanPacket.AsSpan()), 960);
        decoder.Reset();
        encoder.Reset();
        encoder.DenoiseEnabled = true;
        Check(encoder.Encode(frames).Length > 0, "Integrated RNNoise");

        foreach (string argument in OS.GetCmdlineUserArgs())
        {
            if (argument.StartsWith("--input=", StringComparison.Ordinal))
            {
                byte[] incoming = FileAccess.GetFileAsBytes(argument[8..]);
                decoder.Reset();
                CheckAudio(decoder.Decode(incoming), 960);
            }
            else if (argument.StartsWith("--output=", StringComparison.Ordinal))
            {
                using var file = FileAccess.Open(argument[9..], FileAccess.ModeFlags.Write);
                Check(file is not null, "Packet output file");
                file?.StoreBuffer(packet);
            }
        }
    }

    private void CheckAudio(Vector2[] frames, int expected)
    {
        Check(frames.Length == expected, "Vector-array length");
        foreach (Vector2 frame in frames)
        {
            if (!frame.IsFinite() || frame.X != frame.Y)
            {
                Check(false, "Finite mono PCM samples");
                break;
            }
        }
    }

    private void Check(bool condition, string message)
    {
        if (!condition)
        {
            _failures++;
            GD.PushError(message);
        }
    }
}
