using System;
using System.IO;

namespace SlotsInstaller
{
    // 28 Dec 2026 (the user: "mods that edit VFX effects can be 'add to outfit' to extra outfits"): the effect files
    // (natives/stm/product/vfx/) in an extra outfit's folder are shown by that outfit alone, with a Slotsloader that holds
    // LoaderMark (outfit_vfx in costumes/loader/loader_core.cpp, Manager mode only). An older one ignores them.
    internal static class OutfitEffects
    {
        internal const string LoaderMark = "SF6-OUTFIT-EFFECTS-1";
        // The installed Slotsloader shows an outfit's own effects; null: none is installed (or it can't be read)
        internal const string FillsMark = "SF6-FILLS-TEXTURES-1";   // it fills in the textures nobody ships (fill_missing_textures, loader_core.cpp)
        internal static bool? LoaderShows(string gameRoot) { return LoaderHas(gameRoot, LoaderMark); }
        internal static bool? LoaderHas(string gameRoot, string mark)
        {
            try
            {
                string dll = Path.Combine(gameRoot, OutfitLinks.LoaderDll);
                if (!File.Exists(dll) || !File.Exists(Path.Combine(gameRoot, "amd_ags_x64_real.dll"))) return null;
                return OutfitLinks.Holds(dll, mark);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        // What the result of an addition says when the effects will not show yet, else ""
        internal static string Note(string costumeRoot)
        {
            string game = Path.GetDirectoryName(Path.GetDirectoryName(Path.GetFullPath(costumeRoot).TrimEnd('\\')));
            return game != null && LoaderShows(game) == false ? " Its VFX need a newer Slotsloader than yours." : "";
        }
    }
}
