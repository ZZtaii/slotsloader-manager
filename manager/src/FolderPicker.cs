using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: the folder tree "is quite oldschool"): folders are chosen in Explorer's own dialog, with its address bar and
    // a box that takes a pasted path. WinForms on .NET Framework only has the old tree, which stays as the fallback (Wine
    // or a broken shell). Nothing here throws to the caller: a failure is logged and counts as Cancel.
    internal static class FolderPicker
    {
        // Checks: answers in place of the dialog (title, start folder, several); null = Cancel.
        internal static Func<string, string, bool, string[]> Answer;
        internal static bool ShellOff;   // checks: as if Explorer's dialog can't be created

        internal static string Pick(IWin32Window owner, string title, string start) { return Show(owner, title, start, false).FirstOrDefault(); }
        internal static List<string> PickSeveral(IWin32Window owner, string title, string start) { return Show(owner, title, start, true); }

        private static List<string> Show(IWin32Window owner, string title, string start, bool several)
        {
            string from = StartFolder(start, null);
            string[] picked = null;
            try
            {
                if (Answer != null) picked = Answer(title, from, several);
                else
                {
                    IntPtr window = owner == null ? IntPtr.Zero : owner.Handle;
                    // Linux: Wine's version of that dialog opens inside the folder, and its Open button does nothing until a folder in it is chosen
                    if (LinuxPlatform.IsLinux || !TryShell(window, title, from, several, out picked)) picked = ShowTree(owner, title, from);
                }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return (picked ?? new string[0]).Select(Clean).Where(p => p.Length > 0).ToList();
        }

        private static string[] ShowTree(IWin32Window owner, string title, string from)
        {
            using (var d = new FolderBrowserDialog { Description = title, SelectedPath = from ?? "" })
                return d.ShowDialog(owner) == DialogResult.OK ? new[] { d.SelectedPath } : null;
        }

        // False: the dialog can't be used here, ask with the old one. True with null: cancelled.
        private static bool TryShell(IntPtr owner, string title, string from, bool several, out string[] picked)
        {
            picked = null;
            object dialog = null; IShellItem folder = null;
            try
            {
                if (ShellOff) throw new COMException("switched off");
                dialog = Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7"), true));
                var d = (IFileOpenDialog)dialog;
                uint options; d.GetOptions(out options);
                d.SetOptions(options | PickFolders | ForceFileSystem | PathMustExist | NoChangeDir | (several ? AllowMultiSelect : 0));
                d.SetTitle(title);
                if (from != null)
                {
                    Guid item = typeof(IShellItem).GUID;
                    if (SHCreateItemFromParsingName(from, IntPtr.Zero, ref item, out folder) == 0 && folder != null) d.SetFolder(folder);
                }
                int result = d.Show(owner);
                if (result == Cancelled) return true;
                if (result != 0) Marshal.ThrowExceptionForHR(result);
                picked = Results(d);
                return true;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return false; }
            finally { Release(folder); Release(dialog); }
        }

        private static string[] Results(IFileOpenDialog dialog)
        {
            IShellItemArray items = null;
            try
            {
                dialog.GetResults(out items);
                uint count; items.GetCount(out count);
                var paths = new List<string>();
                for (uint i = 0; i < count; i++)
                {
                    IShellItem item = null;
                    try { items.GetItemAt(i, out item); string path; if (item.GetDisplayName(FileSystemPath, out path) == 0) paths.Add(path); }
                    finally { Release(item); }
                }
                return paths.ToArray();
            }
            finally { Release(items); }
        }
        private static void Release(object com) { if (com != null && Marshal.IsComObject(com)) Marshal.ReleaseComObject(com); }

        // ---- Paths ---------------------------------------------------------------
        // A typed or pasted path: no quotes or spaces around it, no trailing backslash (but C:\), "" when it isn't a full path.
        internal static string Clean(string path)
        {
            string p = (path ?? "").Trim().Trim('"').Trim();
            if (p.Length == 0) return "";
            try
            {
                p = p.Replace('/', '\\');
                bool drive = p.Length >= 2 && p[1] == ':' && Char.IsLetter(p[0]);
                if (drive && p.Length == 2) p += "\\";
                if (!p.StartsWith("\\\\") && !(drive && p[2] == '\\')) return "";
                p = Path.GetFullPath(p);
                string root = Path.GetPathRoot(p);
                return p.Length > root.Length ? p.TrimEnd('\\') : p;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return ""; }
        }
        internal static bool Same(string a, string b)
        {
            string x = Clean(a), y = Clean(b);
            return x.Length > 0 && String.Equals(x.TrimEnd('\\'), y.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase);
        }
        // The picked folders that aren't listed yet, each once.
        internal static List<string> NotListed(IEnumerable<string> listed, IEnumerable<string> picked)
        {
            var known = listed.ToList(); var added = new List<string>();
            foreach (string p in picked.Select(Clean).Where(p => p.Length > 0))
                if (!known.Any(k => Same(k, p))) { known.Add(p); added.Add(p); }
            return added;
        }
        // Copied text: one path a line.
        internal static List<string> FromText(string text)
        {
            return (text ?? "").Split('\r', '\n').Select(Clean).Where(p => p.Length > 0).ToList();
        }
        // Where the dialog opens: the current folder, else its nearest parent that exists, else `otherwise`; null = where Windows
        // last was.
        internal static string StartFolder(string current, string otherwise)
        {
            for (string p = Clean(current); !String.IsNullOrEmpty(p); p = Path.GetDirectoryName(p)) if (Exists(p)) return p;
            string other = Clean(otherwise);
            return other.Length > 0 && Exists(other) ? other : null;
        }
        // A drive or share that is switched off can take half a minute to say so: the window doesn't wait for it.
        internal static bool Exists(string folder)
        {
            try { var look = Task.Run(delegate { return Directory.Exists(folder); }); return look.Wait(1500) && look.Result; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }

        // ---- Explorer's dialog (shobjidl_core.h; the order of the methods is the interface) ----------------------
        private const uint NoChangeDir = 0x8, PickFolders = 0x20, ForceFileSystem = 0x40, AllowMultiSelect = 0x200, PathMustExist = 0x800, FileSystemPath = 0x80058000;
        private const int Cancelled = unchecked((int)0x800704C7);
        [DllImport("shell32.dll", CharSet = CharSet.Unicode)] private static extern int SHCreateItemFromParsingName(string path, IntPtr bind, ref Guid id, out IShellItem item);

        [ComImport, Guid("43826d1e-e718-42ee-bc55-a1e261c37bfe"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IShellItem
        {
            void BindToHandler(IntPtr bind, ref Guid handler, ref Guid id, out IntPtr result);
            void GetParent(out IShellItem parent);
            [PreserveSig] int GetDisplayName(uint kind, [MarshalAs(UnmanagedType.LPWStr)] out string name);
            void GetAttributes(uint mask, out uint attributes);
            void Compare(IShellItem other, uint hint, out int order);
        }
        [ComImport, Guid("b63ea76d-1f85-456f-a19c-48159efa858b"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IShellItemArray
        {
            void BindToHandler(IntPtr bind, ref Guid handler, ref Guid id, out IntPtr result);
            void GetPropertyStore(int flags, ref Guid id, out IntPtr store);
            void GetPropertyDescriptionList(IntPtr key, ref Guid id, out IntPtr list);
            void GetAttributes(int flags, uint mask, out uint attributes);
            void GetCount(out uint count);
            void GetItemAt(uint index, out IShellItem item);
            void EnumItems(out IntPtr items);
        }
        [ComImport, Guid("d57c7288-d4ad-4768-be02-9d969532d960"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IFileOpenDialog
        {
            [PreserveSig] int Show(IntPtr owner);
            void SetFileTypes(uint count, IntPtr types);
            void SetFileTypeIndex(uint index);
            void GetFileTypeIndex(out uint index);
            void Advise(IntPtr events, out uint cookie);
            void Unadvise(uint cookie);
            void SetOptions(uint options);
            void GetOptions(out uint options);
            void SetDefaultFolder(IShellItem folder);
            void SetFolder(IShellItem folder);
            void GetFolder(out IShellItem folder);
            void GetCurrentSelection(out IShellItem item);
            void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string name);
            void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string name);
            void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string title);
            void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string text);
            void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string text);
            void GetResult(out IShellItem item);
            void AddPlace(IShellItem folder, int where);
            void SetDefaultExtension([MarshalAs(UnmanagedType.LPWStr)] string extension);
            void Close(int result);
            void SetClientGuid(ref Guid id);
            void ClearClientData();
            void SetFilter(IntPtr filter);
            void GetResults(out IShellItemArray items);
            void GetSelectedItems(out IShellItemArray items);
        }
    }
}
