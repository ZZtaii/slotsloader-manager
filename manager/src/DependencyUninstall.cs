using System;
using System.Collections.Generic;
using System.Linq;

namespace SlotsInstaller
{
    // 22 Dec 2026 (the user: "make it so it uninstalls native core and slotsloader but retains reframework"): the way back
    // from the one-click setup (GameSetup.cs), for players who only replace outfits. The Manager's own records of
    // Slotsloader and Native Core go in one change, turned off ones too; REFramework stays (other mods need it), and so
    // does a copy another tool or the user put in. The extra outfits stay in costume_mods, their slot numbers in registry.json.
    internal sealed class DependencyRecords
    {
        internal List<string> Ids = new List<string>(), Names = new List<string>(), Left = new List<string>();
        internal bool Any { get { return Ids.Count > 0; } }

        internal static DependencyRecords Of(ToolStatus tools, ReplaceState state)
        {
            var found = new DependencyRecords();
            if (state == null) return found;
            // A package that also holds REFramework is one record: it would take REFramework along, so it stays.
            Func<ReplaceMod, bool> own = m => m != null && m.Files != null && !m.Files.Any(f => String.Equals(PakHash.Normalize(f.Path ?? "").TrimStart('/'), "dinput8.dll", StringComparison.OrdinalIgnoreCase));
            Action<string, Func<ReplaceMod, bool>, bool> take = delegate(string name, Func<ReplaceMod, bool> is_, bool inGame)
            {
                List<string> ids = state.Mods.Where(m => own(m) && is_(m)).Select(m => m.Id).ToList();
                if (ids.Count > 0) { found.Ids.AddRange(ids); found.Names.Add(name); }
                else if (inGame) found.Left.Add(name);
            };
            take("Slotsloader", LoaderCostumePak.IsLoaderMod, tools != null && tools.SlotsLoader);
            take("Native Core", m => ReplaceEngine.IsPlainNativeCore(m.Files.Select(f => f.Path)), tools != null && tools.NativeCore);
            return found;
        }
        // What stays behind although it is one of the two; "" when nothing does.
        internal string LeftText()
        {
            return Left.Count == 0 ? "" : String.Format(Left.Count == 1 ? "{0} stays: this Manager didn't install it." : "{0} stay: this Manager didn't install them.", GameSetup.Join(Left));
        }
    }

    internal sealed partial class ReplaceEngine
    {
        internal string UninstallDependencies(DependencyRecords found, DriftChoice choice, IRecycleBin bin)
        {
            string message = UninstallSelection(found.Ids, choice, bin);
            var parts = new List<string> { message, found.LeftText() };
            if (found.Names.Contains("Slotsloader")) parts.Add("Your extra outfits stay in costume_mods and load again once Slotsloader is installed.");
            return String.Join(" ", parts.Where(t => !String.IsNullOrWhiteSpace(t)));
        }
        // Outfit mods are off and their Slotsloader is uninstalled: it is gone, not switched off. The setup offers it again.
        private static void ForgetParkedLoader(ReplaceState state, string id)
        {
            if (state.ModsOff != null && String.Equals(state.ModsOff.LoaderId, id, StringComparison.OrdinalIgnoreCase)) state.ModsOff.LoaderId = "";
        }
    }
}
