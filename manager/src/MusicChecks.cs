using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 30 Dec 2026: the songs of stage mods (WwiseAudio.cs, SongPlayer.cs, MainFormMusic.cs), on sounds made here. A checks
    // build has no sound output at all (SilentSong).
    internal static class MusicChecks
    {
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        internal static int Run(string output, bool real)
        {
            string root = Path.Combine(Path.GetFullPath(output), "music-" + Guid.NewGuid().ToString("N").Substring(0, 6)); Directory.CreateDirectory(root);
            GameProcesses.Probe = new FakeProcessProbe();
            int failures = 0, n = 0;
            var checks = real ? new Dictionary<string, Action<string>> { { "real songs against their references", Real } }
                : new Dictionary<string, Action<string>> { { "Wwise Vorbis", Vorbis }, { "PCM and ADPCM", Plain }, { "damaged and made-up data", Damaged }, { "which file is an option's song", Files }, { "an option that names a song of the game", InTheGame }, { "Play and Stop", Page } };
            foreach (var t in checks)
            {
                string folder = Path.Combine(root, "m" + n++); Directory.CreateDirectory(folder);
                try { t.Value(folder); Console.WriteLine("PASS " + t.Key); }
                catch (Exception ex) { failures++; Console.WriteLine("FAIL " + t.Key + ": " + ex); }
            }
            Console.WriteLine((n - failures) + " of " + n + " music checks passed.");
            return failures == 0 ? 0 : 1;
        }

        // ---- Sounds made here
        private sealed class BitWriter
        {
            private readonly List<byte> bytes = new List<byte>(); private int used;
            internal BitWriter Put(uint value, int count) { for (int i = 0; i < count; i++, used++) { if (used % 8 == 0) bytes.Add(0); if ((value >> i & 1) != 0) bytes[used / 8] |= (byte)(1 << used % 8); } return this; }
            internal byte[] Bytes { get { return bytes.ToArray(); } }
        }
        private static byte[] Join(params object[] parts)
        {
            var all = new List<byte>();
            foreach (object p in parts) all.AddRange(p is byte[] ? (byte[])p : p is string ? Encoding.ASCII.GetBytes((string)p) : p is ushort ? BitConverter.GetBytes((ushort)p) : p is uint ? BitConverter.GetBytes((uint)p) : new[] { (byte)p });
            return all.ToArray();
        }
        private static byte[] Wem(byte[] fmt, byte[] data) { return Join("RIFF", (uint)(4 + 8 + fmt.Length + 8 + data.Length), "WAVE", "fmt ", (uint)fmt.Length, fmt, "data", (uint)data.Length, data); }
        private static byte[] Fmt(int codec, int channels, int block, int bits) { return Join((ushort)codec, (ushort)channels, 48000u, (uint)(48000 * channels * 2), (ushort)block, (ushort)bits, (ushort)6, (ushort)0, 0x3102u); }

        // Stereo, blocks of 256 and 1024, one floor, a coupled residue, packets of made-up values, long enough never to end early: the decoder's every step.
        internal static byte[] VorbisWem(int packets)
        {
            var s = new BitWriter().Put(3, 8); foreach (uint book in new uint[] { 21, 300, 420, 21 }) s.Put(book, 10);
            s.Put(0, 6).Put(3, 5).Put(0, 4).Put(0, 4).Put(1, 4);                                           // one floor: three parts of classes 0, 0, 1
            s.Put(1, 3).Put(0, 2).Put(1, 8);                                                                // class 0: two values of book 0
            s.Put(0, 3).Put(1, 2).Put(0, 8).Put(4, 8).Put(0, 8);                                            // class 1: one value of book 3 or none, by book 0
            s.Put(1, 2).Put(7, 4); foreach (uint x in new uint[] { 10, 40, 90, 20, 100 }) s.Put(x, 7);
            s.Put(0, 6).Put(2, 2).Put(0, 24).Put(900, 24).Put(31, 24).Put(3, 6).Put(0, 8);                  // one residue of type 2, four classes
            foreach (uint cascade in new uint[] { 0, 1, 1, 3 }) s.Put(cascade, 3).Put(0, 1);
            foreach (uint book in new uint[] { 2, 1, 1, 2 }) s.Put(book, 8);
            s.Put(0, 6).Put(0, 1).Put(1, 1).Put(0, 8).Put(0, 1).Put(1, 1).Put(0, 2).Put(0, 8).Put(0, 8).Put(0, 8);   // one mapping, channel 1 coupled to 0
            s.Put(1, 6).Put(0, 1).Put(0, 8).Put(1, 1).Put(0, 8);                                            // a short and a long mode
            uint seed = 12345; Func<int, uint> next = bits => { seed = seed * 1664525 + 1013904223; return seed >> (32 - bits); };
            var audio = new List<byte>(); long frames = 0; int before = 0;
            for (int p = 0; p < packets; p++)
            {
                uint mode = next(2) == 0 ? 0u : 1u; var w = new BitWriter().Put(mode, 1);
                for (int c = 0; c < 2; c++)
                {
                    if (next(3) == 0) { w.Put(0, 1); continue; }
                    w.Put(1, 1).Put(66 + next(4), 7).Put(60 + next(4), 7).Put(next(8), 8); uint master = next(2); w.Put(master, 2); if ((master & 2) == 0) w.Put(next(2), 2);
                }
                for (int i = 0, n = mode == 0 ? 400 : 1200; i < n; i++) w.Put(next(8), 8);
                audio.AddRange(Join((ushort)w.Bytes.Length, w.Bytes));
                int size = mode == 0 ? 256 : 1024; if (before > 0) frames += (before + size) / 4; before = size;
            }
            byte[] setup = s.Bytes, head = Join((ushort)setup.Length, setup);
            byte[] fmt = Join((ushort)0xFFFF, (ushort)2, 48000u, 24000u, (ushort)0, (ushort)0, (ushort)0x30, (ushort)0, 0x3102u, (uint)frames, (uint)head.Length, (uint)(head.Length + audio.Count), 0u, 0u, (uint)head.Length, (ushort)300, (ushort)0, 0u, 0u, 0u, (byte)8, (byte)10);
            return Wem(fmt, Join(head, audio.ToArray()));
        }
        private static short Tone(int i, int channel) { return (short)(9000 * Math.Sin(i * (channel == 0 ? 0.05 : 0.031))); }
        private static byte[] PcmWem(int frames, int channels) { return Wem(Fmt(0xFFFE, channels, channels * 2, 16), Enumerable.Range(0, frames * channels).SelectMany(i => BitConverter.GetBytes(Tone(i / channels, i % channels))).ToArray()); }
        // As the loader writes it (stages/loader/music_wem.cpp): each nibble the nearest step, worked out as a decoder does.
        private static byte[] AdpcmWem(int blocks, int channels)
        {
            var steps = (int[])typeof(WwiseAudio).GetNestedType("Adpcm", BindingFlags.NonPublic).GetField("Steps", BindingFlags.NonPublic | BindingFlags.Static).GetValue(null);
            var data = new List<byte>(); var step = new int[channels]; int[] move = { -1, -1, -1, -1, 2, 4, 6, 8 };
            for (int b = 0; b < blocks; b++) for (int c = 0; c < channels; c++)
            {
                int value = Tone(b * 64, c); data.AddRange(BitConverter.GetBytes((short)value)); data.Add((byte)step[c]); data.Add(0); var packed = new byte[32];
                for (int i = 0; i < 63; i++)
                {
                    int s = steps[step[c]], want = Tone(b * 64 + i + 1, c), best = 0, bestValue = 0, least = Int32.MaxValue;
                    for (int code = 0; code < 16; code++) { int d = ((code & 7) * 2 + 1) * s >> 3, v = (code & 8) != 0 ? value - d : value + d; if (Math.Abs(v - want) < least) { least = Math.Abs(v - want); best = code; bestValue = v; } }
                    value = bestValue; step[c] = Math.Max(0, Math.Min(88, step[c] + move[best & 7])); packed[i / 2] |= (byte)(best << (i & 1) * 4);
                }
                data.AddRange(packed);
            }
            return Wem(Fmt(2, channels, channels * 0x24, 4), data.ToArray());
        }
        // The package a stage mod ships: the song under two ids after a short sound, padded to `least` bytes.
        internal static byte[] Package(byte[] wem, int least)
        {
            byte[] small = PcmWem(16, 1); uint first = 0x1C + 0x14 + 4 + 4 + 60 + 4, song = first + (uint)small.Length;
            byte[] table = Join(3u, 1u, 1u, (uint)small.Length, first, 0u, 2u, 1u, (uint)wem.Length, song, 0u, 3u, 1u, (uint)wem.Length, song, 0u);
            byte[] all = Join("AKPK", first - 8, 1u, 0x14u, 4u, (uint)table.Length, 4u, new byte[0x14], 0u, table, 0u, small, wem);
            return all.Length >= least ? all : Join(all, new byte[least - all.Length]);
        }
        private static byte[] Bank(byte[] wem) { return Join("BKHD", 8u, 140u, 1u, "DIDX", 12u, 7u, 0u, (uint)wem.Length, "DATA", (uint)wem.Length, wem); }

        private static short[] All(byte[] file, int part = 1000)
        {
            WwiseAudio song = WwiseAudio.Open(file); var all = new List<short>(); var buffer = new short[part * 2];
            for (int n; (n = song.Read(buffer)) > 0; ) { all.AddRange(buffer.Take(n * 2)); Require(all.Count < 40000000, "endless song"); }
            return all.ToArray();
        }

        private static void Vorbis(string root)
        {
            byte[] wem = VorbisWem(60); File.WriteAllBytes(Path.Combine(root, "made.wem"), wem);
            short[] all = All(wem); File.WriteAllBytes(Path.Combine(root, "made.raw"), all.SelectMany(BitConverter.GetBytes).ToArray());
            string at = String.Join(" ", Enumerable.Range(1, 12).Select(i => all[Math.Min(all.Length - 1, i * 3001)]));
            Require(all.Length / 2 == WwiseAudio.Open(wem).Frames && all.Length == Golden.Length, "length: " + all.Length);
            int[] want = Golden.Samples; Require(Enumerable.Range(1, 12).All(i => Math.Abs(all[i * 3001] - want[i - 1]) <= 1), "samples: " + at);
            // The same in parts of any size, from a package, from a bank; cut short it ends early
            Require(All(wem, 7).SequenceEqual(all) && All(Package(wem, 0)).SequenceEqual(all) && All(Bank(wem)).SequenceEqual(all), "in parts, a package or a bank");
        }
        // The same file decoded by vgmstream (libvorbis): its length and every 3001st sample.
        private static class Golden { internal const int Length = 50816; internal static readonly int[] Samples = { 0, -1757, -340, 0, 1000, -157, -208, -1595, -2850, 152, -1880, 404 }; }

        private static void Plain(string root)
        {
            foreach (int channels in new[] { 1, 2 })
            {
                byte[] pcm = PcmWem(3000, channels), adpcm = AdpcmWem(60, channels);
                File.WriteAllBytes(Path.Combine(root, "pcm" + channels + ".wem"), pcm); File.WriteAllBytes(Path.Combine(root, "adpcm" + channels + ".wem"), adpcm);
                short[] a = All(pcm), b = All(Package(adpcm, 0)); File.WriteAllBytes(Path.Combine(root, "adpcm" + channels + ".raw"), b.SelectMany(BitConverter.GetBytes).ToArray());
                Require(a.Length == 6000 && Enumerable.Range(0, 6000).All(i => a[i] == Tone(i / 2, channels == 1 ? 0 : i % 2)), "PCM, " + channels + " channels");
                Require(b.Length == 60 * 64 * 2 && Enumerable.Range(400, b.Length - 400).All(i => Math.Abs(b[i] - Tone(i / 2, channels == 1 ? 0 : i % 2)) < 400), "ADPCM, " + channels + " channels");
            }
        }

        private static void Damaged(string root)
        {
            var clock = Stopwatch.StartNew(); var random = new Random(5); int played = 0, refused = 0;
            foreach (byte[] good in new[] { VorbisWem(20), PcmWem(500, 2), AdpcmWem(20, 2), Package(VorbisWem(20), 0), Bank(PcmWem(500, 2)) })
                for (int i = 0; i < 500; i++)
                {
                    byte[] bad = (byte[])good.Clone(); int head = Math.Min(bad.Length, 400);
                    if (i % 5 == 0) Array.Resize(ref bad, random.Next(bad.Length));
                    else for (int k = 0; k <= i % 4; k++) bad[random.Next(i % 2 == 0 ? head : bad.Length)] = (byte)(i % 3 == 0 ? 255 : random.Next(256));
                    WwiseAudio.Playable(bad);
                    try { All(bad); played++; } catch (InvalidDataException) { refused++; }
                }
            Require(played > 100 && refused > 100, "played " + played + ", refused " + refused);
            Require(clock.Elapsed.TotalSeconds < 60, "slow: " + clock.Elapsed.TotalSeconds);
            byte[] opus = PcmWem(500, 2); opus[20] = 0x41; opus[21] = 0x30;
            Require(!WwiseAudio.Playable(opus) && !WwiseAudio.Playable(new byte[0]) && !WwiseAudio.Playable(new byte[100]) && !WwiseAudio.Playable(null), "another codec, or no sound");
            // Its first part is enough to tell; a bank with only the start of a streamed song has none
            byte[] whole = Package(PcmWem(60000, 2), 0); Require(WwiseAudio.Playable(whole.Take(WwiseAudio.StartBytes).ToArray()), "the start of a package");
            Require(!WwiseAudio.Playable(Bank(PcmWem(60000, 2).Take(20000).ToArray())), "the start of a song in a bank");
            foreach (byte[] song in new[] { PcmWem(60000, 2), VorbisWem(200) })
            {
                byte[] start = Bank(song).Take(WwiseAudio.StartBytes).ToArray(); Require(Bank(song).Length > start.Length && WwiseAudio.Playable(start), "the start of a bank");
                bool refused2 = false; try { WwiseAudio.Open(start); } catch (InvalidDataException) { refused2 = true; } Require(refused2, "a bank that is cut off was played");
            }
        }

        private const string Wwise = "natives/stm/product/sound/wwise/bgm_battle_ess0000_00", Streamed = "natives/stm/streaming/product/sound/wwise/bgm_battle_ess0000_00.spck.1.x64";
        private static void Files(string root)
        {
            Func<string, long, NativeAsset> file = (path, size) => new NativeAsset { DestinationPath = path, EntryPath = path, Size = size };
            Func<NativeAsset[], string> song = files => { var c = new ModComponent { Id = "a", Name = "a" }; c.Assets.AddRange(files); NativeAsset a = MainForm.SongFile(c); return a == null ? "" : a.DestinationPath; };
            Require(song(new[] { file(Wwise + ".sbnk.1.x64", 90000), file(Wwise + ".spck.1.x64", 50000), file(Streamed, 40000) }) == Streamed, "the streamed package first");
            Require(song(new[] { file(Wwise + ".sbnk.1.x64", 18559), file(Wwise + ".spck.1.x64", 24) }) == "" && song(new[] { file(Wwise + ".sbnk.1.x64", 90000) }) != "", "a bank alone");
            Require(song(new[] { file("natives/stm/product/sound/wwise/vo_ryu.spck.1.x64", 90000) }) == "" && song(new[] { file(Streamed, 1L << 40) }) == "", "voices, or a size no song has");
        }

        // 1.8: an option that only names one of the game's songs (SiRN Training Room, "Choose Stage BGM")
        private const string ContainerPath = "natives/stm/product/sound/resource/snd_container/cnt_bgm/snd_cnt_bgm_battle_ess0000_00.user.2";
        private static byte[] SongContainer(string name) { return new byte[] { (byte)'U', (byte)'S', (byte)'R', 0 }.Concat(Encoding.Unicode.GetBytes("Product/Sound/Resource/snd_eventlist/el_bgm/snd_bgm_battle_" + name + ".user\0Product/Sound/Resource/snd_package/pac_bgm/snd_pac_bgm_battle_" + name + ".user\0")).ToArray(); }
        private static void InTheGame(string root)
        {
            string game = Path.Combine(root, "song game"); Directory.CreateDirectory(game); const string folder = "natives/stm/streaming/product/sound/wwise/";
            byte[] song = Package(PcmWem(20000, 2), 0), other = Package(PcmWem(9000, 2), 0);
            PakWriter.WriteFixture(Path.Combine(game, "re_chunk_000.pak"), new List<KeyValuePair<string, byte[]>> { new KeyValuePair<string, byte[]>(folder + "bgm_battle_esf030.spck.1.x64", song), new KeyValuePair<string, byte[]>(folder + "bgm_battle_text.spck.1.x64", new byte[500]) }, 7, 0);
            Require(GameSongs.Names(SongContainer("esf030")).SequenceEqual(new[] { "bgm_battle_esf030" }) && GameSongs.Names(new byte[] { 1 }.Concat(SongContainer("esf030")).ToArray()).SequenceEqual(new[] { "bgm_battle_esf030" }) && GameSongs.Names(new byte[3]).Count == 0, "the song's name");
            Require(GameSongs.Has(game, SongContainer("esf030")) && GameSongs.Read(game, SongContainer("esf030")).SequenceEqual(song), "the game's pak");
            Require(!GameSongs.Has(game, SongContainer("event_009")) && !GameSongs.Has("", SongContainer("esf030")) && !GameSongs.Has(Path.Combine(root, "nowhere"), SongContainer("esf030")), "a song the game has not, or no game");
            foreach (string name in new[] { "event_009", "text" }) { bool said = false; try { GameSongs.Read(game, SongContainer(name)); } catch (InvalidDataException) { said = true; } Require(said, "no song: " + name); }
            Write(Path.Combine(game, folder, "bgm_battle_esf030.spck.1.x64"), other); Require(GameSongs.Read(game, SongContainer("esf030")).SequenceEqual(other), "a replacement's song is what the game plays");
            Func<string, long, ModComponent> option = delegate(string path, long size) { var c = new ModComponent { Id = "a", Name = "a" }; c.Assets.Add(new NativeAsset { DestinationPath = path, EntryPath = path, Size = size }); return c; };
            Require(GameSongs.ContainerOf(option(ContainerPath, 800)) != null && GameSongs.ContainerOf(option(ContainerPath, 1 << 20)) == null && GameSongs.ContainerOf(option("natives/stm/product/sound/resource/snd_container/cnt_se/snd_cnt_se_a.user.2", 800)) == null, "which file is a song's container");
        }

        private static void Write(string path, byte[] bytes) { Directory.CreateDirectory(Path.GetDirectoryName(path)); File.WriteAllBytes(path, bytes); }
        private static void Page(string root)
        {
            const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
            string mod = Path.Combine(root, "Stage Songs"), plain = Path.Combine(root, "Plain Stage"), game = StageModChecks.Game(root, true);
            Action<string, byte[], bool> option = delegate(string name, byte[] song, bool stage)
            {
                Write(Path.Combine(mod, name, "modinfo.ini"), Encoding.UTF8.GetBytes("name=" + name + "\r\n"));
                if (stage) Write(Path.Combine(mod, name, StageModChecks.LevelPath), new byte[10]);
                if (song != null) Write(Path.Combine(mod, name, Streamed), song);
            };
            byte[] opus = PcmWem(20000, 2); opus[20] = 0x41; opus[21] = 0x30;
            option("Coast", null, true); option("Song A", Package(VorbisWem(60), 40000), false); option("Song B", Package(PcmWem(20000, 2), 0), false); option("Song C", Package(opus, 0), false);
            foreach (string name in new[] { "D|esf030", "E|event_009" }) { string[] n = name.Split('|'); option("Song " + n[0], null, false); Write(Path.Combine(mod, "Song " + n[0], ContainerPath), SongContainer(n[1])); }
            Write(Path.Combine(game, "natives/stm/streaming/product/sound/wwise/bgm_battle_esf030.spck.1.x64"), Package(PcmWem(20000, 2), 0));
            Write(Path.Combine(plain, "modinfo.ini"), Encoding.UTF8.GetBytes("name=Plain Stage\r\n")); Write(Path.Combine(plain, StageModChecks.LevelPath), new byte[10]);
            string zip = Path.Combine(root, "Stage Songs.zip"); System.IO.Compression.ZipFile.CreateFromDirectory(mod, zip);
            WindowsFormsSynchronizationContext.AutoInstall = false; SynchronizationContext.SetSynchronizationContext(new WindowsFormsSynchronizationContext());   // the preview worker ends on this thread
            using (var form = new MainForm(new AppConfig { GameRoot = game, Libraries = new List<string>(), SevenZipPath = "" }) { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new System.Drawing.Point(-32000, -32000) })
            {
                form.Show(); Func<string, object> get = name => typeof(MainForm).GetField(name, Any).GetValue(form);
                Action<string, object[]> call = (name, args) => typeof(MainForm).GetMethods(Any).First(m => m.Name == name && m.GetParameters().Length == args.Length).Invoke(form, args);
                Func<Func<bool>, bool> wait = delegate(Func<bool> until) { var t = Stopwatch.StartNew(); while (t.ElapsedMilliseconds < 20000) { Application.DoEvents(); if (!form.Working && until()) return true; Thread.Sleep(5); } return false; };
                var button = (FlatButton)get("musicButton"); Func<string> state = () => button.Visible ? button.Text : "";
                Func<string, OptionNode> node = name => ((Dictionary<string, OptionNode>)get("componentNodes")).Values.First(x => ((ModComponent)x.Tag).Name == name);
                Action<string> open = source => { call("LoadPackage", new object[] { new LibraryEntry { SourcePath = source, Name = Path.GetFileNameWithoutExtension(source) } }); Require(wait(() => get("package") != null && ((ModPackage)get("package")).SourcePath == source), "open " + source); };
                Func<bool> playing = () => get("songPlayer") != null;
                wait(() => true); Require(state() == "", "no mod open");
                foreach (string source in new[] { mod, zip })
                {
                    SilentSong.Hold = true; open(source);
                    Require(wait(() => state() == "Play"), "a mod with songs: " + state());
                    form.PreviewOption(node("Coast")); Require(state() == "", "an option without a song"); form.PreviewOption(node("Song C")); Require(state() == "", "a song of another codec");
                    form.PreviewOption(node("Song A")); Require(state() == "Play" && !playing(), "an option with a song");
                    long before = SilentSong.Frames; button.PerformClick(); Require(state() == "Stop" && playing() && wait(() => SilentSong.Frames > before), "it plays");
                    form.PreviewOption(node("Coast")); Require(state() == "Stop" && playing(), "pointing elsewhere keeps it, Stop in reach");
                    form.PreviewOption(node("Song B")); Require(state() == "Play" && playing(), "another song is offered"); before = SilentSong.Frames; button.PerformClick(); Require(state() == "Stop" && wait(() => SilentSong.Frames > before), "one click changes the song");
                    button.PerformClick(); Require(state() == "Play" && !playing(), "Stop");
                    form.PreviewOption(node("Song E")); Require(state() == "", "a song the game has not"); form.PreviewOption(node("Song D")); Require(state() == "Play", "one of the game's songs"); before = SilentSong.Frames; button.PerformClick(); Require(state() == "Stop" && wait(() => SilentSong.Frames > before), "the game's song plays"); button.PerformClick(); Require(!playing(), "and stops");
                    Action play = delegate { form.PreviewOption(node("Song A")); if (!playing()) button.PerformClick(); Require(playing(), "plays again"); };
                    play(); ((OptionTree)get("componentTree")).SelectedNode = node("Song B"); Require(!playing() && state() == "Play", "choosing another option stops it");
                    play(); call("ShowPage", new[] { get("installedPage") }); Require(!playing(), "another page stops it"); call("ShowPage", new[] { get("libraryPage") }); Require(state() == "Play", "back on the page: " + state());
                    play(); call("SetBusy", new object[] { true, "Installing" }); Require(!playing(), "an install stops it"); call("SetBusy", new object[] { false, null });
                    play(); ((FakeProcessProbe)GameProcesses.Probe).Game = true; call("PollGame", new object[0]); Require(!playing(), "SF6 stops it"); ((FakeProcessProbe)GameProcesses.Probe).Game = false; call("PollGame", new object[0]);
                    // To its end: Play again, by itself
                    SilentSong.Hold = false; before = SilentSong.Frames; form.PreviewOption(node("Song B")); button.PerformClick(); Require(wait(() => !playing()) && state() == "Play" && SilentSong.Frames - before == 20000, "the end of the song: " + (SilentSong.Frames - before)); SilentSong.Hold = true;
                    if (TestTier.Render) using (var bitmap = new System.Drawing.Bitmap(form.ClientSize.Width, form.ClientSize.Height)) { form.DrawToBitmap(bitmap, new System.Drawing.Rectangle(0, 0, bitmap.Width, bitmap.Height)); bitmap.Save(Path.Combine(root, "play-" + form.DeviceDpi + ".png")); }
                    play(); open(plain); Require(!playing() && state() == "", "another mod: " + state());
                }
                // A file that broke since the mod was opened: said, and no button for it
                open(mod); Require(wait(() => state() == "Play"), "opened again"); Write(Path.Combine(mod, "Song A", Streamed), Package(opus, 0)); form.PreviewOption(node("Song A")); button.PerformClick();
                Require(wait(() => !playing()) && state() == "" && ((Label)get("statusText")).Text == "This song can't be played.", "a broken song: " + state() + ", " + ((Label)get("statusText")).Text);
                form.PreviewOption(node("Song B")); button.PerformClick(); Require(playing(), "last one"); form.Close(); Require(!playing(), "closing stops it");
            }
            Require(SilentSong.Peak > 1000 && SilentSong.Peak < 32768 * SongPlayer.Volume + 1, "the volume: " + SilentSong.Peak);
        }

        // tests.local.json, Archives.songs: a folder of songs (.wem, .spck, .sbnk), each beside its decoded reference (16-bit
        // stereo, the same name + ".wav"). Not needed by any other check.
        private static void Real(string root)
        {
            string folder; if (!LocalTestConfig.Available || !LocalTestConfig.Current.Archives.TryGetValue("songs", out folder)) { Console.WriteLine("No songs in tests.local.json (Archives.songs): nothing compared."); return; }
            foreach (string wav in Directory.GetFiles(folder, "*.wav"))
            {
                byte[] file = File.ReadAllBytes(Path.ChangeExtension(wav, null)), r = File.ReadAllBytes(wav); var clock = Stopwatch.StartNew(); WwiseAudio song = WwiseAudio.Open(file); var part = new short[9600];
                int at = 12; while (Encoding.ASCII.GetString(r, at, 4) != "data") at += 8 + BitConverter.ToInt32(r, at + 4);
                long frames = 0, want = BitConverter.ToUInt32(r, at + 4) / 4; int worst = 0; at += 8;
                for (int n; (n = song.Read(part)) > 0; frames += n) for (int i = 0; i < n * 2 && at + 2 <= r.Length; i++, at += 2) worst = Math.Max(worst, Math.Abs(part[i] - BitConverter.ToInt16(r, at)));
                Console.WriteLine(Path.GetFileName(wav) + ": " + frames + " of " + want + " frames, largest difference " + worst + ", " + clock.ElapsedMilliseconds + " ms");
                Require(frames == want && worst <= 1, Path.GetFileName(wav));
            }
        }
    }
}
