// Herzensband - builds Herzensband.esp (ESL): the script quest and the rendezvous quest with its quest markers.
// Usage: EspBuilder <output folder>
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;

var outDir = args.Length > 0 ? args[0] : ".";
var key = ModKey.FromNameAndExtension("Herzensband.esp");
var mod = new SkyrimMod(key, SkyrimRelease.SkyrimSE);
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;   // ESL flag
mod.ModHeader.Author = "Claude";
mod.ModHeader.Description = "Herzensband - romance for OStim Standalone";
var sk = ModKey.FromNameAndExtension("Skyrim.esm");
var playerRef = new FormKey(sk, 0x000014);

ScriptEntry Script(string name) => new ScriptEntry { Name = name };

// ---- 0x800 HB_MainQuest: runs the scripts
var main = new Quest(new FormKey(key, 0x800), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_MainQuest",
    Priority = 50,
    Flags = Quest.Flag.StartGameEnabled | Quest.Flag.RunOnce,
    Type = Quest.TypeEnum.None,
};
main.Aliases.Add(new QuestAlias { ID = 0, Name = "Player", ForcedReference = new FormLinkNullable<IPlacedGetter>(playerRef), Flags = QuestAlias.Flag.AllowReserved });
main.Aliases.Add(new QuestAlias { ID = 1, Name = "GiftTarget", Flags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowDisabled });
main.VirtualMachineAdapter = new QuestAdapter
{
    Scripts = { Script("HB_Main") },
    Aliases =
    {
        new QuestFragmentAlias { Property = new ScriptObjectProperty { Object = main.ToLink<ISkyrimMajorRecordGetter>(), Alias = 0 }, Scripts = { Script("HB_PlayerAlias") } },
        new QuestFragmentAlias { Property = new ScriptObjectProperty { Object = main.ToLink<ISkyrimMajorRecordGetter>(), Alias = 1 }, Scripts = { Script("HB_GiftAlias") } },
    },
};
mod.Quests.Add(main);

// ---- 0x801 HB_MeetQuest: the arranged rendezvous, quest marker on the spot (and on the date)
var meet = new Quest(new FormKey(key, 0x801), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_MeetQuest",
    Name = "Rendezvous",
    Priority = 60,
    Flags = 0,
    Type = Quest.TypeEnum.Misc,
};
var flags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowDisabled | QuestAlias.Flag.StoresText;
var dateAlias = new QuestAlias { ID = 0, Name = "Date", Flags = flags };
meet.Aliases.Add(dateAlias);
meet.Aliases.Add(new QuestAlias { ID = 1, Name = "Spot", Flags = flags });
QuestObjective Obj(int index, string text, params int[] aliases)
{
    var o = new QuestObjective { Index = (ushort)index, DisplayText = text };
    foreach (var a in aliases) o.Targets.Add(new QuestObjectiveTarget { AliasID = a });
    return o;
}
meet.Objectives.Add(Obj(10, "Meet <Alias=Date> at the arranged place", 1));
meet.Objectives.Add(Obj(20, "Visit <Alias=Date> at home tonight", 1, 0));
mod.Quests.Add(meet);

// ---- AI packages: while she is in the Date alias, these override her normal schedule.
// HB_DateMode (global) picks one: 1 wait/sandbox at the spot, 2 follow the player, 3 sleep near the bed marker, 4 stay close at the spot (sit together)
using var skyrim = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(args.Length > 1 ? args[1] : @"C:\Steam\steamapps\common\Skyrim Special Edition\Data", "Skyrim.esm"), SkyrimRelease.SkyrimSE);
var vanilla = skyrim.Packages.ToDictionary(p => p.EditorID ?? "");

var modeG = new GlobalShort(new FormKey(key, 0x802), SkyrimRelease.SkyrimSE) { EditorID = "HB_DateMode", Data = 0 };
mod.Globals.Add(modeG);

// a small holding cell with two persistent markers the scripts move around (meeting spot, bed)
var cell = new Cell(new FormKey(key, 0x803), SkyrimRelease.SkyrimSE) { EditorID = "HB_HoldingCell", Name = "Heartbound", Flags = Cell.Flag.IsInteriorCell };
PlacedObject Marker(uint id, string ed, float x)
{
    var o = new PlacedObject(new FormKey(key, id), SkyrimRelease.SkyrimSE) { EditorID = ed, Base = new FormLinkNullable<IPlaceableObjectGetter>(new FormKey(sk, 0x00003B)) };
    o.MajorRecordFlagsRaw |= 0x400;   // persistent
    o.Placement = new Placement { Position = new Noggog.P3Float(x, 0, 0) };
    return o;
}
var spotMarker = Marker(0x804, "HB_SpotMarker", 0);
var bedMarker = Marker(0x805, "HB_BedMarker", 100);
cell.Persistent.Add(spotMarker);
cell.Persistent.Add(bedMarker);
// interior cell blocks: block = id % 10, sub block = (id / 10) % 10
mod.Cells.Records.Add(new CellBlock { BlockNumber = (int)(0x803 % 10), GroupType = GroupTypeEnum.InteriorCellBlock,
    SubBlocks = { new CellSubBlock { BlockNumber = (int)((0x803 / 10) % 10), GroupType = GroupTypeEnum.InteriorCellSubBlock, Cells = { cell } } } });

Condition ModeIs(int v)
{
    var d = new GetGlobalValueConditionData();
    d.Global.Link.SetTo(modeG.FormKey);
    return new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = v, Data = d };
}
Package Clone(string vanillaEd, uint id, string ed, int modeValue, Action<Package> edit)
{
    var p = (Package)vanilla[vanillaEd].Duplicate(new FormKey(key, id), (Mutagen.Bethesda.Plugins.Records.MajorRecord.TranslationMask?)null);
    p.EditorID = ed;
    p.Conditions.Clear();
    p.OwnerQuest.Clear();
    p.Conditions.Add(ModeIs(modeValue));
    p.OnBegin = null; p.OnEnd = null; p.OnChange = null;
    edit(p);
    mod.Packages.Add(p);
    return p;
}
void AtMarker(Package p, PlacedObject m, float radius)
{
    foreach (var k in p.Data.Keys.ToList())
        if (p.Data[k] is PackageDataLocation)
            p.Data[k] = new PackageDataLocation { Location = new LocationTargetRadius { Target = new LocationTarget { Link = new FormLink<IPlacedGetter>(m.FormKey) }, Radius = (uint)radius } };
}
var pkWait = Clone("WinterholdKraldarSandboxHome", 0x806, "HB_PkgWaitAtSpot", 1, p => AtMarker(p, spotMarker, 350));
var pkFollow = Clone("HowlSummonedWolfFollowPlayer", 0x807, "HB_PkgFollowPlayer", 2, p => { p.Data[1] = new PackageDataFloat { Data = 150 }; p.Data[2] = new PackageDataFloat { Data = 300 }; });
var pkSleep = Clone("DefaultSleepEditorLoc17x5", 0x808, "HB_PkgSleepNearBed", 3, p => { AtMarker(p, bedMarker, 400); p.ScheduleHour = -1; p.ScheduleDurationInMinutes = 0; });
var pkClose = Clone("WinterholdKraldarSandboxHome", 0x809, "HB_PkgStayClose", 4, p => AtMarker(p, spotMarker, 150));
foreach (var pk in new[] { pkWait, pkFollow, pkSleep, pkClose }) dateAlias.PackageData.Add(pk.ToLink());

// ---- 0x81A HB_ApproachQuest: someone who wants something from you walks up to you on her own (AI package, like a
// vanilla force-greet) - the script fills the alias, she comes until she stands in front of you, then the alias is cleared
var approachQ = new Quest(new FormKey(key, 0x81A), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_ApproachQuest",
    Name = "Heartbound approach",
    Priority = 100,   // her own mod's alias packages must not win while she comes over to you
    Flags = Quest.Flag.AllowRepeatedStages,
    Type = Quest.TypeEnum.None,
};
var comer = new QuestAlias { ID = 0, Name = "Comer", Flags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowDisabled };
var pkCome = (Package)vanilla["HowlSummonedWolfFollowPlayer"].Duplicate(new FormKey(key, 0x81B), (Mutagen.Bethesda.Plugins.Records.MajorRecord.TranslationMask?)null);
pkCome.EditorID = "HB_PkgComeToPlayer";
pkCome.Conditions.Clear();
pkCome.OwnerQuest.Clear();
pkCome.OnBegin = null; pkCome.OnEnd = null; pkCome.OnChange = null;
pkCome.Data[1] = new PackageDataFloat { Data = 70 };    // close enough to talk: stops about a pace in front of you
pkCome.Data[2] = new PackageDataFloat { Data = 110 };
mod.Packages.Add(pkCome);
comer.PackageData.Add(pkCome.ToLink());
approachQ.Aliases.Add(comer);
mod.Quests.Add(approachQ);

// ---- romantic gifts (Fable style). Vanilla models for now.
var giftKw = new Keyword(new FormKey(key, 0x816), SkyrimRelease.SkyrimSE) { EditorID = "HB_RomanticGift" };
mod.Keywords.Add(giftKw);
MiscItem Gift(uint id, string ed, string name, string model, uint value, float weight)
{
    var m = new MiscItem(new FormKey(key, id), SkyrimRelease.SkyrimSE)
    {
        EditorID = ed, Name = name, Model = new Model { File = model }, Value = value, Weight = weight,
        Keywords = new Noggog.ExtendedList<IFormLinkGetter<IKeywordGetter>> { giftKw.ToLink() },
    };
    mod.MiscItems.Add(m);
    return m;
}
Gift(0x810, "HB_GiftRose", "Red Rose", @"Plants\MountainFlower01Red.nif", 15, 0.1f);
Gift(0x811, "HB_GiftPralines", "Box of Honey Pralines", @"Clutter\Food\NuttyBread01.nif", 40, 0.3f);
Gift(0x813, "HB_GiftLoversRing", "Lover's Ring", @"Armor\AmuletsandRings\GoldRingGO.nif", 220, 0.1f);
Gift(0x814, "HB_GiftLocket", "Heart Locket", @"Armor\AmuletsandRings\SilverAmuletGO.nif", 120, 0.2f);
var letter = new Book(new FormKey(key, 0x812), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_GiftLoveLetter", Name = "Love Letter", Model = new Model { File = @"Clutter\Books\Note01.nif" }, Value = 5, Weight = 0.1f,
    InventoryArt = new FormLinkNullable<IStaticGetter>(new FormKey(sk, 0x097788)),
    BookText = "<p align='center'><font face='$HandwrittenFont' size='22'>My dearest,</font></p><br><font face='$HandwrittenFont'>I have tried to say it a hundred times, and every time the words ran away from me. So I am writing them down instead, where they cannot escape.<br><br>When you walk into a room, the room gets warmer. When you leave, I count the hours until you come back. I have faced draugr and dragons, and none of them frightened me as much as the thought that you might not feel the same.<br><br>So here it is, plain and simple: you have my heart. Keep it safe.<br><br><p align='right'>Yours, always</p></font>",
    Type = Book.BookType.NoteOrScroll,
    Keywords = new Noggog.ExtendedList<IFormLinkGetter<IKeywordGetter>> { giftKw.ToLink() },
};
mod.Books.Add(letter);

// ---- "About us..." in normal dialogue: opens Heartbound for this person
var branch = new DialogBranch(new FormKey(key, 0x817), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_AboutUsBranch", Category = DialogBranch.CategoryType.Player, Flags = DialogBranch.Flag.TopLevel,
};
branch.Quest.SetTo(main.FormKey);
var topic = new DialogTopic(new FormKey(key, 0x818), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_AboutUsTopic", Name = "About us...", Priority = 50,
    Category = DialogTopic.CategoryEnum.Topic, Subtype = DialogTopic.SubtypeEnum.Custom, SubtypeName = new RecordType("CUST"), Timestamp = 5072912,
};
topic.Branch.SetTo(branch.FormKey);
topic.Quest.SetTo(main.FormKey);
branch.StartingTopic.SetTo(topic.FormKey);
var info = new DialogResponses(new FormKey(key, 0x819), SkyrimRelease.SkyrimSE)
{
    Prompt = "About us...",
    FavorLevel = FavorLevel.None,
    Flags = new DialogResponseFlags { Flags = DialogResponses.Flag.Goodbye },
    VirtualMachineAdapter = new DialogResponsesAdapter
    {
        Scripts = { new ScriptEntry { Name = "HB_TIF_AboutUs" } },
        ScriptFragments = new ScriptFragments { FileName = "HB_TIF_AboutUs", OnEnd = new ScriptFragment { ScriptName = "HB_TIF_AboutUs", FragmentName = "Fragment_0" } },
    },
};
info.Responses.Add(new DialogResponse { Text = "Hm?", ResponseNumber = 1, Emotion = Emotion.Neutral, EmotionValue = 50 });
var notChild = new IsChildConditionData { RunOnType = Condition.RunOnType.Subject };
info.Conditions.Add(new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = 0, Data = notChild });
var isNpc = new HasKeywordConditionData { RunOnType = Condition.RunOnType.Subject };
isNpc.Keyword.Link.SetTo(new FormKey(sk, 0x013794));
info.Conditions.Add(new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = 1, Data = isNpc });
// (1.2.2) who gets "About us...": HB_AboutUsMode 0 everyone, 1 women only, 2 friends and above, 3 nobody (the DLL sets it from
// the setting). HB_StageFaction rank = Heartbound stage (the DLL keeps it). Skyrim reads conditions as AND of OR-groups:
// (mode 0 OR mode 2 OR female) AND (mode 0 OR mode 1 OR rank >= Friend) AND (mode != 3)
var aboutG = new GlobalShort(new FormKey(key, 0x970), SkyrimRelease.SkyrimSE) { EditorID = "HB_AboutUsMode", Data = 0 };
mod.Globals.Add(aboutG);
var stageF = new Faction(new FormKey(key, 0x971), SkyrimRelease.SkyrimSE) { EditorID = "HB_StageFaction", Name = "Heartbound stage" };
stageF.Ranks.Add(new Rank { Number = 0 }); for (uint i = 1; i <= 6; i++) stageF.Ranks.Add(new Rank { Number = i });
mod.Factions.Add(stageF);
Condition AboutIs(float v, CompareOperator op, bool or)
{
    var d = new GetGlobalValueConditionData(); d.Global.Link.SetTo(aboutG.FormKey);
    var c = new ConditionFloat { CompareOperator = op, ComparisonValue = v, Data = d }; if (or) c.Flags |= Condition.Flag.OR; return c;
}
var female = new GetIsSexConditionData { RunOnType = Condition.RunOnType.Subject, MaleFemaleGender = MaleFemaleGender.Female };
var rankD = new GetFactionRankConditionData { RunOnType = Condition.RunOnType.Subject }; rankD.Faction.Link.SetTo(stageF.FormKey);
info.Conditions.Add(AboutIs(0, CompareOperator.EqualTo, true));
info.Conditions.Add(AboutIs(2, CompareOperator.EqualTo, true));
info.Conditions.Add(new ConditionFloat { CompareOperator = CompareOperator.EqualTo, ComparisonValue = 1, Data = female });
info.Conditions.Add(AboutIs(0, CompareOperator.EqualTo, true));
info.Conditions.Add(AboutIs(1, CompareOperator.EqualTo, true));
info.Conditions.Add(new ConditionFloat { CompareOperator = CompareOperator.GreaterThanOrEqualTo, ComparisonValue = 2, Data = rankD });
info.Conditions.Add(AboutIs(3, CompareOperator.NotEqualTo, false));
topic.Responses.Add(info);
mod.DialogBranches.Add(branch);
mod.DialogTopics.Add(topic);

// ================================================================ Heartbound Life: "follow me" for anyone, "live with me" (own home AI)
// 0x900 quest, aliases 0-3 = followers, 10-17 = residents. Each resident slot has its own markers (house, bed, kitchen)
// and a job global (1 = she keeps her own work 8-16, then the home routine). Packages override her normal schedule.
var lifeQ = new Quest(new FormKey(key, 0x900), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_LifeQuest", Name = "Heartbound life",
    Flags = Quest.Flag.StartGameEnabled | Quest.Flag.AllowRepeatedStages, Type = Quest.TypeEnum.None, Priority = 60,
};
var followingF = new Faction(new FormKey(key, 0x901), SkyrimRelease.SkyrimSE) { EditorID = "HB_FollowingFaction", Name = "Heartbound following" };
mod.Factions.Add(followingF);
var aliasFlags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowDisabled;

Condition Cond(ConditionData d, CompareOperator op, float v, bool or = false)
{
    var c = new ConditionFloat { CompareOperator = op, ComparisonValue = v, Data = d };
    if (or) c.Flags |= Condition.Flag.OR;
    return c;
}
ConditionData Time() => new GetCurrentTimeConditionData();
ConditionData InFollowing() { var d = new GetInFactionConditionData(); d.Faction.Link.SetTo(followingF.FormKey); return d; }
ConditionData GlobalIs(GlobalShort g) { var d = new GetGlobalValueConditionData(); d.Global.Link.SetTo(g.FormKey); return d; }

Package CloneRaw(string vanillaEd, uint id, string ed)
{
    var p = (Package)vanilla[vanillaEd].Duplicate(new FormKey(key, id), (Mutagen.Bethesda.Plugins.Records.MajorRecord.TranslationMask?)null);
    p.EditorID = ed; p.Conditions.Clear(); p.OwnerQuest.Clear();
    p.OnBegin = null; p.OnEnd = null; p.OnChange = null;
    p.ScheduleHour = -1; p.ScheduleDurationInMinutes = 0;
    mod.Packages.Add(p);
    return p;
}

// follow: close behind you, like a companion - but she is no follower
var pkLifeFollow = CloneRaw("HowlSummonedWolfFollowPlayer", 0x902, "HB_PkgLifeFollow");
pkLifeFollow.Data[1] = new PackageDataFloat { Data = 180 };
pkLifeFollow.Data[2] = new PackageDataFloat { Data = 400 };
for (ushort i = 0; i < 4; i++)
{
    var fa = new QuestAlias { ID = i, Name = $"Follower{i}", Flags = aliasFlags };
    fa.PackageData.Add(pkLifeFollow.ToLink());
    lifeQ.Aliases.Add(fa);
}
for (int slot = 0; slot < 8; slot++)
{
    uint mb = (uint)(0x910 + slot * 4), pb = (uint)(0x930 + slot * 4);
    var mHouse = Marker(mb, $"HB_ResHouse{slot}", 200 + slot * 10);
    var mBed = Marker(mb + 1, $"HB_ResBed{slot}", 300 + slot * 10);
    var mKitchen = Marker(mb + 2, $"HB_ResKitchen{slot}", 400 + slot * 10);
    cell.Persistent.Add(mHouse); cell.Persistent.Add(mBed); cell.Persistent.Add(mKitchen);
    var job = new GlobalShort(new FormKey(key, mb + 3), SkyrimRelease.SkyrimSE) { EditorID = $"HB_ResJob{slot}", Data = 0 };
    mod.Globals.Add(job);
    // every home package: not while she follows you, and not during her working hours (8-16) if she keeps her job
    void Home(Package p)
    {
        p.Conditions.Add(Cond(InFollowing(), CompareOperator.EqualTo, 0));
        p.Conditions.Add(Cond(GlobalIs(job), CompareOperator.EqualTo, 0, true));
        p.Conditions.Add(Cond(Time(), CompareOperator.GreaterThanOrEqualTo, 16, true));
        p.Conditions.Add(Cond(Time(), CompareOperator.LessThan, 8));
    }
    // like My Home Is Your Home (vvvSleepPackage): Skyrim's Sleep template around the marker at the bed you showed her, 512,
    // weapons away. (The whole-house spouse variant let her pick any bed and wander the stairs all night.)
    var sleep = CloneRaw("DefaultSleepAnytimeNoLockNoWarn", pb, $"HB_PkgResSleep{slot}");
    AtMarker(sleep, mBed, 512);
    sleep.Flags |= Package.Flag.WeaponsUnequipped;
    Home(sleep);
    sleep.Conditions.Add(Cond(Time(), CompareOperator.GreaterThanOrEqualTo, 22, true));
    sleep.Conditions.Add(Cond(Time(), CompareOperator.LessThan, 6));
    var cookM = CloneRaw("DefaultSandboxEditorLocation256", pb + 1, $"HB_PkgResKitchenMorning{slot}");
    AtMarker(cookM, mKitchen, 350);
    Home(cookM);
    cookM.Conditions.Add(Cond(Time(), CompareOperator.GreaterThanOrEqualTo, 6));
    cookM.Conditions.Add(Cond(Time(), CompareOperator.LessThan, 8));
    var cookE = CloneRaw("DefaultSandboxEditorLocation256", pb + 2, $"HB_PkgResKitchenEvening{slot}");
    AtMarker(cookE, mKitchen, 350);
    Home(cookE);
    cookE.Conditions.Add(Cond(Time(), CompareOperator.GreaterThanOrEqualTo, 17));
    cookE.Conditions.Add(Cond(Time(), CompareOperator.LessThan, 19));
    var house = CloneRaw("DefaultSandboxEditorLocation1024", pb + 3, $"HB_PkgResHouse{slot}");
    AtMarker(house, mHouse, 4096);   // the whole house, like My Home Is Your Home's home sandbox: up, down, sitting, eating
    Home(house);
    var ra = new QuestAlias { ID = (uint)(10 + slot), Name = $"Resident{slot}", Flags = aliasFlags };
    foreach (var pk in new[] { sleep, cookM, cookE, house }) ra.PackageData.Add(pk.ToLink());
    lifeQ.Aliases.Add(ra);
}
mod.Quests.Add(lifeQ);

// ---- drink: Heartbound's own intoxication. The level is an ability with a keyworded effect -
// OAR conditions (Heartbound drunk animations) and the DLL both read it; the ability itself is the saved state.
var drunkAny = new Keyword(new FormKey(key, 0x950), SkyrimRelease.SkyrimSE) { EditorID = "HB_Drunk" };
mod.Keywords.Add(drunkAny);
string[] drunkNames = { "Tipsy", "Drunk", "Blind drunk" };
string[] drunkDesc = { "A warm glow. Everyone looks a little better.", "The room sways a little. So do you.", "You can barely stand. Tomorrow will hurt." };
for (uint i = 0; i < 3; i++)
{
    var kw = new Keyword(new FormKey(key, 0x951 + i), SkyrimRelease.SkyrimSE) { EditorID = $"HB_Drunk{i + 1}" };
    mod.Keywords.Add(kw);
    var me = new MagicEffect(new FormKey(key, 0x954 + i), SkyrimRelease.SkyrimSE)
    {
        EditorID = $"HB_DrunkEffect{i + 1}", Name = drunkNames[i], Description = drunkDesc[i],
        Archetype = new MagicEffectArchetype { Type = MagicEffectArchetype.TypeEnum.Script },
        CastType = CastType.ConstantEffect, TargetType = TargetType.Self,
        Keywords = new Noggog.ExtendedList<IFormLinkGetter<IKeywordGetter>> { drunkAny.ToLink(), kw.ToLink() },
    };
    mod.MagicEffects.Add(me);
    var sp = new Spell(new FormKey(key, 0x957 + i), SkyrimRelease.SkyrimSE)
    {
        EditorID = $"HB_DrunkAbility{i + 1}", Name = drunkNames[i],
        Type = SpellType.Ability, CastType = CastType.ConstantEffect, TargetType = TargetType.Self,
    };
    sp.Effects.Add(new Effect { BaseEffect = me.ToNullableLink(), Data = new EffectData { Magnitude = 0, Area = 0, Duration = 0 } });
    mod.Spells.Add(sp);
}

{   // throwing up: a short ability, only while it lasts (OAR swaps the idle)
    var kwV = new Keyword(new FormKey(key, 0x95A), SkyrimRelease.SkyrimSE) { EditorID = "HB_Vomit" };
    mod.Keywords.Add(kwV);
    var meV = new MagicEffect(new FormKey(key, 0x95B), SkyrimRelease.SkyrimSE)
    {
        EditorID = "HB_VomitEffect", Name = "Sick", Archetype = new MagicEffectArchetype { Type = MagicEffectArchetype.TypeEnum.Script },
        CastType = CastType.ConstantEffect, TargetType = TargetType.Self, Flags = MagicEffect.Flag.HideInUI,
        Keywords = new Noggog.ExtendedList<IFormLinkGetter<IKeywordGetter>> { kwV.ToLink() },
    };
    mod.MagicEffects.Add(meV);
    var spV = new Spell(new FormKey(key, 0x95C), SkyrimRelease.SkyrimSE) { EditorID = "HB_VomitAbility", Name = "Sick", Type = SpellType.Ability, CastType = CastType.ConstantEffect, TargetType = TargetType.Self };
    spV.Effects.Add(new Effect { BaseEffect = meV.ToNullableLink(), Data = new EffectData() });
    mod.Spells.Add(spV);
}

{   // 0x962-0x969 the spray when throwing up - like Animated Inebriation's barf spells, but our own records. They point at
    // Animated Inebriation's ORIGINAL loose files (installed separately, its plugin off): the projectile model and the choke sound.
    // The DLL casts it only when the model is really on disk - no file, no spray.
    string[] sexes = { "Female", "Male" };
    for (int i = 0; i < 2; i++)
    {
        var snd = new SoundDescriptor(new FormKey(key, (uint)(0x962 + i)), SkyrimRelease.SkyrimSE) 
        {   // a complete descriptor like the original's (no category / output model = null pointer at load: crash 17.12. 20:31)
            EditorID = $"HB_VomitSound{sexes[i]}",
            Category = new FormLinkNullable<ISoundCategoryGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x07F80B)),
            OutputModel = new FormLinkNullable<ISoundOutputModelGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0F1B12)),
            Type = SoundDescriptor.DescriptorType.Standard, LoopAndRumble = new SoundLoopAndRumble { Unknown = 1 },
            PercentFrequencyShift = new Noggog.Percent(0.04), PercentFrequencyVariance = new Noggog.Percent(0.01),
            StaticAttenuation = 3.52f, Priority = -128,
        };
        snd.SoundFiles.Add(new Mutagen.Bethesda.Plugins.Assets.AssetLink<Mutagen.Bethesda.Skyrim.Assets.SkyrimSoundAssetType>($"fx\\Animated Inebriation.esp\\npc\\human\\vomit\\{sexes[i].ToLower()} choke-vomit.wav"));
        mod.SoundDescriptors.Add(snd);
        var pr = new Projectile(new FormKey(key, (uint)(0x964 + i)), SkyrimRelease.SkyrimSE)
        {
            EditorID = $"HB_VomitSpray{sexes[i]}", Type = Projectile.TypeEnum.Flame,
            Model = new Model { File = "Magic01\\Vomitsprayprojectile01.nif" },
            Speed = i == 0 ? 18 : 20, Range = i == 0 ? 7 : 5, Gravity = 0,
            Flags = Projectile.Flag.PassThroughSmallTransparent | Projectile.Flag.DisableCombatAimCorrection,
            Sound = snd.ToNullableLink(), Name = "Vomit Spray",
            Explosion = new FormLinkNullable<IExplosionGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0247BE)),
            MuzzleFlash = new FormLinkNullable<ILightGetter>(),
            MuzzleFlashModel = "Effects\\BlueMagicWisp.nif", MuzzleFlashDuration = 3, FadeDuration = 10, ImpactForce = 1,
            CollisionRadius = 10, Lifetime = 3, RelaunchInterval = 0.1f, SoundLevel = 1,
            DecalData = new FormLinkNullable<ITextureSetGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0FA421)),
        };
        mod.Projectiles.Add(pr);
        var me = new MagicEffect(new FormKey(key, (uint)(0x966 + i)), SkyrimRelease.SkyrimSE)
        {
            EditorID = $"HB_VomitSprayEffect{sexes[i]}", Archetype = new MagicEffectArchetype { Type = MagicEffectArchetype.TypeEnum.Script },
            CastType = CastType.Concentration, TargetType = TargetType.Aimed, Projectile = pr.ToNullableLink(), Name = "Barf Effect",
            Flags = MagicEffect.Flag.HideInUI | MagicEffect.Flag.FXPersist | MagicEffect.Flag.NoDeathDispel | MagicEffect.Flag.GoryVisuals,
            HitShader = new FormLinkNullable<IEffectShaderGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x10CC64)), HitEffectArt = new FormLinkNullable<IArtObjectGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x1046CD)),
            ImpactData = new FormLinkNullable<IImpactDataSetGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x0FFF4B)), DualCastScale = 1, Description = "", Sounds = new Noggog.ExtendedList<MagicEffectSound>(),
        };
        mod.MagicEffects.Add(me);
        var sp = new Spell(new FormKey(key, (uint)(0x968 + i)), SkyrimRelease.SkyrimSE)
        {
            EditorID = $"HB_VomitSpray{sexes[i]}Spell", Type = SpellType.Voice, CastType = CastType.Concentration, TargetType = TargetType.Aimed,
            Name = "Barf", CastDuration = 2, EquipmentType = new FormLinkNullable<IEquipTypeGetter>(new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x013F44)),
        };
        sp.Effects.Add(new Effect { BaseEffect = me.ToNullableLink(), Data = new EffectData { Magnitude = 10, Duration = i == 0 ? 1 : 2 } });
        mod.Spells.Add(sp);
    }
}

// ---- 0x961 standing still for a conversation (a real package built on Skyrim's DoNothing template - the template itself does nothing as an override)
var pkStill = CloneRaw("MQ105DoNothing", 0x961, "HB_PkgStill");

// ---- 0x960 the Mod Configuration Menu page (SkyUI): the keys that open Heartbound
var mcmQ = new Quest(new FormKey(key, 0x960), SkyrimRelease.SkyrimSE)
{
    EditorID = "HB_MCMQuest", Priority = 0, Flags = Quest.Flag.StartGameEnabled, Type = Quest.TypeEnum.None,
};
mcmQ.Aliases.Add(new QuestAlias { ID = 0, Name = "PlayerAlias", ForcedReference = new FormLinkNullable<IPlacedGetter>(playerRef), Flags = QuestAlias.Flag.AllowReserved });
mcmQ.VirtualMachineAdapter = new QuestAdapter
{
    Scripts = { Script("HB_MCM") },
    Aliases = { new QuestFragmentAlias { Property = new ScriptObjectProperty { Object = mcmQ.ToLink<ISkyrimMajorRecordGetter>(), Alias = 0 }, Scripts = { Script("SKI_PlayerLoadGameAlias") } } },
};
mod.Quests.Add(mcmQ);

mod.ModHeader.Stats.NextFormID = 0x972;
// (1.2.1) header 1.70, not Mutagen's default 1.71: Skyrim 1.5.97 and 1.6 before 1.6.1130 skip 1.71 plugins without BEES
// (Nexus: infinite loading screen with Legende). Safe here - every own FormID is 0x800 or higher.
mod.ModHeader.Stats.Version = 1.7f;
var outPath = Path.Combine(outDir, "Herzensband.esp");
mod.WriteToBinary(outPath);
Console.WriteLine($"wrote {outPath}");
