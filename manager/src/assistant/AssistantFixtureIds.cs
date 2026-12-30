#if CHECKS
namespace SlotsInstaller
{
    internal sealed partial class AssistantFixture
    {
        internal string CammyPackId { get { return AssistantWorkspace.ModId(CammyPack); } }
        internal string JuriPackId { get { return AssistantWorkspace.ModId(JuriPack); } }
        internal string CammyBootsId { get { return AssistantWorkspace.ModId(CammyBoots); } }
    }
}
#endif
