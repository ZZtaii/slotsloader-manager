using System.Collections.Generic;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "disable assistant feature and its notes/instructions that we are carrying into public builds from now"): the
    // Assistant (src\assistant, tools\Build-AssistantKnowledge.ps1) is compiled only by build.ps1 -Assistant. Without it these
    // methods have no body, and the compiler drops every call.
    internal sealed partial class MainForm
    {
        partial void StartAssistant();
        partial void RestoreAssistant(string savedPage);
        partial void AddAssistantTab(FlowLayoutPanel tabs, ContextMenuStrip menu, ToolStripMenuItem shortcuts);
        partial void ApplyAssistantTab();
        partial void AddAssistantSettings(List<Control> general);
        partial void LoadAssistantSettings();
        partial void AssistantShown(Panel page);
        partial void AssistantLaidOut(Panel page, ref bool complete);
        partial void AssistantStatus(Panel page, ref string text);
        partial void AssistantButtons();
        partial void AssistantLibraryChanged();
        partial void AssistantDpi();
        partial void AssistantShutdown();
    }
}
