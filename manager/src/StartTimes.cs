using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 1.8 (the user: "if you find opportunities to boost mod library startup times then please do"): when the window and the library
    // stood, counted from the start of the program, as two lines in Data\log.txt; and what the first scan spent its time on.
    internal static class StartTimes
    {
        private static readonly object Gate = new object();
        private static readonly List<string> Marks = new List<string>(), Parts = new List<string>();
        private static bool done = Program.Headless;
        internal static void Mark(string what)
        {
            if (done) return;
            double ms; try { using (Process me = Process.GetCurrentProcess()) ms = (DateTime.Now - me.StartTime).TotalMilliseconds; } catch (Exception ex) { if (ex is OutOfMemoryException) throw; done = true; return; }
            lock (Gate) Marks.Add(what + " " + ms.ToString("0"));
        }
        internal static T Part<T>(string what, Func<T> read)
        {
            if (done) return read();
            var clock = Stopwatch.StartNew(); try { return read(); } finally { lock (Gate) Parts.Add(what + " " + clock.ElapsedMilliseconds); }
        }
        internal static void Finish(string last)
        {
            if (done) return;
            Mark(last); if (done) return; done = true;
            lock (Gate) { Program.LogLine("Start (ms): " + String.Join(", ", Marks)); if (Parts.Count > 0) Program.LogLine("Start, read (ms): " + String.Join(", ", Parts)); }
        }
    }
}
