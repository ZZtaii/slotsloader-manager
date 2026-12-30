using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

namespace SlotsInstaller
{
    // 30 Dec 2026: plays one song of a mod (WwiseAudio.cs) on a thread of its own: reads the file, then decodes and plays it a
    // fifth of a second at a time, so a long song starts as soon as its file is read and nothing is written to disk.
    internal interface ISongOutput : IDisposable
    {
        void Write(short[] stereo, int frames, WaitHandle stop);   // returns when there is room for the next part
        void Finish(WaitHandle stop);                              // returns when all of it was heard
    }
    internal sealed class SongPlayer
    {
        internal const double Volume = 0.6;
#if CHECKS
        internal static Func<int, ISongOutput> NewOutput = rate => new SilentSong();   // the checks never make a sound
#else
        private static readonly Func<int, ISongOutput> NewOutput = rate => new WaveOut(rate);
#endif
        private readonly CancellationTokenSource stop = new CancellationTokenSource();
        private readonly Thread thread;
        private volatile bool reading = true;

        // `ended` runs on the player's thread when the song is over (null) or can't be played, not after Stop.
        internal SongPlayer(Func<byte[]> read, Action<Exception> ended)
        {
            thread = new Thread(delegate()
            {
                Exception error = null;
                try { Play(read); } catch (OperationCanceledException) { } catch (Exception ex) { error = ex; }
                reading = false;
                if (!stop.IsCancellationRequested) ended(error);
            }) { IsBackground = true, Name = "Song" };
            thread.Start();
        }
        // The archive is free again when this returns: an install, a rename or a delete may come next.
        internal void Stop() { stop.Cancel(); if (reading) thread.Join(2000); }

        private void Play(Func<byte[]> read)
        {
            WaitHandle stopped = stop.Token.WaitHandle; byte[] file;
            using (OperationContext.Begin(stop.Token, null)) file = read();
            reading = false;
            stop.Token.ThrowIfCancellationRequested();
            WwiseAudio song = WwiseAudio.Open(file);
            using (ISongOutput output = NewOutput(song.Rate))
            {
                var part = new short[song.Rate / 5 * 2];
                for (int n; !stop.IsCancellationRequested && (n = song.Read(part)) > 0; )
                {
                    for (int i = 0; i < n * 2; i++) part[i] = (short)(part[i] * Volume);
                    output.Write(part, n, stopped);
                }
                if (!stop.IsCancellationRequested) output.Finish(stopped);
            }
        }
    }

    // The Windows wave output (winmm; Wine has it too): 16-bit stereo, four parts ahead.
    internal sealed class WaveOut : ISongOutput
    {
        [StructLayout(LayoutKind.Sequential, Pack = 1)] private struct Format { internal short Tag, Channels; internal int Rate, Bytes; internal short Block, Bits, Extra; }
        [StructLayout(LayoutKind.Sequential)] private struct Header { internal IntPtr Data; internal int Length, Recorded; internal IntPtr User; internal int Flags, Loops; internal IntPtr Next, Reserved; }
        [DllImport("winmm.dll")] private static extern int waveOutOpen(out IntPtr device, int id, ref Format format, IntPtr callback, IntPtr instance, int flags);
        [DllImport("winmm.dll")] private static extern int waveOutPrepareHeader(IntPtr device, IntPtr header, int size);
        [DllImport("winmm.dll")] private static extern int waveOutUnprepareHeader(IntPtr device, IntPtr header, int size);
        [DllImport("winmm.dll")] private static extern int waveOutWrite(IntPtr device, IntPtr header, int size);
        [DllImport("winmm.dll")] private static extern int waveOutReset(IntPtr device);
        [DllImport("winmm.dll")] private static extern int waveOutClose(IntPtr device);
        private const int Mapper = -1, CallbackEvent = 0x50000, Done = 1, Parts = 4;
        private static readonly int HeaderSize = Marshal.SizeOf(typeof(Header)), FlagsAt = (int)Marshal.OffsetOf(typeof(Header), "Flags");
        private readonly AutoResetEvent played = new AutoResetEvent(false);
        private readonly IntPtr[] headers = new IntPtr[Parts], data = new IntPtr[Parts];
        private readonly bool[] queued = new bool[Parts];
        private readonly int partBytes; private IntPtr device; private int next;

        internal WaveOut(int rate)
        {
            var format = new Format { Tag = 1, Channels = 2, Rate = rate, Bytes = rate * 4, Block = 4, Bits = 16 };
            Check(waveOutOpen(out device, Mapper, ref format, played.SafeWaitHandle.DangerousGetHandle(), IntPtr.Zero, CallbackEvent));
            partBytes = rate / 5 * 4;
            for (int i = 0; i < Parts; i++) { headers[i] = Marshal.AllocHGlobal(HeaderSize); data[i] = Marshal.AllocHGlobal(partBytes); }
        }
        private static void Check(int result) { if (result != 0) throw new IOException("Windows can't play sound (" + result + ")."); }
        // Waits until the part is free; false when stopped first.
        private bool Free(int i, WaitHandle stop)
        {
            while (queued[i] && (Marshal.ReadInt32(headers[i], FlagsAt) & Done) == 0) if (WaitHandle.WaitAny(new[] { stop, played }, 1000) == 0) return false;
            if (queued[i]) { waveOutUnprepareHeader(device, headers[i], HeaderSize); queued[i] = false; }
            return true;
        }
        public void Write(short[] stereo, int frames, WaitHandle stop)
        {
            int i = next, bytes = Math.Min(frames * 4, partBytes);
            if (!Free(i, stop)) return;
            Marshal.Copy(stereo, 0, data[i], bytes / 2);
            Marshal.StructureToPtr(new Header { Data = data[i], Length = bytes }, headers[i], false);
            Check(waveOutPrepareHeader(device, headers[i], HeaderSize)); queued[i] = true;
            Check(waveOutWrite(device, headers[i], HeaderSize));
            next = (i + 1) % Parts;
        }
        public void Finish(WaitHandle stop) { for (int k = 0; k < Parts; k++) if (!Free((next + k) % Parts, stop)) return; }
        public void Dispose()
        {
            if (device == IntPtr.Zero) return;
            waveOutReset(device);   // gives every part back at once
            for (int i = 0; i < Parts; i++) if (queued[i]) waveOutUnprepareHeader(device, headers[i], HeaderSize);
            waveOutClose(device); device = IntPtr.Zero;
            for (int i = 0; i < Parts; i++) { Marshal.FreeHGlobal(headers[i]); Marshal.FreeHGlobal(data[i]); }
            played.Dispose();
        }
    }
#if CHECKS
    // The checks' output: takes the song as fast as it comes, or holds it until it is stopped.
    internal sealed class SilentSong : ISongOutput
    {
        internal static long Frames; internal static int Peak; internal static volatile bool Hold;
        public void Write(short[] stereo, int frames, WaitHandle stop) { for (int i = 0; i < frames * 2; i++) Peak = Math.Max(Peak, Math.Abs((int)stereo[i])); Interlocked.Add(ref Frames, frames); if (Hold) stop.WaitOne(); }
        public void Finish(WaitHandle stop) { }
        public void Dispose() { }
    }
#endif
}
