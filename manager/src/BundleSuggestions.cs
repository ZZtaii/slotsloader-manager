using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;

namespace SlotsInstaller
{
    internal sealed class BundleSuggestion
    {
        internal List<BundleOption> Items;
        internal string Note;
        internal bool Changed;
    }

    internal static partial class BundleSuggestions
    {
        private sealed class Category
        {
            internal string Name, Names, Subject;
            internal Category(string name, string names, string subject) { Name=name; Names=names; Subject=subject; }
        }

        private static readonly Category[] Categories = {
            new Category("Hairstyle", @"hair(?:style)?|wolf[ -]cut|ponytail|pigtails|braids|bob[ -]cut", @"hair(?:style)?"),
            new Category("Wrap and cloak", @"wrap|cloak", @"(?:body|wrap|cloak)"),
            new Category("Colors", @"colou?rs?|recolou?rs?|palettes?", @"(?:colou?r|palette)"),
            new Category("Footwear", @"shoes?|boots?|sandals?|barefoot|footwear", @"(?:footwear|shoe)")
        };
        private static bool Match(string text,string pattern) { return Regex.IsMatch(text ?? "",pattern,RegexOptions.IgnoreCase | RegexOptions.CultureInvariant); }

        internal static List<BundleOption> Copy(List<BundleOption> rows)
        {
            return rows.Select(r=>new BundleOption { Id=r.Id, Parent=r.Parent, Name=r.Name, Rule=r.Rule }).ToList();
        }

        private static Category Classify(string name)
        {
            var matches=Categories.Where(c=>Match(name,@"\b(?:"+c.Names+@")\b")).ToList();
            return matches.Count==1 ? matches[0] : null;
        }

        internal static bool IsGroup(ModPackage package,BundleOption row)
        {
            var component=package.Find(row.Id);
            return row.Id.StartsWith(BundleLayout.GroupPrefix,StringComparison.Ordinal) || (component!=null && component.IsDummy);
        }

        private static void Group(List<BundleOption> rows,List<BundleOption> members,string name,string rule)
        {
            var first=members.OrderBy(rows.IndexOf).First();
            var group=new BundleOption {Id=BundleLayout.GroupPrefix+Guid.NewGuid().ToString("N"),Parent=first.Parent,Name=name,Rule=rule};
            rows.Insert(rows.IndexOf(first),group);
            foreach(var row in members) row.Parent=group.Id;
        }

        internal static BundleSuggestion Local(ModPackage package,List<BundleOption> draft)
        {
            var rows=Copy(draft);
            var notes=new List<string>();
            foreach(var siblings in rows.ToArray().GroupBy(r=>r.Parent))
            {
                var parent=rows.FirstOrDefault(r=>r.Id==siblings.Key);
                var parentComponent=parent==null ? null : package.Find(parent.Id);
                // A neutral author folder can contain several families. Never subdivide an
                // exclusive group or a group the user already organized.
                if(parent!=null && IsGroup(package,parent) && (parent.Rule!="Original" ||
                    parent.Id.StartsWith(BundleLayout.GroupPrefix,StringComparison.Ordinal) || package.IsChoice(parentComponent))) continue;
                var leaves=siblings.Where(r=>!IsGroup(package,r) && r.Rule=="Original" &&
                    !Composer.IsBase(package.Find(r.Id)) && !rows.Any(n=>n.Parent==r.Id)).ToList();
                bool grouped=false;
                var batches=new List<KeyValuePair<BundleOption,bool>>();
                foreach(var category in Categories)
                {
                    var members=leaves.Where(r=>Classify(r.Name)==category).ToList();
                    if(members.Count<2) continue;
                    string description=String.Join("\n",members.Select(r=>package.Find(r.Id).Description)
                        .Concat(new[]{parentComponent==null ? "" : parentComponent.Description}).Distinct());
                    string subject=category.Subject+@"(?:s|\s+options?)?\b";
                    bool optional=Match(description,@"\b(?:at most|up to) one\s+"+subject);
                    bool required=Match(description,@"\b(?:choose|pick|select)\s+(?:exactly\s+)?one\s+"+subject);
                    if(Match(description,@"\b(?:optional\s+"+subject+"|"+subject+@"\s+(?:(?:is|are)\s+)?optional)")) required=false;
                    string rule=optional ? "Choose up to one" : required ? "Choose one" : "Choose any";
                    Group(rows,members,category.Name,rule);
                    var group=rows.First(r=>r.Id==members[0].Parent);
                    bool last=Match(description,@"\b"+subject+@"\s+last\b");
                    batches.Add(new KeyValuePair<BundleOption,bool>(group,last));
                    notes.Add(category.Name+" · "+(optional ? "author allows at most one" : required ? "author calls for one" : "review whether these can be combined")+(last ? ", select this last" : ""));
                    grouped=true;
                }
                foreach(var batch in batches.Where(b=>b.Value)) {rows.Remove(batch.Key); rows.Add(batch.Key);}
                // If every option already depends on the one real root, explicitly label it as required.
                if(grouped && parent!=null && !IsGroup(package,parent) && parent.Parent==null && parent.Rule=="Original" && rows.Count(r=>r.Parent==null)==1)
                    parent.Rule="Required";
            }
            return new BundleSuggestion {Items=rows,Changed=notes.Count>0,Note=notes.Count==0 ?
                "No clear new groups found. Your current layout is intact." : String.Join(". ",notes)+"."};
        }

    }
}
