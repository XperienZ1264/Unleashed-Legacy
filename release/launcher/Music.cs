// The installer's music (kit\music.wav, which release/make_music.c composes), round and round
// while its window is open. Without the file, or without anywhere to hear it, there is silence.
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

sealed class Music
{
    const int Pieces = 4, Frames = 1600;  // 50 ms each.
    const float Loud = 0.5f;  // It keeps the player company: it isn't the show.
    readonly string path;
    volatile bool ends;
    Thread thread;
    public volatile bool Off;

    public Music(string file) { path = file; }
    public void Start()
    {
        if (thread != null || !File.Exists(path)) return;
        thread = new Thread(delegate() { try { Run(); } catch (Exception) { } }) { IsBackground = true, Priority = ThreadPriority.AboveNormal };
        thread.Start();
    }
    // Lets it fade away.
    public void Stop() { ends = true; if (thread != null) thread.Join(1500); }

    void Run()
    {
        byte[] file = File.ReadAllBytes(path);
        const int head = 44;
        int rate = BitConverter.ToInt32(file, 24), frames = (file.Length - head) / 4, at = 0;
        var format = new Format { Kind = 1, Sides = 2, Rate = (uint)rate, Second = (uint)rate * 4, Frame = 4, Bits = 16 };
        using (var free = new AutoResetEvent(false))
        {
            IntPtr player;
            if (waveOutOpen(out player, 0xffffffff, ref format, free.SafeWaitHandle.DangerousGetHandle(), IntPtr.Zero, 0x50000) != 0) return;
            int size = Marshal.SizeOf(typeof(Header)), flags = (int)Marshal.OffsetOf(typeof(Header), "Flags");
            var data = new IntPtr[Pieces];
            var heads = new IntPtr[Pieces];
            for (int i = 0; i < Pieces; i++)
            {
                data[i] = Marshal.AllocHGlobal(Frames * 4);
                heads[i] = Marshal.AllocHGlobal(size);
                Marshal.StructureToPtr(new Header { Data = data[i], Length = Frames * 4 }, heads[i], false);
                waveOutPrepareHeader(player, heads[i], size);
            }
            var piece = new short[Frames * 2];
            var given = new bool[Pieces];
            float loud = 0;
            bool failed = false;
            while (!failed && !(ends && loud <= 0))
            {
                for (int i = 0; i < Pieces && !failed; i++)
                {
                    if (given[i] && (Marshal.ReadInt32(heads[i], flags) & 1) == 0) continue;  // Still waiting to be heard.
                    for (int f = 0; f < Frames; f++)
                    {
                        float to = ends || Off ? 0 : Loud, step = Loud / rate * (ends ? 3 : to > loud ? 0.8f : 4);
                        loud = to > loud ? Math.Min(to, loud + step) : Math.Max(to, loud - step);
                        for (int s = 0; s < 2; s++) piece[f * 2 + s] = (short)(BitConverter.ToInt16(file, head + at * 4 + s * 2) * loud);
                        if (loud > 0 || !Off) at = (at + 1) % frames;  // Silenced, it waits where it was.
                    }
                    Marshal.Copy(piece, 0, data[i], piece.Length);
                    failed = waveOutWrite(player, heads[i], size) != 0;  // The headphones were pulled out, for one.
                    given[i] = true;
                }
                free.WaitOne(200);
            }
            if (!failed) Thread.Sleep(Pieces * 50);
            waveOutReset(player);
            for (int i = 0; i < Pieces; i++) { waveOutUnprepareHeader(player, heads[i], size); Marshal.FreeHGlobal(heads[i]); Marshal.FreeHGlobal(data[i]); }
            waveOutClose(player);
        }
    }

    [StructLayout(LayoutKind.Sequential, Pack = 2)] struct Format { public ushort Kind, Sides; public uint Rate, Second; public ushort Frame, Bits, More; }
    [StructLayout(LayoutKind.Sequential)] struct Header { public IntPtr Data; public uint Length, Recorded; public IntPtr User; public uint Flags, Loops; public IntPtr Next, Kept; }
    [DllImport("winmm.dll")] static extern int waveOutOpen(out IntPtr player, uint device, ref Format format, IntPtr called, IntPtr with, uint how);
    [DllImport("winmm.dll")] static extern int waveOutPrepareHeader(IntPtr player, IntPtr header, int size);
    [DllImport("winmm.dll")] static extern int waveOutUnprepareHeader(IntPtr player, IntPtr header, int size);
    [DllImport("winmm.dll")] static extern int waveOutWrite(IntPtr player, IntPtr header, int size);
    [DllImport("winmm.dll")] static extern int waveOutReset(IntPtr player);
    [DllImport("winmm.dll")] static extern int waveOutClose(IntPtr player);
}
