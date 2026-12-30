using System;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 28 Dec 2026 (the user: "for people who aren't using the space saving texture thing, i would like to show a one time popup with a
    // click to do it", after the update to 1.7): one card among the update notices, once ever. Only for someone who never chose
    // (OutfitLinks.Chosen: an updated Manager, or a new one beside outfits that were there), and only when a click does something: a
    // Slotsloader that empties textures here and at least SpaceOfferMin to free. Until then nothing is shown and the once is kept.
    // Linux (31 Dec 2026, the user's wish): the same card, so that players can try it. It says that nobody tried it in the game there yet
    // and how to turn it off.
    internal sealed partial class MainForm
    {
        internal const string SpaceToast = "space";
        internal static long SpaceOfferMin = 100L * 1024 * 1024;
        private bool measuringSpace;
        private void OfferSaveSpace()
        {
            string game = config.GameRoot, costumes = config.CostumeRoot;
            if (measuringSpace || GameReadOnly || String.IsNullOrWhiteSpace(game) || OutfitLinks.Chosen()) return;
            measuringSpace = true;
            ThreadPool.QueueUserWorkItem(delegate
            {
                long bytes = 0;
                try { if (Directory.Exists(game) && OutfitLinks.LoaderEmpties(game) == true) bytes = OutfitLinks.CouldSave(costumes); }
                catch (Exception ex) { Program.Log(ex); }   // never out of the worker thread: no offer this time
                try { BeginInvoke((MethodInvoker)delegate { measuringSpace = false; if (!IsDisposed && bytes >= SpaceOfferMin && !OutfitLinks.Chosen()) ShowSpaceOffer(bytes); }); }
                catch (InvalidOperationException) { }   // the window closed meanwhile
            });
        }
        private void ShowSpaceOffer(long bytes)
        {
            try { OutfitLinks.SetOn(false); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return; }   // shown once: from now on it counts as chosen
            bool linux = LinuxPlatform.IsLinux;
            string news = Lang.T("Until now, Slotsloader needed your outfits' big textures twice: in their mod folder and in the pak the game reads. The new version needs them only once, and outfits look the same.")
                + (linux ? "\n- " + Lang.T("This is new on Linux and hasn't been tried in SF6 there yet. After the next start, check that your outfits look right.")
                    + "\n- " + Lang.T("If something is wrong, close SF6 and untick Save space in Settings → Slotsloader. The Manager puts the textures back.") : "")
                + "\n- " + Lang.T("Keep your mods in the Mod library, in case the textures are needed again.")
                + (linux ? "" : "\n- " + Lang.T("You can change this in Settings → Slotsloader."));
            FlatButton save = Button("Save space", true, 140, delegate
            {
                if (busy) { SetPageStatus(currentPage, "Wait for the current task to finish.", Palette.Red); return; }
                SetLinkedOutfits(true, currentPage);
            });
            FlatButton more = Button("Learn more", false, 140, delegate { ShowHelp(); HelpBlock part; HelpTopic topic = SpaceHelp(out part); if (topic != null) { helpBack.Clear(); OpenHelpTopic(topic, part.Key); } });
            FlatButton close = Button("✕", false, 40, RemoveSpaceOffer);
            save.AccessibleName = "Save space: don't keep big textures twice"; more.AccessibleName = "Learn more about saving space (opens Help)"; close.AccessibleName = "Close this notice; it is not shown again";
            AddCard(SpaceToast, SpaceToast, "Save space on your game drive", "Save space on your game drive", String.Format("Frees up to {0} the next time SF6 starts", Utilities.FriendlyBytes(bytes)), news, null, close, save, more);
        }
        internal static HelpTopic SpaceHelp(out HelpBlock part)
        {
            part = null;
            foreach (HelpTopic t in HelpDocument.Topics) if ((part = t.Blocks.FirstOrDefault(b => b.Key == "Save disk space")) != null) return t;
            return null;
        }
        private void RemoveSpaceOffer() { Panel card = UpdateToast(SpaceToast); if (card == null) return; toastHost.Controls.Remove(card); card.Dispose(); toastHost.Visible = toastHost.Controls.Count > 0; PlaceToasts(); }
    }
}
