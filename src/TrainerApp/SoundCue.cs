using System.IO;
using System.Media;

namespace TrainerApp;

// Short non-blocking two-tone chimes synthesized once in memory (no audio files, respects the app's Windows mixer volume).
internal static class SoundCue
{
    static readonly byte[] OnWav = BuildWav(587.33, 783.99, 0.13);  // D5 -> G5
    static readonly byte[] OffWav = BuildWav(659.25, 493.88, 0.11); // E5 -> B4

    public static void Play(bool on)
    {
        try
        {
            using var ms = new MemoryStream(on ? OnWav : OffWav, writable: false);
            using var player = new SoundPlayer(ms);
            player.Play();
        }
        catch { }
    }

    internal static byte[] BuildWav(double f1, double f2, double amp)
    {
        const int rate = 22050;
        const int samples = rate * 56 / 1000; // 56 ms total (28 ms per note)
        int half = samples / 2;
        int fade = rate * 5 / 1000;
        using var ms = new MemoryStream(44 + samples * 2);
        using var bw = new BinaryWriter(ms);
        bw.Write("RIFF"u8);
        bw.Write(36 + samples * 2);
        bw.Write("WAVEfmt "u8);
        bw.Write(16);
        bw.Write((short)1); // PCM
        bw.Write((short)1); // mono
        bw.Write(rate);
        bw.Write(rate * 2);
        bw.Write((short)2);
        bw.Write((short)16);
        bw.Write("data"u8);
        bw.Write(samples * 2);
        double phase = 0;
        for (int i = 0; i < samples; i++)
        {
            double freq = i < half ? f1 : f2;
            phase += 2 * Math.PI * freq / rate;
            double env = i < fade ? (double)i / fade : i > samples - fade ? (double)(samples - i) / fade : 1.0;
            short pcm = (short)Math.Clamp(Math.Sin(phase) * amp * env * short.MaxValue, short.MinValue, short.MaxValue);
            bw.Write(pcm);
        }
        return ms.ToArray();
    }
}
