using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 30 Dec 2026 (the user: "for stages that have BGM, if its easy to preview the bgm then that could be cool to see what you
    // want"): Play at the right of the option's name plays the song that option brings (WwiseAudio.cs, SongPlayer.cs), Stop
    // ends it. The button is there only for an option with a song the Manager can play: a ZIP's or folder's songs are looked
    // into when the mod opens; a RAR's or 7Z's (slow to read in part) only when Play is pressed. An option that only names one of
    // the game's own songs plays that one (GameSongs.cs).
    internal sealed partial class MainForm
    {
        private FlatButton musicButton;
        private ModPackage songsOf;   // whose songs these are: option id -> its file
        private Dictionary<string, NativeAsset> songs = new Dictionary<string, NativeAsset>(StringComparer.OrdinalIgnoreCase);
        private SongPlayer songPlayer; private string songPlaying;

        private static readonly Regex SongName = new Regex(@"/product/sound/wwise/(?:[^/]+/)*bgm_[^/]*\.(spck|sbnk)\.\d+\.x64$", RegexOptions.IgnoreCase);
        private const long SongLeast = 32 * 1024;
        // The file of an option its song is in: the package that is streamed, else the largest package or bank.
        internal static NativeAsset SongFile(ModComponent c)
        {
            if (c == null || c.IsDummy) return null;
            return c.Assets.Where(a => a.Size >= SongLeast && a.Size <= WwiseAudio.FileLimit && SongName.IsMatch(a.DestinationPath.Replace('\\', '/')))
                .OrderByDescending(a => a.DestinationPath.IndexOf("/streaming/", StringComparison.OrdinalIgnoreCase) >= 0).ThenByDescending(a => a.Size).FirstOrDefault();
        }
        // The archive an option comes from: its own mod's, or an addon's shown with it (LibraryAddons.cs).
        private static ModPackage SongSource(ModPackage p, string id)
        {
            if (p.MergedFrom == null) return p;
            AddonPart part = LibraryAddons.PartOf(p, id);
            return part != null ? part.Package : p.MergedFrom;
        }

        private FlatButton BuildMusicButton()
        {
            musicButton = Button("Play", false, 52, delegate { ToggleMusic(); });
            musicButton.Name = "musicButton"; musicButton.Font = Palette.Small; musicButton.Height = 22; musicButton.Margin = musicButton.Padding = Padding.Empty; musicButton.Visible = false;
            return musicButton;
        }

        private void FindSongs()
        {
            StopMusic(); songs.Clear(); songsOf = package;
            ModPackage current = package; string sevenZip = config.SevenZipPath;
            string game = config.GameRoot;
            var found = current.Components.Select(c => new KeyValuePair<string, NativeAsset>(c.Id, SongFile(c) ?? GameSongs.ContainerOf(c))).Where(x => x.Value != null).ToList();
            var look = new List<KeyValuePair<string, NativeAsset>>();
            foreach (var x in found) { string source = SongSource(current, x.Key).SourcePath; if (Directory.Exists(source) || source.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) look.Add(x); else songs[x.Key] = x.Value; }
            UpdateMusicButton();
            if (look.Count == 0) return;
            ThreadPool.QueueUserWorkItem(delegate
            {
                var playable = new List<KeyValuePair<string, NativeAsset>>();
                foreach (var source in look.GroupBy(x => SongSource(current, x.Key).SourcePath, StringComparer.OrdinalIgnoreCase))
                    try { using (var reader = new SourceReader(source.Key, sevenZip)) playable.AddRange(source.Where(x => InGame(current, x.Key) ? GameSongs.Has(game, GameSongs.ReadContainer(reader, x.Value)) : WwiseAudio.Playable(reader.ReadStart(x.Value.EntryPath, WwiseAudio.StartBytes)))); }
                    catch (Exception ex) { Program.Log(ex); }   // no button; opening the mod already said what is wrong with it
                OnUi(delegate { if (songsOf != current) return; foreach (var x in playable) songs[x.Key] = x.Value; UpdateMusicButton(); });
            });
        }
        private static bool InGame(ModPackage p, string id) { return SongFile(p.Find(id)) == null; }   // a container alone
        private void OnUi(Action action)
        {
            if (IsDisposed || !IsHandleCreated) return;
            try { BeginInvoke(action); } catch (InvalidOperationException) { }   // the window closed meanwhile
        }

        // The option Play is for: the one shown beside the list; right after a mod opens, its first one with a song.
        private string SongShown()
        {
            if (package == null || songsOf != package || songs.Count == 0) return null;
            if (inspectedComponentId != null) return songs.ContainsKey(inspectedComponentId) ? inspectedComponentId : null;
            ModComponent first = package.Components.FirstOrDefault(c => songs.ContainsKey(c.Id));
            return first == null ? null : first.Id;
        }
        private void UpdateMusicButton()
        {
            if (musicButton == null) return;
            string shown = SongShown(), id = shown ?? songPlaying;   // pointing at an option without a song leaves Stop in reach
            if (id != null)
            {
                string text = id == songPlaying ? "Stop" : "Play"; if (musicButton.Text != Lang.T(text)) musicButton.Text = text;
                musicButton.Width = Px(20) + Math.Max(TextRenderer.MeasureText(Lang.T("Play"), musicButton.Font).Width, TextRenderer.MeasureText(Lang.T("Stop"), musicButton.Font).Width);
                ModComponent option = package.Find(id); IconHint(musicButton, option == null ? "" : option.Name);
            }
            if (OverlayScroller.OwnVisible(musicButton) != (id != null)) { musicButton.Visible = id != null; PlaceVersion(); }
        }

        private void ToggleMusic()
        {
            string id = SongShown() ?? songPlaying; bool stop = id == songPlaying;
            StopMusic();
            if (id == null || stop || busy) return;
            ModPackage source = SongSource(package, id); NativeAsset file = songs[id]; string sevenZip = config.SevenZipPath; SongPlayer mine = null;
            songPlaying = id; bool inGame = InGame(package, id); string game = config.GameRoot;
            songPlayer = mine = new SongPlayer(delegate { using (var reader = new SourceReader(source.SourcePath, sevenZip, source.PreviewEntries, source.PreviewSourceStamp)) return inGame ? GameSongs.Read(game, GameSongs.ReadContainer(reader, file)) : reader.ReadBytes(file.EntryPath, WwiseAudio.FileLimit); }, delegate(Exception error)
            {
                OnUi(delegate
                {
                    if (songPlayer != mine) return;
                    if (error != null) { Program.Log(error); if (error is InvalidDataException) songs.Remove(id); SetPageStatus(libraryPage, "This song can't be played.", Palette.Accent); }
                    StopMusic();
                });
            });
            UpdateMusicButton();
        }
        internal void StopMusic()
        {
            SongPlayer playing = songPlayer; songPlayer = null; songPlaying = null;
            if (playing != null) playing.Stop();
            if (!IsDisposed) UpdateMusicButton();
        }
    }
}
