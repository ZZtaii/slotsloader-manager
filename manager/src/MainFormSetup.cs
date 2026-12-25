using System;
using System.Collections.Generic;
using System.Linq;

namespace SlotsInstaller
{
    // 26 Nov 2026: the one-click setup (GameSetup.cs) from the window: Settings' "Install ..." button, the library's notice
    // under INSTALL AS (Extra outfit and Extra stage) and nothing else. The click is the consent: no question, no review.
    internal sealed partial class MainForm
    {
        internal SetupResult LastSetupResult;   // tests

        // What one click would install now (read fresh: the game folder, the Manager's records, the external manager).
        private SetupNeeds SetupNeedsNow()
        {
            try
            {
                if (!System.IO.Directory.Exists(config.GameRoot)) return GameSetup.WithSevenZip(new SetupNeeds(), config.SevenZipPath);
                ReplaceEngine engine = Engine();
                FluffyInstalls fluffy = null; ReplaceState state = null;
                try { fluffy = engine.Fluffy(); } catch (Exception ex) { Program.Log(ex); }
                try { state = engine.LoadState(); } catch (Exception ex) { Program.Log(ex); }
                return GameSetup.WithSevenZip(GameSetup.Needs(ToolStatus.Detect(config.GameRoot, fluffy), state, fluffy, UpdateCheck.CoreInstallPin(UpdateSettings.Load())), config.SevenZipPath);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return new SetupNeeds(); }
        }

        // The user: "change this to dependencies in button" (the lines above it already name what is missing).
        internal static string SetupButtonText(SetupNeeds needs)
        {
            bool core = needs.Core || needs.CoreUpdate;
            if (needs.SevenZip) return needs.Game ? "Install dependencies" : "Install 7-Zip";
            if (needs.ReFrameworkUpdate && !needs.Loader && !core) return "Update REFramework";
            if (needs.CoreUpdate && !needs.ReFramework && !needs.Loader) return "Update Native Core";
            return "Install dependencies";
        }

        private void RunGameSetup()
        {
            if (busy) { SetPageStatus(currentPage, "Another task is running. Click again when it finishes.", Palette.Accent); return; }
            SetupNeeds needs = SetupNeedsNow();
            if (needs.SevenZip && !needs.Game && needs.TurnedOff.Count == 0) { InstallSevenZip(); return; }   // nothing for the game folder: SF6 may run
            if (gameRunning) { SetPageStatus(currentPage, "Close SF6 first: REFramework, Slotsloader and Native Core can't be installed while it runs.", Palette.Red); return; }
            string off = needs.TurnedOff.Count == 0 ? "" : String.Format(needs.TurnedOff.Count == 1 ? "{0} is turned off on the Installed page: turn it back on there." : "{0} are turned off on the Installed page: turn them back on there.", GameSetup.Join(needs.TurnedOff));
            if (!needs.Any)
            {
                if (off.Length > 0) SetPageStatus(currentPage, off, Palette.Accent);
                else SetPageStatus(currentPage, "✓ REFramework, Slotsloader and Native Core are all in the game folder.", Palette.Green);
                LoadAfterSetup(); return;
            }
            ReplaceEngine engine = Engine();
            LoaderPin pin = CurrentInstallPin();
            List<string> libraries = config.Libraries.ToList(); string sevenZip = config.SevenZipPath, downloads = LoaderRelease.DownloadDir;
            Work("Installing " + needs.Text() + "…", delegate { return GameSetup.Run(engine, needs, pin, libraries, sevenZip, downloads); }, delegate(SetupResult r)
            {
                LastSetupResult = r;
                Program.LogLine("Set up: " + r.Message);
                LoadAfterSetup();
                if (r.SevenZip) { ReadAfterSevenZip(((r.Failed == null ? "✓ " : "") + r.Message + " " + off).Trim()); return; }
                RefreshInstalled((r.Failed == null ? "✓ " : "") + r.Message + (off.Length > 0 ? " " + off : ""));
            });
        }
        // 22 Dec 2026: Settings' "Uninstall dependencies" (DependencyUninstall.cs). Like every uninstall: no question and no
        // Undo; "Install dependencies" takes its place and puts them back.
        private void UninstallDependencies()
        {
            if (busy) { SetPageStatus(currentPage, "Another task is running. Click again when it finishes.", Palette.Accent); return; }
            ReplaceState state = null;
            try { state = Engine().LoadState(); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            DependencyRecords found = DependencyRecords.Of(ToolStatus.Detect(config.GameRoot), state);
            if (!found.Any)
            {
                SetPageStatus(currentPage, ("This Manager has no Slotsloader or Native Core installed. " + found.LeftText()).Trim(), Palette.Accent);
                LoadAfterSetup(); return;
            }
            IRecycleBin bin = RecycleBin.Current;
            ChangeWithDriftChoice("Uninstalling " + GameSetup.Join(found.Names), delegate(ReplaceEngine e, DriftChoice choice) { return e.UninstallDependencies(found, choice, bin); },
                "Uninstalled " + GameSetup.Join(found.Names) + ".", null, null, LoadAfterSetup);
        }
        private void LoadAfterSetup()
        {
            UpdateModeUi();
            if (SettingsReplaceShown) LoadReplaceSettingsFields();
        }
    }
}
