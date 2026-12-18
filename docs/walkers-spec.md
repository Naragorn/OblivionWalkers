# Oblivion Walkers - specification

Status: design, 2026-10-23. Nothing built. Decided by Nadi on 2026-10-23: the
features in section 4, the dead rise *as themselves* and only after a
configurable delay (4.1), the mod in its own folder now and its own repository
later.

## 1. What it is

A zombie apocalypse for Oblivion in the spirit of Zombie Walkers (Fallout 4,
v2.6) and 28 Days and a Bit 4 (Oblivion, 2010-2014), done where those two
could not go: in a native xOBSE plugin. Spawns become walkers, the fallen get
up, cities get besieged, and every piece has a switch.

It lives beside OBVR and does not need it. Two features need what only OBVR
knows: headshots only (4.10) the hit's place on the body, and the end by a
lost head (4.17) OBVR's cut. Without OBVR, 4.10 is off and 4.17 takes a
power attack's kill instead.

Why a plugin and not a script mod: both predecessors ran on scripts, and the
comment threads say what that cost. Zombie Walkers 2.6.3's resurrection
script was the mod's CTD source ("crashing right when a body was waking up",
Buffout logs pointing at the mod; the author dropped the feature in 3.0 as
"script intensive" and crash-prone). 28 Days' infected-NPC script left corpses
"running against walls" and flying off, with crashes at door breaches and in
interiors. A plugin acts in the engine's own frame, at the exact point a
thing is decided, and keeps its own bookkeeping outside the scripts' timing.

## 2. Engine facts this rests on

Read in Oblivion.exe 1.2.0.416 (Steam, SHA-256 74db8031...) with REA/Ghidra
and in xOBSE's sources on 2026-10-23, plus the harness runs named.

| Fact | Where | Status |
|---|---|---|
| Oblivion has one leveled-actor record, LVLC, for NPCs and creatures alike; each entry carries level, form and **count** | CS wiki Leveled Creature; `tools/esm-spawns.py` over Oblivion.esm: 682 lists, 8005 spawn points | read |
| The vanilla lists with a count above 1 are the deer and horse herds (LL0Deer100: doe x3, x2; LL0Horse100: x3, x2) | `artifacts/esm/summary.md` | read |
| A world spawn point with an entry of count above 1 spawns that many actors | `harness/spawn-count.txt`, 2026-10-23 15:29: 30 actors from the loaded grid's 16 leveled points, 18 deer where at most 16 points could yield deer, no directly placed actor there | **measured, honoured** - caveat: the harness save may carry spawns of an earlier visit to these cells, which the roster cannot tell apart; the clean proof is the plugin's own injection into LL0ZombieVariant at Hame |
| `TESLeveledList::CalcElement` = 0x0046CC70: chance none at +0xC, flags at +0xD (1 calc all levels, 2 calc each in count), RNG 0x0047DF80 modulo 100, recursion into nested lists; only two callers, both in the container variant 0x0046CDE0 | REA | read |
| The path "world reference with an LVLC base becomes an actor on cell load" uses another entry; not found | REA | open, not needed for the plan |
| `ResurrectActor` (console `resurrect`): table entry 0x00B0DEA0, opcode 0x108C, execute 0x00510150 = DynamicCast to Actor, then Actor's virtual at **vtable+0x20C** with (1, has3D, animate) | REA, bytes read by hand | read |
| The engine's resurrect on a corpse brings the same reference back alive: a placed bandit (00069AD1) killed by `killall` reads "1 loaded, 1 dead ... (dead 1)" and ten seconds after `<ref>.resurrect 1` "1 loaded, 0 dead" again; a reference-prefixed console line reaches the game through xOBSE's console interface (its answer is no success flag) | `harness/rise-baseline.txt`, 2026-10-23 16:48, PASS | **measured** |
| A native plugin registers for OnDeath/OnHit through `OBSEEventManagerInterface::RegisterEvent` | deepwiki xOBSE (PluginAPI.h) | read |
| Leveled-list edits by OBSE live for the session, not in the save | xOBSE docs | read |
| `CloneForm`: `CreateFormInstance` + `CopyFrom` + the created-base list; clones get mod index FF and are saved | xOBSE GameForms.cpp | read |
| TESNPC: race at +0xE4 (TESRaceForm, the pointer at +0xE8), hair +0x1C8, eyes +0x1D0, FaceGen on the NPC record; TESActorBaseData flags at base+0x24+4 (essential 0x2, respawn 0x8, no low-level processing 0x200) | xOBSE GameForms.h | read |
| `TESObjectREFR::baseForm` at +0x1C; xOBSE's SetBaseForm refuses actors | xOBSE | read, the reason open |
| PlaceAtMe actors stay in the save; DeleteReference refuses actors; dead actors of a reset cell go when it resets | CS wiki PlaceAtMe | read |
| Movement: `RunSpeed = WalkSpeed * (fMoveRunMult + fMoveRunAthleticsMult * athletics/100)`, creatures from `fMoveCreatureWalkMin/Max` | CS wiki Movement Game Settings | read |
| Oblivion gives no XP for kills; skills rise by use | the game | read |
| The actor process manager's four lists (high to low) through 0x00673A50(0x00B3BD00, level) | OBVR GameAddresses.h | read, in use |
| The plugin's Resurrect(1, has3D, 1) plays the get-up: the ragdolled bandit bent double with his hands at the floor under a second after the call, upright and walking 1.5 s later (pictures); the engine's dead flag flips at the call itself (12 ms), so the flag says nothing of the animation | `harness/rise-getup.txt` run 2, 2026-10-23 18:22 | **measured** |
| Only people rise: a Character reference (vtable 0x00A6FC9C) with an NPC_ base; creatures never. Of those, `OnlyPlayableRaces=1` (default) keeps Dremora, Golden Saints and the like down through TESRace's playable byte (+0x70, the race pointer at TESNPC+0xE8); the bandit's race 00000D43 reads playable | xOBSE GameForms.h; `rise-getup.txt` run 2 | read, in use |
| `<ref>.RemoveAllItems <the same ref>` - a container emptied into itself - loops the engine forever (the main thread at Oblivion.exe+58DF71, OBVR's watchdog); a placed actor's reference ID is not the next free one (the weapon dropped at a death takes IDs first) | `rise-creature-proof.txt` runs 1 and 2 | measured; the plugin never guesses a reference and never moves a container into itself |
| Resurrect(1, has3D=1, 1) keeps the actor's existing 3D: a race swapped on the base before the raise shows no new skin (`rise-zombie-race.txt` run 1); xOBSE's Update3D (Set3D(0), then the model loader's queue) on the risen reference builds him anew from the clone - a Redguard with Imperial skin four seconds later, his own face and gear (run 2, 19:54) | the runs' pictures | **measured**: the swap is visible after a rebuild; the plugin issues it after the get-up |
| xOBSE runs a plugin's co-save callbacks only when the plugin set an opcode base of its own (`SetOpcodeBase`; obse.log otherwise: "HandleSaveGame: plugin with default opcode base registered for serialization"); the plugin uses 0x2B00, free in github.com/llde/xOBSE/wiki/Registered-Opcodes-for-OBSE-Plugins on 2026-10-24 and 2026-11-03, requested as 0x2B00-0x2B0F in llde/xOBSE issue 263 (2026-11-03), registered by llde 2026-11-07 (the wiki list at our next release) | `rise-cosave.txt` runs 1 (no callback) and 2 (written, read, the walker up after the load) | **measured** |
| Walk-only by the HighProcess movement flags (+0x1FC, run 0x200 -> walk 0x100) written once a frame for every live walker, no hook (OBVR reroutes the setters for its slow approach and refuses foreign entries): with `[Zombies] Walk=1` the walker stayed at 31-65 units/s with 618 runs turned to walks; with Walk=0 the game's zombie ran in a burst at 196 units/s | `walker-speed.txt`, 2026-10-24 10:26 and 10:29 | **measured** |
| Every leveled creature list in memory is reachable through the engine's form table, NiTPointerMap<TESForm> at 0x00B0613C itself (LookupFormByID 0x0046B250 starts `mov ecx, 0x00B0613C`; bucket count +4, buckets +8, an entry {next, key, form}); a TESLevCreature's TESLeveledList sits at +0x24, its first ListEntry {data, next} inline at +0x28, ListData {level, pad, form, count}; an entry's form pointer rewritten to another list makes the engine resolve that list in its place | xOBSE GameTypes.cpp, GameForms.h, NiTypes.h; EXE bytes 2026-10-24; `spawn-replace.txt` and `spawn-replace-outdoors.txt` | read, **measured**: 122297 forms, 2623 lists with MOO and Ascension loaded, 4055 entries in 832 lists pointed at the walkers at the main menu, 36 more in 23 lists five seconds after the save loaded (a mod's script adds them at load) |
| TESCreature in 1.2: flags +0x28 (swims 0x10, flies 0x20, walks 0x40), AISettings +0x6C (aggression, then confidence +0x6D), health +0x84, the name string +0xA4, the script +0xC8, the type +0x104 (0 creature, 1 daedra, 2 undead) | xOBSE GameForms.h | read; the confidence offset **measured**: the deer (file aggression 100, confidence 0) read as harmless at runtime |
| A placed leveled list honours a nested entry's count: `player.placeatme 00084B2C 3` (LL0Goblin100) with every goblin replaced by WalkersZombieVariant (each walker at counts 1, 2, 3) gave 7 walkers in one run and 4 in the other, no goblin; at the engine's own spawn points (Tamriel -29,5, cells loaded fresh) 31 walkers stood where spawn-count read 6 wolves and 4 bear cubs, the deer and two MOO NPCs as before | `spawn-replace.txt` 2026-10-24 11:14 and 11:15, `spawn-replace-outdoors.txt` 11:17 | **measured** - this also settles spawn-count's caveat: those cells spawn fresh from the harness save |
| `SetDestroyed 1` on a dead actor keeps it from being activated: the console's `<corpse>.activate player` opened no container on a destroyed walker; on one not destroyed it opened the container menu | CS wiki SetDestroyed (cs.uesp.net/wiki/SetDestroyed: on an actor it "prevents the actor from being activated for conversation, looting, or pick pocketing"); `spawn-replace.txt` 11:14 (NoLoot=1) and 11:15 (NoLoot=0) | read, **measured** through the console's activate; the player's own activate key not run |
| The runtime keeps no editor IDs for races (xOBSE's GetEditorID: cells and quests only), so the plugin finds the ESP's race by load index: DataHandler (0x00B33A98) holds the loaded mods by runtime index at +0x8D4 (ModEntry::Data*, the file name at +0x1C) and their count at +0x8D0; the race is local ID 0x800 under that index | deepwiki xOBSE GameData.h | read, built (Rise.cpp FindZombieRace), to be run |
| The ESP file: record header type/size/flags/formID/vcs, GRUP with the size including its header, TES4 data HEDR(1.0f, records, next ID) CNAM SNAM MAST DATA; a new record's mod index is the count of masters | DLCShiveringIsles.esp and Oblivion.esm bytes, UESP TES4 page | read, `tools/esp-write.py` writes and re-reads it |
| The engine's frame seconds (0x00B33E9C) summed to 10.0 s in about 12 s of wall clock during a harness run with picture captures: AfterSeconds is engine time, a little slower than the wall | `rise-getup.txt` runs 1 and 2 | measured, cause not pinned (captures or a capped delta) |
| The console's resurrect, byte by byte: `cmp [animate],1; sete al; cmp [actor+0x3C],0; setne cl; push eax; push ecx; push 1; call [vtbl+0x20C]` - Actor::Resurrect(1, has3D, animate), xOBSE names it `Resurrect(UInt32, UInt8, bool)` with the comment that animate=1 takes the bhkProxyController and 0 recreates the processes | REA 0x005101A8, xOBSE GameObjects.h | read, the plugin calls it the same way |
| xOBSE's task queue (`kInterface_Tasks` = 8): a task enqueued with EnqueueTask runs once every main-loop pass until RemoveTask - the plugin's frame tick, no engine byte patched | deepwiki xOBSE TaskManager::Run | read, in use |
| xOBSE's event manager (`kInterface_EventManager` = 10): `RegisterEvent("OnDeath", func, 0, 0, 0)`; the handler gets (arg0 the fallen reference, arg1 the killer or null, thisObj the fallen), cdecl, inside the death path on the main thread; nothing clears native handlers on a game load. **At the plugins' load RegisterEvent answers false**: EventManager::Init() runs in OBSE_Initialize after InstallPlugins, so the handler must be registered later - the plugin asks again from its frame tick until it is taken (run 1 of `rise-walker.txt`, 2026-10-23 17:41) | deepwiki xOBSE EventManager.cpp, obse.cpp; `rise-walker.txt` run 2, 2026-10-23 17:54 | read, in use; **measured**: the handler taken at the second frame tick, a console `killall` raises OnDeath with arg1 = 0 (no killer) and thisObj = 0, the DLL's Resurrect after 23.5 s stood the bandit up (the roster alive again, 91 units from the player) |
| TESNPC/TESCreature: TESActorBaseData at +0x24, its flags at +0x28 (female 1, essential 2, respawn 8, no low-level processing 0x200); 719 of Oblivion.esm's 2482 NPC_ records carry 0x200, the bandits among them (00069AD1: 00100290), most named people not | xOBSE GameForms.h; `tools/esm-spawns.py` module over the ACBS subrecord | read |
| `LookupFormByID` = 0x0046B250 (cdecl, the form ID), `CreateFormInstance` = 0x00447DF0 (the type byte), `TESForm::CopyFrom` is virtual **45** (vtable+0xB4, BaseFormComponent's four virtuals counted; a first reading as 33 was wrong and cost run 1 of `rise-walker-clone.txt`), `AddFormToDataHandler` 0x0044D950 on 0x00B33A98, `AddFormToCreatedBaseObjectsList` 0x00459800 on 0x00B33B00: xOBSE's CloneForm in that order; a clone's ID gets the FF index from the engine | deepwiki xOBSE GameAPI.cpp, GameForms.cpp | read, for the clone (4.1 step 3) |
| The clone path's conventions, byte by byte: CreateFormInstance 0x00447DF0 takes the type off the stack behind its SEH frame (cdecl); AddFormToDataHandler 0x0044D950 and AddFormToCreatedBaseObjectsList 0x00459800 take their object in ecx and the form on the stack, `ret 4` (thiscall) - as xOBSE calls them | REA; `rise-walker-clone.txt`, 2026-10-23 18:04 and 18:07 | read, **measured**: the clone made (CreateFormInstance hands out the FF ID itself: FF000BB1, FF000BB4), CopyFrom (0x00521ED0 for a TESNPC) copied the flags, the reference's base swapped on the corpse, the engine's Resurrect stood him up on the clone - the roster alive with the clone's base |
| xOBSE's SetBaseForm refuses actors only through its own guard `!thisObj->IsActor()` in the command - no engine reason is given | deepwiki xOBSE Commands | read; the swap on a corpse followed by the resurrect **works** (`rise-walker-clone.txt`, 2026-10-23) |

## 3. Architecture

Three parts:

1. **`OblivionWalkers.esp`** - records only, no scripts, written by
   `tools/esp-write.py` from Oblivion.esm's own records (no Construction Set):
   today the Walker race for the risen (4.1, a copy of the Imperial race, local
   ID 0x800, the look to follow); later the walker creatures (own copies of the
   zombie records with their own animation folder, 4.4), factions, the Black
   Horse Courier editions (4.8), the scenario globals.
2. **`OblivionWalkers.dll`** (xOBSE plugin) - everything that happens at
   runtime: list injection, the death watch, raising, speed, health, loot,
   fame, hordes, sieges, scenarios, the INI.
3. **`OblivionWalkers.ini`** - every switch, read at start and on change
   (hot reload every few seconds, as OBVR's ReloadGate does).

**ESL** (Nadi, 2026-10-28: "für den nexusmods release bieten wir beides: esl
als erstes mit requirements zu oblivionesl und als esp"; MOO and the other
mods' lookups not touched - "moo usw beachten wir aber nicht"): the same
records as an ESL-flagged ESP for OblivionESL (Nexus 56578; it needs xOBSE
22.13, and Cell Lookup Robustness because the ESP has a cell, the horde's
holding cell with its markers and guard pool). `tools/esp-write.py --esl`
sets the header flag 0x200 (the TES4Edit custom build's; OblivionESL also
takes 0x80000, ESLHooks.cpp) - one byte differs from the plain ESP. No
compacting: every local ID already lies in 0x800..0xFFF (0x800..0x952,
~340 records of the 2048 allowed); the script refuses an ID past 0xFFF.
The DLL keeps the ESP's place as the base of its IDs (`RiseLogic.h`
`EspFormId`, `IsEspForm`, `FindEspBase`): OblivionESL's export
`ESL_GetFormIDBase` first (0xFE | light index << 12), else the mod index <<
24. The co-save's references resolve through xOBSE's ResolveRefID, which
OblivionESL hooks for light plugins. Not the same for a save: a save made
with the plain ESP loses its walkers and guard references under the ESL
variant and the other way round (OblivionESL's own warning). Nadi,
2026-10-28: "A" - the release says a switch keeps the game but loses the
walkers already risen and what they carry (the spawned ones come again
with the cells' resets). Run 2026-10-28 09:06 (`harness/esl-check.txt`,
PASS, Linux with the Windows mod list): the ESP found as light plugin 0
(FE000000), 64 walkers, the grab idles, the spawn lists, horde, guards,
news, LINK's 66 variables written, the test grab. Not seen: LINK's menu, a
save carried over.

Save discipline: nothing the plugin does at start goes into the save. List
injection is redone every session (the engine keeps lists in memory only).
What *must* persist (who is waiting to rise, the scenario's state, the city
populations) goes into the OBSE co-save through the serialization interface,
with RefIDs resolved on load.

Harness: OBVR's hand script harness runs the scenarios in `harness/`; since
2026-10-23 every mark writes a `HandScript: actors` line (everyone loaded,
by base form, alive and dead) and `{actor}` names the nearest actor in a
console line. The Walkers plugin writes its own `Walkers:` log lines the
scenarios `expect`.

## 4. Features

Costs: cheap / small / medium / large / huge, with the reason. Each feature
names its setting, what it does, how, what it costs, and how it is tested.

### 4.1 The dead rise - `[Rise] Enabled=1`, `AfterSeconds=20`, `JitterSeconds=10`, `ChancePercent=100`, `OnlyInfected=0`, `OnlyGeneric=1`, `OnlyPlayableRaces=1`, `OnlyHumans=0`, `CloneBase=0` (proof switch, to become 1), `ZombieRace=1`, `LookAfterSeconds=3`

**Decided 2026-10-23 evening (Nadi): the fallen rises as the game's own zombie
creature, not as himself with a zombie race.** At the rise the corpse is swapped
for a Walker creature (a copy of CreatureZombie1..4, the records 4.6 uses too)
at its spot: the zombie placed and dropped dead there, the corpse's inventory
moved over, the corpse disabled (out of the world, a record left in the save
until the cell resets - the engine deletes no actor), then the zombie raised
with the engine's Resurrect(1, has3D, animate=1) so it gets up where the man
fell. Gained: the zombie's look, shamble, groans, claws and hostility for free,
no factions, combat style or walk to rebuild on a person, one set of Walker
records for 4.1 and 4.6. Lost: his face, clothes and name. The race path below
stays measured and built behind `CloneBase` as the fallback.

**Twenty looks** (Nadi, 2026-10-27: "gibts noch andere zombie modelle?
brauchen mer diversität an zombies" - "go A"): every zombie of Oblivion.esm
is one skeleton (Creatures\Zombie\Skeleton.NIF) with body parts (NIFZ):
hair, head, arms, hands, legs and torso halves, each as 01 or 02, and a neck
plug for the headless. Its CREA records wear twenty different part sets
(read 2026-10-27); the walkers were four of them (CreatureZombie1..4). Since
2026-10-27 the ESP has the other sixteen too, at 0x90E..0x91D
(`tools/esp-write.py` PART_DONORS, `RiseLogic.h` kWalkerLocalIds): each is
CreatureZombie1, 2 or 3 - the one missing the same arm, whose animations
(KFFZ), bound (MODB, MODT) and arm flags fit - with the donor's parts, and
No Head (ACBS 0x8000, UESP Tes4Mod:Mod_File_Format/CREA) where no head is
among them; five are headless. The stats stay one; the spawns' variant list
holds each walker ten times (200 entries), the risen draw one of the twenty,
the speed spreads over twenty paces. 0x801..0x804 stay where they were, so a
save's walkers keep their base. Option C, the s6o6t zombie overhaul on
Nexus (55729), Nadi turned down (2026-10-27: "C ist schlecht").

**MOO's looks** (option B, Nadi 2026-10-27: "go"; one ESP, the race
zombies and MOO's default set, the risen by race): Maskar's Oblivion
Overhaul has its own zombie skeleton (MOO\zombie\skeleton.nif) with 46 part
sets (read off its ESP 2026-10-27): its default 8, Argonian 10, Orc 10, High
Elf 8, Dark Elf 8 (normal, headless and dread), 2 burning. The ESP has 44 of
them at 0x91E..0x949 (`src/WalkerLooks.h`, `tools/esp-write.py` MOO_DONORS;
the burning two not chosen), built as the sixteen above but with the donor's
skeleton, bound, textures, parts and animations (MODL, MODB, MODT, NIFZ,
KFFZ). They name mesh paths only, no MOO form, so the ESP has no MOO master
(deviation from the first plan of a second ESP with MOO as master, put to
Nadi and chosen 2026-10-27: no load order to change, no missing-master
start without MOO). Their meshes come with MOO's archives, so the plugin
uses them only with MOO's ESP in the load order (`FindMoo`):
- **The risen by race** (`RiseCandidates`): a fallen Argonian (00023FE9),
  Orc (000191C0), High Elf (00019204) or Dark Elf (000191C1) rises as one
  of his race's looks; everyone else as one of the vanilla twenty or MOO's
  default eight. Without MOO, or none of a race's looks found: the vanilla
  ones. The rise's log line names the race, the walker and how many looks
  it was drawn from.
- **The spawns** draw from all 64, each walker of a spawn on its own
  (since 2026-10-27, Nadi: "wenn 10 walker auf einmal spawnen dann ist es
  immer der selbe typ ... es sollten 10 unterschiedliche sein"): the variant
  list holds ten count slots, each the any-walker list WalkersAnyWalker
  (0x94A) at a count 1..10; that list holds the vanilla twenty first, then
  MOO's 44, a walker with a head twice, a headless one once (103 entries),
  and carries LVLF bit 2, "calculate for each item in count", so the engine
  draws it anew for each walker of the count (CalcItemForContainer
  0x0046CDE0, read with REA; `spawn-mixed.txt` 15:37: four placements of
  4, 4, 6, 3 walkers, all different looks - before, 14:41, one look each).
  Without MOO the plugin cuts the any-walker list before its first MOO entry
  (`TrimAnyWalkerForMoo`, one link), so it is the 35 vanilla entries.
- **Pace** spreads over the families (`SpeedSlot`: record i takes slot
  i x 37 mod 64), so no race is all fast or all slow.
- **Headless half as often** (Nadi, 2026-10-27: "ja"): 25 of the 64 have no
  head (5 vanilla, 20 of MOO's "Zombie2" and "SummonZombie2" sets), which
  alike would have made two spawns in five headless. A headless walker
  stands once in the any-walker list, one with a head twice
  (`AnyWalkerTimes`), and among the risen's candidates the same
  (`RiseCandidates`). With MOO 25 of 103 entries are headless (about one
  walker in four), without it 5 of 35 (one in seven). 4.17's rule (no
  headless with DieOnlyBeheaded) reads the same flag.
- **Does MOO replace the vanilla zombies?** No (read 2026-10-27): MOO's ESP
  overrides none of Oblivion.esm's zombie records, and its archives hold no
  file under meshes\creatures\zombie or textures\creatures\zombie - all
  168 zombie meshes and 38 textures are under its own moo\zombie folders.
  It adds zombies of its own (on its skeleton) to the leveled lists; those
  the spawn replacement turns into walkers like any other (the
  `Spawns: Zombie [Maskar's Oblivion Overhaul.esp ...] - walkers` lines). A
  loose Data\meshes\creatures\zombie\skeleton.nif of 2026-10-23 in both
  installs is from a mod not traced here; it is the skeleton, not a look.
Not built: MOO's burning zombies, draugr, ghouls and mummies (other
skeletons). Cost medium (as rated); test `WalkerLooksTest` (the table, the
races, who rises as what with and without MOO, which entries the list
keeps), `SpeedSlot` in `ReplaceLogicTest`, harness `rise-moo-races.txt`.

What (the race path, built and measured, kept as the fallback): a fallen
person of a playable race (men, mer, beast folk; `OnlyPlayableRaces=0` takes
Dremora and the Isles' Saints and Seducers too; `OnlyHumans=1` narrows to the
four human races, Nadi's extra option of 2026-10-23, off by default; creatures
never) gets up as a zombie *as himself*:
same face, same body, same inventory, grey skin, "Zombie" for a name, hostile
to the living, slow. Not a spawn beside the corpse (decided 2026-10-23). After
the delay, not at the death.

How, in order:
1. OnDeath (native callback): if the actor is an NPC, not essential, matches
   the filters (`OnlyGeneric`: the base carries the no-low-level-processing
   flag 0x200, which leveled-list NPCs must; `OnlyInfected`: the Zombie Rot
   disease is on him, 4.14), roll `ChancePercent`, then put the reference on
   the waiting list with a time: `AfterSeconds` plus a random share of
   `JitterSeconds`. The death itself runs untouched: ragdoll, loot drop, quest
   counters. Nothing is touched in the frame of the death - that was Zombie
   Walkers' crash.
2. A per-frame tick counts real seconds for every waiting reference whose
   cell is loaded (3D present). Leaving the cell freezes the clock; it runs on
   at the next visit, so the getting-up is always in view and never off-screen.
3. Rise: clone the base (the engine's own clone path as xOBSE's CloneForm
   does it), on the clone set the race to the ESP's zombie race, the name
   (4.2), the factions (zombie faction, friendly to zombies), aggression 100,
   the combat style (no spells, no bows), the speed (4.4), the health (4.5);
   point the reference's base (+0x1C) at the clone; call Actor's virtual at
   vtable+0x20C with (1, has3D, animate=1) - the engine plays the get-up on the
   old model (it keeps the 3D it has); `LookAfterSeconds` (3) later the plugin
   has xOBSE's Update3D build him anew from the clone, and the race shows
   (measured 2026-10-23, `rise-zombie-race.txt`). Built: the clone, the race
   from the ESP, the rebuild; open: the zombie look itself (textures), name,
   factions, aggression, combat style, speed and health on the clone.
4. "Already a zombie": the base's race is the zombie race. No co-save needed
   for that; the waiting list with its clocks goes to the co-save.

Why the clone and not the ESP's own base records: a raised bandit must keep
his face; FaceGen lives on the NPC record, so the record that carries his
face must be the one the reference points at. Cost of the clone: one created
base record per risen zombie, in the save. Cap it: `[Rise] MostAlive=60`;
above the cap nobody new rises until one is cut down. Whether a clone can be
destroyed once its reference is gone (the engine's `Destroy`/`SetDeleted` on
created forms) is open; until measured, the cap is the control.

Essential NPCs only fall unconscious: no OnDeath, no rise. Quest NPCs are
kept out by `OnlyGeneric=1` (default); `0` raises everyone and is the
player's own risk.

Cost: **medium to large.** Resurrect is found; the clone path is readable in
xOBSE; the base swap on a corpse followed by the resurrect is measured and works
(2026-10-23, `rise-walker-clone.txt`: clone, swap, get-up, the roster alive
on the clone). The race swap's 3D rebuild (does the fallen NPC's head go on
the zombie race's body?) is the one unknown left, and needs the ESP's race. Harness:
`rise-baseline.txt` (the console's own resurrect: PASS 2026-10-23, the
corpse stood up alive as the same reference), then `rise-walker.txt` (the
plugin's rise, with the roster showing the clone base and the zombie race).

The swap's look (built 2026-10-25, Nadi 2026-10-24: "die zombies fallen an
deren stelle aus dem himmel auf den boden und stehen dann auf. besser wäre:
zombie ersetzt direkt die leiche und steht dann auf"): the walker is made
unseen (SetActorAlpha 0) in the frame its model appears, moved onto the
corpse and killed; its ragdoll settles unseen while the corpse still lies.
DropSeconds later the two change places in one frame - the corpse disabled,
the walker shown (SetActorAlpha 1), the man's items on it - and after
`[Rise] LieSeconds` (1) it gets up. `rise-swap-look.txt` PASS 2026-10-25
09:24. The walker lies in its own ragdoll pose, not the corpse's, up to a
few dozen units off (58 in the run).

MatchCorpse (built 2026-10-25, Nadi: "bau A und B, default in ini B"): one
frame before the reveal the unseen walker's ragdoll bodies are laid into the
corpse's place (src/Pose.cpp, PoseLogic.h): 1 moves the whole walker so its
pelvis lies on the corpse's and turns it about the vertical to the corpse's
pelvis-to-head heading; 2 (then the default) lays each body on a bone the corpse has
too onto that bone's world transform, the rest as in 1. The Havok calls are
OBVR's (the wrapper's SetTranslationAndRotation, vtable +0xA0, inside the
Havok lock; velocities zeroed, the body woken) - the engine's own push
0x0089EAE0 hands it the node's world transform, read with REA 2026-10-25.
Harness 2026-10-25 09:49 (2) and 09:51 (1), both PASS: 13 and 16 bodies
found (one walker model has no left arm), 214 and 108 microseconds. The
pictures: with 2 the walker lies where the corpse lay and much like it
(s11), a second later in another pose (s12) - its joints pull the copied
pose, or the copy is off; with 1 its head seemed to point a quarter turn
off the corpse's. Neither settled: the log now gives the pelvis and head of
both before the pose, when shown and at the raise, for the next run. The
headset is to judge it.

The numbers (harness 2026-10-25 10:10 and 10:11, the log's pelvis and head):
- MatchCorpse=1: the turn read 55 degrees; when shown the walker's head lay
  exactly on the corpse's (245 -1423), and at the raise its pelvis lay 8
  units off the corpse's and it pointed 4 degrees off the corpse's heading -
  the placement holds.
- MatchCorpse=2: when shown the head lay exactly on the corpse's too, but by
  the raise (3 s on) the walker had turned 55 degrees off the corpse's
  heading, its head 32 units away - the copied pose does not hold. The likely
  cause (derived, not proven): each body took the human bone's world place,
  but the walker's bones are of other lengths, so the bodies stand off their
  own joints and the joints pull them together, turning the body. The fix in
  reach: lay the bones by the corpse's rotations along the walker's own bone
  lengths (forward kinematics from the pelvis - what retargeting does),
  small to medium. Not built.
- MatchCorpse=2 rebuilt by retargeting (76cd42c: the corpse's bone turns
  along the walker's own bone lengths, down from the pelvis), harness
  2026-10-25 10:19 and 10:21: when shown the head lay on the corpse's again
  (1 unit off), but by the raise the walker had turned 83 and 46 degrees off
  the corpse's heading, its pelvis 26 and 12 units off. So the bone lengths
  were not the cause, or not the only one. Next suspect (not proven): the
  zombie skeleton's bone axes differ from the human's, so a human bone's
  world turn put onto a zombie bone twists it against its joints. The
  cheapest step that settles it: log, for a few bones, the direction to the
  child bone in the bone's own axes on both skeletons - equal directions
  mean equal axes. If they differ, retarget by bone directions (axis-free)
  instead of turns.
- Run 2026-10-25 12:50 (e56ed2d, MatchCorpse=2): the axes agree. The child
  bone lies along the bone's own x on both skeletons (Spine to Spine1, Spine2
  to Neck, upper arm to forearm, thigh to calf: 1.00 0.00 0.00 on both); only
  pelvis to spine differs by some 20 degrees (the walker's 0.97 0.01 0.25,
  the corpse's 0.99 -0.01 -0.11). The roll about x is not covered by this
  test. The pose drifted again: 69 degrees off the corpse's heading by the
  raise, the pelvis 10 units off - the body turned about its pelvis. So the
  axes are not the cause; left as suspects (not proven): the zombie's joint
  limits and its limbs meeting the floor at other lengths. Default stays 1.
- "B dann A" built (fe9efd8, Nadi 2026-10-25): MatchCorpse=2 lays the pose,
  leaves it unseen `SettleSeconds` (1.5), then moves and turns the settled
  body onto the corpse's place, then shows it; the placement now goes by the
  lowest spine bone (it carries a body; the pelvis lags). Harness 2026-10-25
  12:59 (2) and 13:00 (1), one run each: with 2, 9 degrees and 9 units off
  the corpse at the raise - holds; with 1, 46 degrees and 18 units off - did
  not hold this time, where the run of 10:11 (pelvis-based) held at 4. So
  the drift varies from run to run in every mode. New suspect, from how the
  swap works (derived, not proven): the walker is moved onto the corpse and
  laid into its place while the corpse still lies there - both ragdolls
  collide, and the corpse's bodies push the walker's away as much as they
  overlap. That would explain all three modes drifting by different amounts.
  The cheapest step that settles it: one run with the corpse disabled at the
  pose instead of at the reveal (a test switch; it shows a gap in the
  picture) - if the drift goes, the fix is to take the corpse's collision out
  while it stays seen.
- HideCorpseAtPose runs (644f551, harness 2026-10-25 13:29 and 13:31): with
  1, 4 units and 9 degrees off at the raise; with 2, the pose alone still
  turned some 80 degrees while it settled - with no corpse to push it, so
  the pose's own drift is not the collision - and the placement after it
  ended 1 unit off the corpse's spine and head. So: the pose drifts by
  itself (its joints), which the settle-then-place absorbs; the corpse's
  collision spoils the placement by up to tens of units and degrees (the 46
  of 13:00, the 9 of 12:59). Both measured, one run each.
- fc46f62 (MatchCorpse=2 by default, the settled walker placed and shown in
  one frame), harness 2026-10-25 13:48: worse - while the pose settled on the
  corpse the two pushed each other: the corpse's head moved 50 units and rose
  20, the walker ended sitting on it (its head 80 units above the floor);
  placed and shown, it lay 26 units off and 35 high at the raise. The second
  run FAILed before the world (the script did not start in 240 s; SteamVR's
  compositor had aborted at 13:49:03 on a watchdog, the Performance
  session's report). So the corpse must not collide with the walker while it
  settles - the settle needs the corpse out of the walker's way, not just at
  the reveal. Unbuilt fix: keep the walker's bodies from colliding with the
  corpse's (Havok's collision filter, rb+0x30, the rule 0x008A7F70 - OBVR's
  GrabPhysics.h; whether two ragdolls can be kept apart by it is not read).
- Default back to 1 (Nadi, 2026-10-25: "ja mach beides" - back to 1 and read
  the filter): the place alone, 4 to 18 units and 4 to 46 degrees off in its
  runs, against 2's 26 units and sitting on the corpse. Neither live INI
  names MatchCorpse, so the DLL's default holds in both installs.
- The filter read (REA, 2026-10-25; ApartLogic.h has every step) and
  measured: both ragdolls are bipeds (layer 8), parts 1 to 16, not linked,
  one group each (harness 15:27: walker 0xCF, corpse 0xCD) - the rule
  0x008A7F70 lets two groups of bipeds collide, every pair. That run
  (MatchCorpse=1, the corpse lying on): pelvis 4 units off at the raise,
  but turned 77 degrees - the frame between the place and the reveal is
  enough for the overlapping bodies to push.
- KeepCorpseApart built (47e13a7, `[Rise] KeepCorpseApart`, off by
  default): from the frame the walker's model exists - before its drop onto
  the corpse - the corpse's bodies take the walker's group and part 0. By
  the rule, one group of bipeds goes to the bone table by part, and no bone
  row has bit 0, so walker and corpse never meet; with anyone else the
  corpse is decided as before (its layer kept). Written as the engine's own
  setters do (the word, then the wrapper's vtable +0x80 = 0x008B0060,
  updateCollisionFilterOnEntity), inside the Havok lock, and only when the
  rule's code is the game's own and the rule on the live tables says no
  pair meets. Asked again each frame until it takes.
- KeepCorpseApart runs (harness 2026-10-25, one walker each, numbers from
  the log: the corpse's spine and head at the pose against the walker's at
  the raise, artifacts/hand-script/rise-swap-look/<run>/OblivionWalkers.log).
  Every run: "16 ragdoll bodies moved into walker's collision group, part
  0" in under 90 us, the filter log then reads the corpse as 00CF0008
  beside the walker's 00CF0208 and so on - the move took. The pictures
  show no body through the floor.

  | Run | MatchCorpse | Pelvis off | Head off | Turned | The corpse, pose to reveal |
  |---|---|---|---|---|---|
  | 15:27 (apart off) | 1 | 4 | 56 | 77 degrees | - |
  | 18:04 | 1 | 7 | 2 | 9 degrees | did not move |
  | 18:08 | 1 | 16 | 46 | 81 degrees | did not move |
  | 18:06 | 2 | 4 | 10 | 18 degrees | 9 units |
  | 18:09 | 2 | 4 | 12 | 17 degrees | 6 units |

  So (measured): the two no longer push each other - the corpse lying on
  stays put, and with 2 the walker ends on the corpse's spot in both runs,
  where without it it sat on the corpse (13:48). With 1 the walker still
  turned some 80 degrees in one run of two while it lay seen, with nothing
  to push it - so 1 has a second cause the filter does not touch. Suspect
  (not proven): ragdoll bodies on nodes outside the bone list
  (Pose.cpp kBones) are not moved by the place, and their constraints yank
  the moved body round; with 2 the settle lets them follow before the small
  final move. The cheapest step that settles it: log every node of the
  walker's skeleton that carries a body. Open as well: the corpse moved 6
  to 9 units while the posed walker settled (seen, in its 1.5 s) - its own
  settling, or its bodies no longer meeting each other; not read.
- Defaults MatchCorpse=2 and KeepCorpseApart=1 (Nadi, 2026-10-25: "go").
  Harness 18:29 and 18:30 with the defaults: 8 and 13 units off, 14 and 8
  degrees; the corpse moved 15 and 7 units while the walker settled.
- The body census (18:29, every node of both skeletons asked for its body):
  the walker carries 17 bodies, the bone list named 16 - the one it missed
  is "Bip01 NonAccum" (filter 00CF0208: a biped, part 2, the hips' body on
  skeletons whose pelvis carries none); the corpse carries 18, missing
  "Bip01 NonAccum" and "SideWeapon" (00CF4008, switched off). So the place
  and the pose moved every body but the one at the hips, which stayed
  where the walker fell and pulled the rest round; and the corpse's two
  were left in its own group, so the walker still met them.
- Fixed (582b6cf, Pose.cpp BodiesOf): the swap and KeepCorpseApart take
  every body on the skeleton - the tree walked down from the reference's
  root, each node asked for its body - instead of the named list (kept for
  the census). Harness 18:34, 18:35, 18:37 (MatchCorpse=1) and 18:39,
  18:40 (MatchCorpse=2, the defaults), all PASS:

  | Run | MatchCorpse | Pelvis off | Head off | Turned | The pose's drift while settling | The corpse moved |
  |---|---|---|---|---|---|---|
  | 18:34 | 1 | 0 | 1 | 1 degree | - | 0 |
  | 18:35 | 1 | 0 | 0 | 0 degrees | - | 0 |
  | 18:37 | 1 | 1 | 1 | 2 degrees | - | 0 |
  | 18:39 | 2 | 0 | 1 | 1 degree | 2 degrees | 0 |
  | 18:40 | 2 | 0 | 1 | 1 degree | 5 degrees | 0 |

  Measured: the walker now lies where the corpse lay, to a unit and a
  degree, in both modes; the copied pose holds while it settles (2 and 5
  degrees, where it turned 46 to 83 before); the corpse lying on no longer
  moves. The pictures of 18:40 (s10, s12) show the walker in the corpse's
  place and much its pose. Derived: the two causes were the corpse's
  collision and the body at "Bip01 NonAccum" left behind - the "joint
  limits" and "bone axes" suspects above are dropped. Since the pose now
  holds, the settle (SettleSeconds 1.5) may no longer be needed - with 0
  the walker would show a frame after its pose; not run.
- SettleSeconds=0 by default (Nadi, 2026-10-25: "go"): the walker is laid
  into the corpse's pose and shown the next frame, no second placement.
  Harness 18:47 PASS: shown with its pelvis 1 unit off the corpse's (the
  pelvis node no longer lags - its body at NonAccum moves with the rest),
  1 unit and 3 degrees off at the raise, the corpse not moved; the pictures
  s09 (the corpse) and s11 (the walker) show the same body in the same
  pose. The second run (18:49) FAILed before the world - the harness's
  script did not start within 240 s, as at 13:49; nothing of the plugin
  ran. Harness 19:05 and 19:07 PASS: shown 0 and 1 unit off the corpse's
  pelvis, 2 units and 5 and 1 degrees off at the raise, the corpse not
  moved. Three runs: holds.
- Harness 19:54 (rise-swap-look, the defaults, OblivionFrameFixes newly in
  the plugin folder): shown 1 unit off the corpse, but 25 units and 26
  degrees off at the raise - the freshly laid pose moved while it lay
  seen for LieSeconds (3 s in the harness, 1 by default). So with
  SettleSeconds=0, one run of four slid visibly; the settle (1.5 s, unseen)
  absorbed that in both runs that had it. Derived: not FrameFixes (it
  changes how scripts find their variables; the swap reads none). Open:
  whether 0 stays the default - Nadi's call.
- SettleSeconds=1.5 by default again (Nadi, 2026-10-25: "ich will aber
  keine Lücke in der keine Leiche da ist und auch kein Walker der
  aufsteht"): the corpse lies seen while the walker settles unseen, and the
  two change places in one frame (RevealSwap: the corpse's Disable and the
  walker's SetActorAlpha 1 in the same call) - never a moment with neither.
  The harness's pictures are a second apart, so that one frame is read in
  the code, not seen. Harness 20:24 PASS: 1 unit and 1 degree off at the
  raise, the corpse not moved.
- **Open bug, fix built 2026-10-26, not yet heard** - "die walker machen
  bereits einen sound wenn sie unsichtbar spawenne das stört. der sound kann
  kommen aber erst wenn sie daliegen und aufstehen" (Nadi, Windows,
  2026-10-25 evening). Read with REA (SoundLogic.h has the addresses): the
  engine's death 0x006005F0 plays a creature's Death sound inside the call,
  drawn by TESCreature::GetSound 0x0051CEC0 from the walker's sound lists
  (CreatureZombie's, through its sound base); the swap kills the walker
  unseen through the console's Kill, so the groan came from an invisible
  body (derived - the recording that would prove it is still to be made).
  Built (bd94d82, then `[Rise] SoundAtGetUpPercent=60` on Nadi's word,
  621e75a): for that one Kill the death list's head is emptied and put
  back, so no sound is drawn; the sound it would have drawn is drawn just
  before and, at 60 in 100, played with the console's PlaySound3D on the
  walker when it gets up. `[Rise] HoldDeathSound=0` is the test switch
  that leaves the death sound to the engine (d82ff3d).
  Harness 2026-10-26 07:21, 07:36, 07:37 (held) and 07:41 (HoldDeathSound=0),
  all PASS: the log reads the walker's sound lists and the drawn sound
  000A655C each time, "its death list held back for the kill" and the
  PlaySound3D at the raise - so the data path is the read one (measured).
  Not heard: the game's audio recording (parec on its stream, aligned by the
  QPC ticks now in the swap's lines) stayed at the noise floor in every run,
  the bandit's death included - WirePlumber restores the stream
  "TES4: Oblivion" muted (`~/.local/state/wireplumber/stream-properties`,
  "mute":true), so a muted stream is all a recording gets. Whether the
  groan is gone at the unseen kill and comes at the raise is for an ear in
  the game (Nadi, Windows) - or a recording with the stream unmuted and
  routed to a null sink, which changes WirePlumber's saved state.
- Both: the pelvis node and the reference's position stay where the walker
  fell for a frame or more after the bodies moved (the pelvis carries no
  body on these skeletons); by the raise they have followed. Whether the
  mesh is seen stretched in those frames is not known.

### 4.2 Walkers by name - `[Zombies] RenameToWalker=1`, `Name=Walker`

What: every zombie, spawned or risen, is called "Walker" (or the name set).

How: the ESP's walker creatures carry the name; raised NPCs get it on their
clone (SetName on the clone's TESFullName). Vanilla zombies that other mods
place keep theirs unless `RenameVanilla=1`, which sets the name on the
vanilla zombie records at start (in memory, every session).

Built 2026-10-24 evening: at the first tick the plugin gives the four
walker records Name (RenameToWalker=0: "Zombie") through the engine's own
BSStringT_Set (0x004028D0, xOBSE GameTypes.cpp), and with RenameVanilla=1
every other creature's "Zombie" standing as a word (`RenamedZombie`):
Zombie, Headless Zombie, Dread Zombie - and quest ones too, "Zombie
Guardian" becomes "Walker Guardian". RenameVanilla defaults to 0. In memory
only, every session. `rename.txt` PASS 2026-10-24 21:31: the walker records
read "Walker", 153 records renamed with MOO loaded, each read back.

Cost: **cheap.** Records and one string write.

### 4.3 No skill gain from zombies - later, `[Zombies] NoSkillGain=1`

Oblivion has no kill XP; skills rise by use, so "no XP from zombie kills"
becomes: a blow on a zombie trains nothing (Blade, Blunt, Hand to Hand,
Marksman, Destruction and the armor skills through hits taken from one).
Nadi, 2026-10-23: keep it, build it later, as a toggle that is **on by
default**. On by default means a player who fights mostly walkers (the
OblivionCrisis and Horde scenarios) trains no combat skill through them;
that is the hard mode Nadi wants, and `0` gives the training back.

How: a hook on the engine's skill-use increment with the hit's target at
hand (the actor-value "skill use" path; entry point to be found with REA),
vetoed when the target or the attacker is a walker. Cost: **medium** - the
entry point is the unknown, the veto a few lines, the test a harness scenario
that reads the player's skill-use counters before and after blows on a
walker and on a bandit. Not in the first build (section 8, phase 4).

Read with REA 2026-10-27 (Nadi: "go A", then "auch klären ob VR Schläge
überhaupt skill üben"): the player's skill use is PlayerCharacter's virtual
at vtable+0x39C (0x00668C30: experience 0x00668B30, the raise 0x00668070),
read at 19 call sites. Those of a fight:
- **Armor of the hit** - in AttackHandling 0x005FEBF0 at 0x005FFC90: the
  hit actor (ESI, the target since 0x005FF005) uses Light (0x1B) or Heavy
  Armor (0x12); the attacker is EDI.
- **Block** - 0x005F5B70 (0x0F, "%.20s blocks %.0f%% of %.20s's blow!").
- **The weapon skill** - not in AttackHandling but in the attack update
  0x005FCAB0 at 0x005FD83C: `UseSkill(weapon skill via +0x21C, 0)`, EBX
  times. OBVR's hand-tracked strikes call AttackHandling directly
  (OBVR GameAddresses.h kAttackHandling), not the attack update - so,
  derived, **a VR swing trains no weapon skill at all**, only the armor of
  the one hit. `blade-body.txt` 16:50 fits: a swing went into the beggar and
  no Blade use came (the hook installed and logging blow skills) - one run;
  `skill-hits.txt` (an NPC's blows on the player) is to show the hook seeing
  uses at all.
- **Acrobatics** 0x005EFAE0, **magic** 0x00671620 and others.
xOBSE's OnHit comes through the engine's MarkEventList (its kMarkEvent
hook), which AttackHandling calls on the target's script events - likely
only for actors with a script (derived from xOBSE's EventManager via
deepwiki; no OnHit line came in four runs). So the hook reads the context
from the registers of the call site instead where it can (EDI at 0x005FFC90).

Built and run 2026-10-27 (`SkillLogic.h`, the naked `SkillUseStub` in the
player's vtable slot 0x00A73DA8 notes the caller's EDI): `skill-hits.txt`
20:47 - a bandit's blows on the armored player: "skill 12 use 0 (from
005FFCA4, the armor of a hit, the attacker FF000EDF) - trained", twelve
times; 20:51 - a walker's: "the attacker FF000EEA - HELD BACK", every time.
So the walker's hits on the player train no Heavy Armor, anyone else's do
(measured). OnHit came for the player as the hit actor (the "Hit:" lines,
with the same attacker as EDI). OBVR's hand-tracked strike calls
AttackHandling directly and no skill use (read in OBVR src/game/MeleeHits.cpp:
`AttackHandlingFn(kAttackHandling)(player, ..., actor)`, no call of the
skill slot) - so a VR strike trains no weapon skill at all (derived from
that and the engine's reading above; blade-body.txt 16:50, a swing in the
beggar, no Blade use).

Since 2026-10-27 evening (Nadi: "OBVR bekommt: VR-Schläge sollen Waffenskill
trainieren mit einer Möglichkeit, Records zu übergeben, die dies nicht tun
... du baust für die flat Leute ohne OBVR diese Option in Walkers"):
- **Block**: in 0x005F5B70 (thiscall, ECX kept in EBP the attacker, the
  blocker in ESI - its debug text "%.20s blocks %.0f%% of %.20s's blow!"
  names them so) the Block use returns to 0x005F5C0B; the stub notes EBP
  too, a walker attacker holds it back. Built, not yet run (the harness's
  left trigger did not block without hands, 21:44).
- **The weapon skill of a landed blow**: AttackHandling counts a landed hit
  on the attacker (0x005FF53D reads the count via +0x214, 0x005FF54B sets
  it +1 via +0x210, the target in ESI); the attack update trains the weapon
  skill that many times and resets the count; OBVR's strikes, since OBVR's
  `StrikesTrainSkills`, do the same after their AttackHandling. So the
  player's vtable slot 0x210 (0x00A73C1C, the engine's 0x0066B0D0) holds a
  stub that notes ESI: the call returning to 0x005FF54D with a walker there
  is not passed on - the hit is not counted, no weapon skill for it, flat
  and VR alike. Every other call (the resets) passes through. Seen in
  OBVR's runs of its `StrikesTrainSkills` (d776f25, OBVR-wt-holster
  artifacts/hand-script/skill-train/20261027-215211 and
  skill-train-walker/20261027-215327, this plugin's log read there): the
  beggar - "landed hit on FF000EE5 counted to 1 - counted", then "skill 0E
  use 0 ... - trained", four strikes; the walker 0x801 - "landed hit on
  FF000EE0 ... NOT COUNTED (a walker)", no Blade use. The flat attack (the
  attack update reading the same count) is not run: the harness's right
  trigger made no attack without hands (21:44, "0 attack actions
  begun"); it rests on the same counting site (read). The VR swings of
  blade-body and skill-walker no longer report "a swing went into someone"
  since OBVR's StrikeAtContact (they strike at the touch; OBVR's session).
- **OBVR's exceptions**: Walkers sends OBVR (xOBSE messaging, receiver
  "OBVR", type 0x58454B53) its 64 walker bases with NoSkillGain on, an empty
  list with it off, again on a LINK change. With OBVR d776f25 (its
  listener): "64 walker bases sent ... dispatched: 1", OBVR "Skill
  exceptions: 64 base(s) from OblivionWalkers".
- Corrected: OnHit does come for an unscripted target - the beggar's
  lines in skill-train read "the frame's hit this frame: FF000EE5 by
  00000014"; the earlier runs without OnHit lines landed no hit at all.


### 4.3b No Ultimate Leveling experience from walkers - `[Zombies] NoLevelingXP=1`

What (Nadi, 2026-10-27: "da ich ultimate leveling by maskar nutze: füge
eine option hinzu, dass für diese mod zombie kills keine erfahrung
bringen"): with Maskar's Ultimate Leveling's experience system, a walker's
death gives no experience.

How (built 2026-10-27, `LevelingLogic.h`), read in Ultimate Leveling.esp's
script sources: its OnDeath handler (ULVLOnDeathFunctionScript, set at
every game load while ini_leveling_system is 2) computes basexp * levelmod
* toughnessmod * share, the toughness modifier taking (3 * Confidence +
Aggression) / 400 of the dead at that moment, and gives experience only
"if ULVL.XPmod > 0". The plugin's own OnDeath handler sets a dead walker's
Confidence and Aggression to 0 (the console's SetAV), so the experience is
0 - none given, no "dies" message. **Deviation from this spec's own rule**
(4.1 step 1: nothing of the actor touched in the frame of the death, after
Zombie Walkers' crash), named: the value has to be there when Ultimate
Leveling's handler of the same event reads it. MOO's and Ultimate
Leveling's handlers touch the dead in that event too (a token given, one
removed). It rests on the plugin's handler running first: xOBSE calls an
event's handlers in the order they were set (deepwiki on llde/xOBSE,
EventManager's CallbackList), and the plugin sets its own at the main menu,
before Ultimate Leveling's at the game load - seen since. Harness
`leveling-no-xp.txt` 2026-10-27 16:23 PASS (Ultimate Leveling 1.9.5.2 from
Nadi's Windows install, activated in the Linux load order for the run
only): the walker killed by the player "Ultimate Leveling's XP 0 before, 0
after", the bandit "0 before, 38 after" - ULVL.XP read off its quest a
second after each kill (`QuestVars.cpp`).

Oblivion XP Update 4.5 too (Nadi, 2026-10-27: "auch für oblivion xp update
brauchen wir was"), the same switch: read in its ESP, OBXPfnOnDeath (set by
ObXPMainScript at the game load) gives a kill by the player baseXP times
bonusXP, bonusXP = the dead's base Health + Agility + Endurance +
Intelligence + Personality + Speed + Strength + Willpower over the
player's, times multXPKillBonus (1); the plugin sets the dead walker's eight
to 0. It still shows "Gained 0.00 XP. Killed Walker" - it has no check for
nothing gained, and its message buffer is a script array the plugin does
not touch. With multXPKillBonus 0 in its INI the bonus is 1 and walkers
give XP again (not a default). `leveling-no-xp.txt` 16:35 PASS with Oblivion
XP alone (its ESP, its Ini\Oblivion XP Settings.ini and strings, not its
menus, for the run only): the walker "currentXP 0.00 before, 0.00 after",
the bandit "0.00 before, 656.71 after".

### 4.4 Walkers walk - `[Zombies] Walk=1`, `SpeedMultiplier=1.0`, `SpeedRandomPercent=30`

What: zombies never run. They shamble, each at its own pace.

How (built 2026-10-24, 013709b): every frame, a run in a live walker's
HighProcess movement flags becomes a walk - no hook, so OBVR's slow approach
keeps its own (section 2). `Walk=0` leaves the vanilla zombies' bursts. The
first plan - an animation folder whose run is the walk - was not needed.

The pace (built 2026-10-24 evening): `SpeedMultiplier` and
`SpeedRandomPercent` set the Speed of the four walker records in memory at
the start (TESAttributes at +0x88 of TESActorBase, Speed at +0x90; xOBSE
GameForms.h), spread evenly from the percent under to the percent over the
multiplied pace (`WalkerSpeed`: 8, 11, 13, 16 at the defaults, the zombies'
own 12). Four paces, not one per walker: per reference the engine offers
SetActorValue, which the CS wiki says writes the base record anyway, and
ModActorValue, whose script modifier stays in the save for good. A creature
walks at fMoveCreatureWalkMin + (Max - Min) * Speed / 100 (5 and 300; the CS
wiki's Movement Game Settings) - Speed 12 is about 40 units a second.
Measured 2026-10-24 21:00 (`walker-speed.txt`, SpeedMultiplier=2,
SpeedRandomPercent=0): the records at 24, the risen walker at 69 to 106
units/s where the run of 10:26 read 31 to 65, at the player after about 10 s
where it took 24. The spread itself (four different paces) is in the log
line per record; not run with walkers of all four records side by side.
The feel of the paces (and whether the walk animation slides at the fast
end) is the headset's.

### 4.5 Zombie health - `[Zombies] HealthPercent=100`

What: 1 to 100 percent of the record's health. "Softie": 25 with more of them
(4.6).

How (built 2026-10-24): the plugin scales the health of the four walker
records at start (in memory, from the values they had; TESHealthForm +0x84)
- the risen and the spawned stand on those records. Not per reference, so
a save never carries a scaled value. The harness read the records' 80 at
100 percent; a run at another percent is not done.

Cost: **cheap.**

### 4.6 Spawn replacement - `[Replace] Bandits=1`, `Marauders=1`, `Necromancers=0`, `Conjurers=0`, `Vampires=0`, `Goblins=0`, `Animals=0`, `Daedra=0`, `Undead=0`, `ChancePercent=100`, `MinCount=1`, `MaxCount=3`

What: spawn points of the chosen kinds spawn walkers instead, one to three
of them.

How: list injection at start, every session. The plugin walks the LVLC
records by editor-ID family (`LL*Bandit*`, `LL*Marauder*`, `LL*Necromancer*`,
`LL*Conjurer*`, `LL*Vampire*`, `LL*Goblin*`, `LL*Wilderness*`/`LL*Beast*`
for animals, `LL*Daedra*`/`LL*Dremora*`, `LL*Undead*`/`LL*Tomb*` - the
families from `tools/esm-spawns.py`) and, per `ChancePercent`, replaces the
entries with walker entries of count `MinCount`..`MaxCount` (one entry per
count value, so the engine's own random pick gives the spread). The engine
then spawns them itself at its own spawn points: no new references of the
plugin's, no save bloat, the cell reset's respawn as always. Mods that add
their own lists are covered by the same family match; a `Lists=` line in the
INI names more.

Rests on the count measurement (`spawn-count.txt`). If a world spawn point
ignores the count, the fallback is the plugin spawning the extra ones beside
the first at cell load (references of its own, with a cap and cleanup).

Built 2026-10-24 differently from the family match above, on Nadi's word:
for now only creatures, no people, no harmless animals. The plugin walks
every leveled creature list in memory (the form table) at the main menu and
again five game seconds after each load; each creature an entry names gets
a line in the INI's `[ReplaceCreatures]` - `Name [Mod ID]=1` - written by the
plugin on first sight, 0 by default for harmless animals (a creature-type
animal with confidence 25 or less: deer, sheep, wild horses, cats, rabbits),
creatures that only swim (slaughterfish) and creatures with a script (a
quest or the arena may count on them), with the reason after the bracket.
An entry whose creature is on points at WalkersZombieVariant for the
session; the variant list holds every walker three times, the counts
written from `MinCount`/`MaxCount` (1, 2, 3 by default). `ChancePercent` and
the per-family switches are not built - the per-creature lines replace them.
With MOO and Ascension loaded: 1108 creatures, 938 of them walkers.
`spawn-replace.txt` and `spawn-replace-outdoors.txt` PASS (section 2).

Changed 2026-10-24 afternoon, on Nadi's word: every creature and person the
lists of Oblivion and the expansions can spawn is listed in the shipped
INI, 1 or 0; harmless animals and all people start at 0. People are now
list entries the plugin replaces too (an NPC_ entry - Oblivion's leveled
creature lists hold people, LL1BanditBossLvl100 holds nothing else), with
the note "person". `tools/ini-creatures.py` writes the section from
Oblivion.esm (Shivering Isles inside it), Knights.esp and the official
DLC*.esp, by the same rules as the plugin: 726 lines (249 on; 400 people, 63
scripted, 8 harmless animals, 6 swimmers off). Checked against the section
the plugin wrote in the run of 11:14: all 323 lines of those files it wrote
are identical in the tool's output; three more of the tool's are entries MOO
replaced in memory. A mod's creatures and people are appended by the plugin
at the first start with the mod, by the same rules (MOO's and Ascension's:
785 in that run). The variant list holds every walker ten times now, so
`MaxCount` goes to 10 with each count of 1..10 as likely; the default is
1 to 10 since the evening (Nadi), and HealthPercent 15. Scripted and swimming creatures stay at 0 - Nadi's word named
harmless animals and people, these two are mine, asked - Nadi kept them at 0
(2026-10-24 evening).

The INI kept as it is (built 2026-10-24 evening): the plugin puts its new
lines into the file itself, behind the section's last key line
(`InsertSectionLines`), written beside the INI and moved over it.
WritePrivateProfileSection had rewritten the whole file under Wine: blank
lines dropped, CRLF written, "; =0" joined to ";=0". Measured in the run of
20:47: the shipped INI a byte-for-byte prefix of the file after the plugin
appended 3329 + 15 lines of MOO and Ascension, its line feeds and blank
lines as they were. A person's log line names no creature type now: the
offset read for it is no field of a TESNPC (it read 84 and 192).

`MaxCount=10` measured (20:47): the variant list's counts read 1..10 for
each walker, the goblin list placed three times gave 15 walkers.

Open: quests that count kills of a creature without a script on it (by
GetDeadCount on its base) would never finish while it is a walker - none
known, none searched for; the Oblivion planes' daedra become walkers too,
which their INI lines switch off. A person turned on is a walker entry in a
list that otherwise spawns people: `spawn-replace-person.txt` PASS 20:49 -
the five Bandit Hedge Wizards set to 1, LL1BanditHedgeWizard placed three
times gave one walker and two other bandits (a Bandit Bowman, a Bandit:
in this load order the list holds more than the hedge wizards, at 0), no
hedge wizard.

Cost: **small** with the count working (the injection is bookkeeping over
records already in memory); **medium** on the fallback.

### 4.6a Replacement by category - `[ReplaceCategories] Skeletons=1` ... `KnightsOfOrder=0`, `[ReplaceExceptions]`

What (Nadi, 2026-10-29: "nicht jede eintrag einzeln mit 1 zu replacen
sondern in LINK ingame die kategorie enablen so wie F4 Zombie walkers. Also
1 für Skeletons und alle skeletons egal wie die im CS heissen werden
ersetzt"; option A, people too, "eig will ich sofort"): one switch per kind
of creature or person, in the INI and in LINK's menu, that takes every
record of that kind - the game's and every mod's, whatever it is called -
and takes at once when switched in LINK.

How (built 2026-10-29, `CategoryLogic.h`, `ReplaceLogic.h` `ReplaceOn`,
`Replace.cpp`):
- A creature's category is the last folder of its model (TESActorBase's
  TESModel at +0xAC, its path at +0xB0 - xOBSE GameForms.h), matched against
  a table of 34 creature categories; the dog's folder splits by type (undead:
  the skinned hounds, else wolves and dogs). A person's is the first of 11
  categories one of its factions (TESActorBaseData's list inline at +0x3C)
  is an Oblivion.esm faction of: Vampires before the cults, Necromancers
  before Conjurers.
- Read in Oblivion.esm (`tools/esm-spawns.py`, 2026-10-29): the leveled
  lists spawn from 39 model folders, each with its category (one test runs
  them all); every skeleton - Skeleton, Champion, Guardian, Hero, Bregor the
  Cremator - is `Creatures\Skeleton\`; 381 people, a vampire's class one of
  some twenty, but every vampire in VampireFaction 033F53. In MOO's ESP the
  same holds: `MOO\Skeleton\` (51), `MOO\Zombie\` (102), `MOO\Goblin\`, and
  its people in the game's factions (703 vampires, 229 bandits, 320 cult
  mages in both cults). MOO itself tells its zombies by the path `\Zombie\`.
  Over Oblivion.esm, Knights and the DLCs (`tools/ini-creatures.py`): 692 of
  the 726 records take a category; 34 people stay without one (Bruma
  Militia, the Turnkeys, Fort Ontus' mages, the Vitharn ghosts, Mehrunes
  Razor's Drothmeri and laborers).
- What an entry points at (`ReplaceOn`): `[Replace] Enabled=0` keeps all;
  an exception line decides over all else; a category decides for its own,
  but never turns a creature with a script or one that only swims (as the
  lines kept them); `[ReplaceCreatures]` decides only for one without a
  category, and only those get a new line there - a categorized one's line
  counts for nothing. The shipped section is cut to the 34.
- The defaults keep what the lines did: creature categories on but the
  tame animals (deer, sheep, wild horses) and the slaughterfish, people
  off. One record changes: the Goblin Rat Farmer (the goblin's model,
  confidence 25 or less, a "harmless animal" before) becomes a walker with
  Goblins=1.
- At once: every pass remembers what each entry (its ListData) named
  before it pointed at the walkers, and points every entry as the settings
  say now - at the walkers or back at its own. A change of `Enabled` or a
  category in LINK runs a pass (`LinkEffect::Spawns`); the main menu and
  five seconds after a load run one as before. An extra entry (4.13) named
  nothing of its own and stays; `ExtraPercent` still takes at the next
  start. Spawns already standing stay until their cell resets - the lists
  decide only what spawns next.
- LINK: 45 toggles from index 68 under two headers, "ini_cat_<key>",
  version 7 (a save of 6 takes the plugin INI's values once more).

Test: `CategoryLogicTest` (the folder, the match, every vanilla folder,
the factions and their order, the table and its defaults, every flow of
`ReplaceOn`), `LinkLogicTest` (the toggles, their order, effect and the
version), `ReplaceLogicTest` (a comment that reads like a line is none).
Harness `spawn-category.txt` (Goblins on, then off through the quest
variable: walkers, then goblins) - written, not run yet.

Open: not run in the game. A mod's own folder (MOO's harpies, draugr,
mummies, ghouls) or own faction is no category: its line decides, as
before.

Cost: **medium** (as rated): the table and decision new and unit-tested,
the engine reads two offsets of xOBSE's layout, the pass reused.


### 4.6c The bosses stay - `[Replace] KeepBosses=1`, `BossListWords`, `BossActorWords`, `[ReplaceKeepLists]` (Nadi, 2026-11-16: "ja A bauen"; built 2026-11-16)

The question (Nadi): how do the walkers and the Daedra not take the place of
the bosses of the game, Ascension and MOO? The replacement points entries of
leveled lists at the walkers or the Daedra; a dungeon's boss comes out of a
boss list (LL1GoblinBossLvl100) and was replaced like any goblin.

Read off Nadi's Linux files 2026-11-16: the bosses' lists say so in their
editor IDs - Oblivion.esm 59 of 682 lists with "Boss", MOO 325 of 1894,
Ascension 13 of 271 (overrides of the game's; its 28 new lists are packs,
"...Group100"; it adds one creature and no boss, its INI no boss feature,
its 243 overrides change levels in 165 lists and flags in 18, and none puts
a boss-only form into an ordinary list). MOO names bosses also Champion (22
lists), Leader (8) and Lord (4); its "Hard" (23) are harder common foes,
"High" (28) the High Elves and the Highlands. 384 boss lists hold 926 direct
entries; 39 lists inside boss lists are also inside ordinary ones
(LL0Skeleton100, LL0Wraith100, MOO's wisps).

Built: the game keeps no editor IDs of lists in memory, so the plugin reads
them off the loaded plugin files once, at the first pass of the replacement
(`PluginScanLogic.h`, `Replace.cpp ScanBosses`): each file's masters, its
LVLC, CREA and NPC_ groups, every other group passed over by its size; a
file's form IDs turned into the game's by the masters' load order. A list
whose name holds one of `BossListWords` (Boss, Champion, Leader, Lord, Chief)
keeps all its entries (`ReplaceInList`'s `bossList`, no extra entries
either); `[ReplaceKeepLists]` (`Name [Mod.esp 0340BA]=1|0`) decides over the
name. A creature whose name holds one of `BossActorWords` (Boss) stays
itself everywhere unless its `[ReplaceExceptions]` line says 1 (a Minotaur
Lord or a Goblin Warlord is a common foe of the higher levels). The
Daedra's replacement takes the same path, so the guard holds for them.
Run natively against the files (the header's code): Oblivion.esm 64 lists
and 22 creatures kept, MOO 359 and 4, Ascension 13 and 0.

`[Replace] KeepHardLists=0` and `KeepHighLists=0` (Nadi, 2026-11-16: an
entry each in the INI and LINK, off by default): MOO's "Hard" lists and the
lists named "High" kept too when on. What a list's name says is read once,
the decision is taken at every pass - the three LINK switches (version 44)
rewrite the lists at once.

**Ascension** (its Nexus page, mods/50237, read 2026-11-16): "tough
creatures such as Liches, Minotaur Lords, Storm Atronachs, etc will now only
spawn at boss-level points, usually at the end of dungeons" - the game's own
boss lists (LL1...BossLvl100, which it overrides), with low-level creatures
in groups elsewhere (its "...Group100" lists). So with Ascension the guard
keeps exactly its end-of-dungeon bosses, by the "Boss" in those lists'
names; a patch on Nexus (mods/54309) reverts that design.

Built 2026-11-17 (Nadi: "go 1. A") - the clean copies (BossCopyLogic.h,
Replace.cpp GuardBossLists): MOO's dynamic lists rewrite boss lists in the
game - the harness's `[Replace] TestLogList=000340BA` (a test switch: one
list's entries logged after each pass and when they change) showed
LL1GoblinBossLvl100's four goblins kept by the pass, then all five entries
rewritten to MOOLL2RegionGoblin (MOO 1EE29D), an ordinary list the
replacement turns to walkers. Now an ordinary list named in a boss list -
by the game, a mod, or MOO in the game - is pointed at a clean copy of
itself: a byte copy of the list object (TESLevCreature, 0x48 bytes, xOBSE
GameForms.h) on the engine's heap, its entries naming what the source named
before the replacement (Replace.cpp's g_original), lists nested in it copied
too down to depth 4. One copy per source, shared; built anew when the
source's entries change (MOO refills its region lists); with the guard off
(KeepBosses=0 or a `[ReplaceKeepLists]` 0) the entries go back to their
sources. Looked at after each pass and once a second. Copies are no forms
of the form table: the pass never visits them and the save never holds
them; they carry their source's form ID. Harness PASS 2026-11-17 (8c). The
second between MOO's rewrite and the next look stays open.

Limits: every NPC_ record of all three files is compressed (2482, 2605,
126) and the plugin reads no compressed record (no zlib) - people are kept
through their boss lists only; a person's own "Boss" name is not read
(miniz, a single-file inflate under the MIT licence, would close it - small,
not built). Not seen in the
game yet: the harness run (a placed LL1GoblinBossLvl100 stays goblins) waits
for the walkers to be allowed into the game again.

### 4.7 Zombies avoid chapels - `[Zombies] AvoidChapels=1`

What: no walker spawns or rises in a chapel cell, and hordes do not path
into one. 28 Days' safe zones.

How: cells whose editor ID carries `Chapel` or whose owner faction is a
chapel's are a no-go: the injection skips lists that only spawn there (none
in vanilla), the rise skips corpses there, the siege (4.12) never picks a
chapel door, and the horde's wander targets avoid them.

Built 2026-10-24 evening - the rise: `IsChapelCell` takes a cell the Nine
Divines own (NineDivines, 000223BC) or one whose editor ID says "chapel";
the death watch reads both off the corpse's cell (parentCell +0x40, its
ExtraEditorID and ExtraOwnership; a cell keeps its editor ID in the game, as
xOBSE's GetEditorID reads it). Oblivion.esm read for it: 29 cells say
chapel - the nine city chapels with their halls and undercrofts (the
Nine's), Kvatch's three (nobody's), Weynon Priory's (the Blades'), and
Cadlew Chapel (a crypt - no chapel, Nadi 2026-10-24 evening: "Cadlew Chapel
ist eine Ausnahme"; its dead rise, walkers walk there), Hackdirt's Chapel of
the Brethren, Newt Cave Chapels of Light and a dummy cell, which count as
chapels. No
leveled creature is placed in any of them (the ACRE records read the
same day: rats and the like, placed directly), so the injection has
nothing to skip in vanilla - a mod that puts a leveled list in a chapel
gets walkers there, not handled. `chapel.txt` PASS 2026-10-24 21:13: the
bandit killed in AnvilChapelofDibella, "cell AnvilChapelofDibella owned by
000223BC) stays down (in a chapel, AvoidChapels=1)", no rise. Siege and
horde do not exist yet.

None of ours spawns in a chapel (Nadi, 2026-10-24 evening, after a first
build that took every walker out: "nur keine von unser mod spawnen oder
aufstehen lassen"): the frame tick's walk pass checks every live walker's
cell; one it first meets in a chapel was made there (a mod's list there, a
script's placement) and is disabled, once (`SpawnedInChapel`); one it met
outside before walked in after the player and stays. Met is per session -
one that walked in, saved and loaded inside, counts as made there.
`chapel-walker.txt` PASS 21:26: a walker placed in the Chapel of Dibella,
"made in AnvilChapelofDibella ... taken out of the world", none in the
roster. `chapel-follow.txt` PASS 21:27: a walker met in the hall, then
moved into the chapel onto the priest's marker, stays (11000801 x1 in the
chapel's roster, no Chapel line).

Cost: **cheap.**

### 4.8 Fame for kills - `[Zombies] FamePerKills=0`

What: one point of fame per `FamePerKills` walkers cut down (28 Days gave
one per 50). `0` turns it off - the default (Nadi, 2026-10-24 evening: no
fame unless set).

How (built 2026-10-24 evening): OnDeath of a walker whose killer is the
player (0x14) counts (`CountWalkerKill`); at the threshold the next frame
tick hands `ModPCFame 1` to xOBSE's console on the player. The count toward
the next point is kept in the co-save (record `FAME`). `fame.txt` PASS
2026-10-24 21:01 with FamePerKills=1: the walker killed by the player
earned the point ("ModPCFame handed to xOBSE: 1"), the one killed by
`killall` (no killer) counted nothing. That the fame value itself rose I
could not verify: xOBSE's console answer is no success flag and the harness
reads no console output - `player.GetPCFame` in the console settles it.

Cost: **cheap.**

### 4.9 Black Horse Courier - `[News] Courier=1`, `RecentDays=3`, `HeadingHoldDays=0.5`

What: the broadsheets in the inns and taverns, and in the Courier's own
office in the Imperial City, carry the latest from the outbreak: the outbreak
in general, a horde heading for a city, walkers at a city's gates, or several
cities at once - each with what the Legion asks of the citizens.

Built 2026-10-26 (Nadi's choices: the vanilla places, "attacked" = walkers at
the gate and its guards out):

- The ESP ships 18 pre-written editions, BOOK records 0x8FC..0x90D
  (`tools/courier-editions.py`, written by `tools/esp-write.py` as copies of
  Broadsheet01VampireNest's record with their own text, so the same
  `Clutter\Books\Broadsheet01.NIF`): the outbreak 0, a horde heading for
  each city 1-8, each city's gates attacked 9-16, several cities 17, the
  cities in `CityGates.h`'s order. What the Legion asks matches what the
  walkers do in the game (they walk, the chapels are safe, what they carried
  is spoiled, the guard comes out of the gates).
- The places are Oblivion.esm's own broadsheets in 15 inns and taverns and
  the Courier's office and its upstairs, 47 references
  (`tools/courier-refs.py` writes `src/CourierRefs.h`); no cell of the ESP is
  edited, the broadsheets in people's houses keep the old news.
- Once a second (`src/News.cpp`), each of those references the engine has,
  whose base is still its Oblivion.esm broadsheet or one of the editions, is
  set to the edition `NewsLogic.h` chooses; a reference another mod gave a
  different base is left alone. Whether a save keeps the base set is not
  measured; either way the plugin sets it again within a second of a load.
- The choice (`ChooseEdition`): two or more cities attacked within the last
  `RecentDays` game days - several; one - that city's attack; else the city
  the biggest group of walkers near the player heads for (`HordeLogic.h`
  `HordeHeadingGate`) - a horde heading there; else the outbreak in general.
- A sighting is held (`NoteHeading`, `HeadingHoldDays` 0.5, built
  2026-10-27): the city a horde was last seen heading for stays the news
  for half a game day after the last sighting; a newer sighting toward
  another city replaces it, none seen keeps it. Found in Nadi's Windows run
  of 2026-10-26 22:28 (artifacts/win-run-2026-10-26): the sheets went
  between the outbreak and "a horde heading for the Imperial City" 7 times
  in a few game minutes, whenever the groups near the player were out of
  reach for a moment (a load, a door). The 0.5 is a proposal, not measured
  against play; `HeadingHoldDays=0` is the old behaviour.
- "Attacked" is what the plugin knows (`GuardLogic.h` `CityAttacked`): one of
  the city's pool guards out at a gate with walkers near it (4.11b). The last
  attack's game time per city goes into the co-save, record `NEWS` version 2
  with the last sighting's city and game day after them (version 1, the
  attacks alone, is still read).
- The game time is GameDaysPassed's whole days plus GameHour / 24 (GLOBs
  0x39 and 0x38, `NewsLogic.h` `GameTimeDays`): GameDaysPassed counts whole
  days only - the harness read 1.000 while GameHour ran from 12.927 to
  13.503 (2026-10-26 20:03 and 20:10), so it alone would let an attack stay
  news up to a day too long or too short.

Deviations from the first plan, and why:

- **Not on entering the inn, but once a second while loaded.** Entering a
  cell has no callback the plugin holds; the one-second look costs 47 form
  lookups and is the same to the reader.
- **Where a horde heads is known only near the player.** The horde's groups
  are the walkers on the process lists (4.11); a horde far away is not
  simulated, so "a horde heading for" reports the groups the player could
  meet.
- **No siege yet.** Once real sieges exist (4.12, not built), a city under
  siege belongs in the Courier too - its own editions or the attack edition
  counting a siege as an attack (Nadi, 2026-10-26: "das müssen wir aber noch
  ändern dann wenn wir echte belagerungen haben").

Test: `tests/NewsLogicTest.cpp` (every choice, the RecentDays edge, the
game clock, the co-save image), `CityAttacked` in `GuardLogicTest.cpp`,
`HordeHeadingGate` in `HordeLogicTest.cpp`; harness `news-courier.txt` -
PASS 2026-10-26 20:10: the outbreak in the Count's Arms, a horde heading
for Anvil, then walkers at Anvil's gates; in the Courier's office the
broadsheet opens on "Walkers at the Gates of Anvil!" with the Courier's
header (artifacts/hand-script/news-courier/20261026-201034, shot 08). Of the
47 references 6 are persistent (the engine has them from the start, set
even in the main menu), the other 41 come with their cell.

Cost: **small** (writing the editions was most of it).

### 4.10 Headshots only - `[Zombies] HeadshotsOnly=0`

What: a walker only dies from a blow to the head; body hits stagger and
slow it.

How: OBVR's melee contact knows the hit's place on the body. The two plugins
talk through OBSE's plugin messaging: OBVR sends the hit's bone name with
the target; Walkers vetoes or lets the damage through (OnHealthDamage, which
fires before the damage is applied, can nullify it). Without OBVR the
setting does nothing and says so in the log. Vanilla arrows and spells know
no body part, so this is a VR feature.

Cost: **medium**, across two repositories (the message in OBVR, the veto in
Walkers, the stagger on a body hit).

### 4.11 Horde behaviour - `[Horde] Enabled=1`, `WanderRadius=4000`, `FollowRank=1`

What: walkers out of combat do not stand around; they drift in a direction,
group up behind one of their own, and the group drifts on. Zombie Walkers'
patrol-and-follow.

How: each idle walker gets a wander target the plugin moves ahead of it
(the AI's travel package to a marker the plugin owns, re-placed when
reached or stale); a walker that sees another with a higher random rank
follows it instead. Walkers that belong to a dungeon's spawn points are
exempt, so dungeons stay cleared by their own count.

Cost: **medium to large.** The packages are vanilla AI; the plugin's part is
the target bookkeeping and the staleness watch (a walker stuck on a rock).
The feel needs the headset.

Built 2026-10-26 (Nadi: "go horde"; dd5761f, `[Horde] Enabled=0` until the
runs show it holds; HordeLogic.h decides, Horde.cpp carries it out):
- The ESP (tools/esp-write.py) carries 16 groups' records: WalkersHordeTravelNN
  (Travel to WalkersHordeMarkerNN, must reach it, 256 near - a copy of
  SE32HlovalReturnStart), WalkersHordeFollowNN (Follow, must complete, 300
  behind - FollowPlayer without its defensive combat, so a follower still
  attacks), and the 16 markers, persistent XMarkers in the interior holding
  cell WalkersHordeMarkers.
- Once a second the walkers on the process lists are read: fit is alive, a
  high process, its model there, outdoors (the cell's flags +0x24 bit 0,
  0x004C9CF0), not fighting (vtable +0x334) and not in a swap; their
  package now (the process's vtable +0x184) - the reads OBVR's leading by
  the hand uses (OBVR src/game/Lead.cpp).
- A fit walker in no group joins the nearest leader within JoinRadius
  (1500) with room (GroupMost 8), highest rank first; else it leads a group
  of its own: its marker LeadUnits (2000) ahead along a random heading
  (MoveTo the marker with an offset from the leader), its travel package
  given a frame later (AddScriptPackage). Followers get the group's follow
  package, its target set to the leader (TESPackage +0x28, as xOBSE's
  SetPackageTarget). Reached (within 300) the marker moves on, at most
  TurnDegrees (60) off the last heading; no nearer for StaleSeconds (30), a
  new heading anywhere. A lost leader is replaced by the follower of the
  highest rank; leaders within half JoinRadius merge into the higher rank's
  group. Packages lost (after a fight) are given again.
- Two choices against the text above: "sees another" is taken as "within
  JoinRadius" (no line of sight is read); dungeon walkers are left alone by
  leaving every interior alone.
- First run, harness 2026-10-26 08:33 (horde-walk.txt, Tamriel -29,5, 79
  walkers loaded there by the spawn replacement): "Horde: on", 14 groups
  formed, 55 follow orders; the placed walker nearest the player walked off
  at about 27 units a second (124, 339, 600, 871, 1158 units away at the
  ten-second marks). Open: two leaders were given their travel package again
  every second (30 and 16 times in the log's first 200 lines) - they do not
  read as running it; the summary lines added after (leader's way to its
  marker, its package, the followers' distance) are for the next run.
- Harness 09:24 (the summaries, every 5 s for 95 s; six groups summed up):
  the leaders ran their travel package in 18 of 19 summaries and walked
  1360 to 3010 units, their way to the marker down from 2000 to 455-1507;
  every follower ran its follow package, on average 350 to 520 units from
  its leader. The two leaders given their package every second ran packages
  made at runtime (FF000F41, FF000F42 - the engine's or a script's) that
  took ours back each time. Fixed (3887371): a walker on a runtime package
  is left alone until it runs its own or ours again, and a package given
  again is held back 5 s per walker. Harness 09:28: given again at most 7
  times per group in the run (was 29), followers on their package 100 %,
  leaders 14 to 18 of 19, the same distances.
- On by default since then (Nadi's "go horde"; the spec's `Enabled=1`).
  Not judged yet: the feel in the headset, and the cost - the step reads
  some 80 walkers once a second and gives packages through the console.
- **Fixed 2026-10-26 - the game froze** (`gate-guards.txt` 11:12 and 11:17,
  near Anvil with some 60 walkers and the gate guards fighting them; both
  times the main thread stopped right after a step that aimed group
  follow packages, OBVR's watchdog: "no frame has ended for 10 seconds").
  The summaries showed leaders running a follow package - their own
  group's (group 03's leader on 11000819, group 03's own: following
  itself once aimed) or another group's (leaders following each other
  round). A follower promoted to leader (its leader in a fight) still ran
  the follow package when the plugin aimed that package at it. Now
  (`HordeLogic.h` SettleFollows): a group's follow package is aimed at its
  leader by an order of its own (Aim), only once the leader runs no follow
  package, before any follower is given it; until then the group's follows
  wait. `HordeLogicTest` "A churning horde" (600 steps, 60 walkers dropping
  out and back, packages taking three times in four): nobody follows
  itself or round a ring - red before the fix. After it: 11:29, 11:33,
  11:36 ran to the end (three of three; before, two of two froze). That
  the self-follow was the freeze's cause is derived from the timing and
  the summaries, not read in the engine.

### 4.11b Hordes at the gates - `[Horde] TowardCities=1`, `[Guards] Enabled=1`, `HealthFactor=5`, `ZombiesPerGuard=5`, `[Safeguard] Enabled=1`

What (Nadi, 2026-10-26): the hordes drift at random but lean toward the
cities; outside a city's gate they stop and mill about, and guards come out
to fight them - "die zombies müssen aber immer verlieren sonst brechen vll
quests usw." The guards are copies of the city guards, not essential and
without boosted stats of their own: each has `HealthFactor` (5) times a
walker's health (as `[Zombies] HealthPercent` makes it), and there is one
for every `ZombiesPerGuard` (5) walkers at the gate; whenever one dies a new
one comes out of the gate behind the line. As a safeguard the plugin keeps
everyone the walkers killed (who does not rise as a walker) and raises them
again once no walker is near (on by default).

How:
- The gates: the Tamriel-side load doors into the city worldspaces, read
  from Oblivion.esm (persistent DOOR refs whose teleport leads into
  AnvilWorld, BravilWorld, ...; 21 doors, the Imperial City's district
  gates among them). A group in Tamriel picks the nearest gate within
  `CityRange` when it forms; each new marker leans `CityPull` (0.5) of the
  way toward it; within reach the marker goes to a point `GateHoldUnits`
  (800) in front of the door on the side the group comes from, and stays.
  The walkers never pass the door (the marker is never inside).
- The guards (built 2026-10-26, `src/GuardLogic.h`, `src/Horde.cpp`): one
  ESP copy of a guard per city (NPC_ 0x837..0x83E: its factions, gear,
  face and level-scaled stats as the city's own; its AI packages and
  script dropped, essential cleared - so it stands and fights where it is
  put) and a pool of 21 persistent, initially disabled references of each
  in the holding cell (ACHR 0x83F..0x8FB, in banks of six per city: slots
  0-5 at 0x83F + city x 6 as in the six-pool of the morning, 6-11 at
  0x86F + city x 6 as in the pool of twelve, 12-17 at 0x89F + city x 6,
  18-20 at 0x8CF + city x 6 - `GuardLogic.h` PoolLocalId / PoolSlotOf; a
  save made with a smaller pool keeps its guards; twelve since Nadi's
  "größerer Pool, 12 pro Stadt", 21 since "lass mal 21 wachen machen",
  2026-10-26). 21 guards at one city take 101 walkers near its gates. A gate with walkers within
  `Radius` (4000) of its door gets ceil(walkers / `ZombiesPerGuard`)
  guards, at most the city's 21: a waiting one enabled and moved
  (MoveTo the door with an offset) onto the spot the city's way out puts
  the player (the city-side door's XTEL, `tools/city-gates.py`), in rows
  of six side by side across it, each next row 70 units farther out -
  behind the walkers, who hold `GateHoldUnits` farther out. The frame after: `Resurrect 0` when it lay dead,
  `ResetHealth`, its health read back into the log. Each second a guard
  out, standing and not fighting is sent at the nearest walker
  (`StartCombat`). Health: the guard record's TESHealthForm (+0x84) set
  to `HealthFactor` x the walker record's health before each sending
  (5 x 12 = 60 with `HealthPercent` 15). One who dies is replaced by the
  next waiting one; with none waiting, the dead are raised and sent out
  again - the pool is all there is, so the supply never ends and no
  reference is ever made at runtime. **Deviation from "spawnt eine neue",
  named:** the "new" guard is one of the 21 again - a dead one raised
  vanishes from where it fell. PlaceAtMe would make a truly new one, but
  PlaceAtMe's actors stay in the save for good (the CS wiki's PlaceAtMe
  page), and a supply that never ends would grow the save without bound.
  `ClearSeconds` (30) without a walker near the gate: the guards there are
  disabled (they vanish where they stand). After a load the pool is read
  off the world (an enabled guard is out at its city's nearest gate).
  A dead gate guard never rises as a walker and is not the safeguard's.
- The safeguard (built 2026-10-26, `src/SafeguardLogic.h`, `Rise.cpp`):
  the death watch reads the killer; an actor a walker killed - not a
  walker, not the player, not a gate guard, not one the rise takes (its
  verdict Waits: the generic people, whom no quest counts on) - goes on a
  list of up to 128 kept in the co-save ('SAFE'); once dead
  `AfterSeconds` (15), its body loaded (3D) and no living walker within
  `Radius` (3000) of it in the same interior or worldspace, the engine's
  Resurrect raises it there with the get-up animation (its own AI then
  takes it home). A death without any killer handed over (11:17: a named
  woman died among the walkers with killer 00000000) is asked about at the
  next frame: a living walker within 1000 units then counts as the killer. "Irgendwo sicher" is taken as "where it fell, once it is
  safe there". A body whose cell is unloaded waits for the player to come
  back: a raise without 3D is not read yet. Decided by Nadi, 2026-10-26:
  creatures are raised too (as built), and the safeguard stays on by
  default - the INI says that off is more realistic but may break quests.
  The fallen pool guards get no loot block (Nadi, 2026-10-26): what the
  player takes from one stays taken when it is raised and sent out again
  (derived from Resurrect keeping the inventory as it is; not run).
- **Raised at home - built 2026-11-05** (`[Safeguard] RaiseAtHome`; Nadi,
  2026-11-04: "kann der sie wiederbeleben aber irgendwo anders wo sie halt
  spawnen zuhause zb", then "A wenns easy geht ansonsten B", 2026-11-05:
  "go"). B first (5c16055): raised where it lay, then `EvaluatePackage` so
  it walks back to its schedule. A on top: before the raise, an actor whose
  home is an interior with an editor ID is moved there by the console's
  `PositionCell` to its start position, then raised; an outdoor home, an
  interior without an editor ID or no start known: B.
  - The start position: TESObjectREFR's virtual at vtable+0xF4 (an actor's
    reads its +0xE8..+0xF0, 0x00628E40). The angle is vtable+0xF0 (read in
    0x0045BB30) - not +0xF8, xOBSE's order, which left the raise unfinished
    at 10:32; the raised one keeps the heading it lay with (the angle not
    used yet).
  - The start cell: Actor+0xF8, a TESObjectCELL (type 0x30) or a
    TESWorldSpace (0x35) - read from the engine's own move to the editor
    location 0x0045BB30 (0x005E0260 / 0x005E1F60 / 0x005E1F40). Measured
    wrong first: ExtraPersistentCell (0x11) held Tamriel's persistent cell
    00003615 for Dro'shanji (it follows where a persistent actor is, derived),
    ExtraStartingWorldOrCell (0x53) was absent; and the cell type had been
    taken as 0x39, it is 0x30 (xOBSE GameForms.h).
  - Harness `safeguard-home.txt` PASS 2026-11-05 11:05: Dro'shanji (0002CA3B)
    brought into Bravil's street, killed, 15 s later "its start world or cell
    (Actor+0xF8) 0002CA39 (type 30)", "moved home (PositionCell handed
    over)", "after the move in 0002CA39 at -34 54 -291", raised there with
    his packages asked anew. Seconds later his schedule had him in cell
    0002FF55 (where he stood before the test too) - the AI's doing, not the
    safeguard's.
  - Open: the engine's own move 0x0045BB30 (or 0x004DD4B0, its cell move)
    instead of the console would take worldspace homes too and the angle -
    its this-pointer (the extra list at +0x44, derived from its
    `param_1 == -0x44` test) unverified; **small** to try, a harness run.
    The raise of a body moved into an unloaded cell is the safeguard's
    waiting as before (not run for a home far away). Unit flows:
    `SafeguardLogicTest` (HomeMoveFor, every choice).

Cost: towards cities and the hold **small**; the guards **medium**; the
safeguard **small**. Tests: `GuardLogicTest` (every flow of the pool: how
many, out, replaced, raised, taken in, after a load, the spots, the gate
table), `SafeguardLogicTest` (who is noted, when raised, the co-save).
Harness: `gate-guards.txt`, `gate-guards-replace.txt`. Read in the game
(2026-10-26, Tamriel -47,-7 by Anvil): two guards out for seven walkers,
six for thirty (two a second); their health read back 60 of 60 (2 of 2
with `HealthFactor=0.2` by hand) - the record's +0x84 holds for these
auto-calc guards; they kill walkers (killer 11000840 in the death lines),
go back in 30 s after the last walker. The safeguard raised a mod's horses
the walkers killed (`Radius=300` by hand), noted a named woman.
Fallen guards (`gate-guards-dead.txt`, 11:51, `[Guards] TestKillSeconds=4`
by hand - a test switch, off by default, since a console kill of a pool
guard does not take through the harness's console lines): 42 guards
killed in 100 s; each death read "Death: gate guard ... fell" and nothing
else - no rise, no waiting list, no swap, no MOO strip, no loot block, no
safeguard line for a pool guard (the death path returns before them); the
three waiting ones sent in their place, then the fallen raised ("raised;
health 60 of 60") and sent out again, 36 times. The safeguard with its
default Radius 3000 raised a White Horse (0004E9A8) 66 s after the walkers
killed it, once the last walker near it was gone. The named woman (Maeva
the Buxom, 00185FE7, Whitmond) the walkers killed in 4 of 7 runs stayed
down to the end of each: a walker stood 51 to 95 units off her body the
whole 90 s (11:54, the status lines) - the rule waits for that, and so it
stays (Nadi chose to wait, 7a). The raise of an unloaded body (Nadi,
2026-10-27: "go A", "a 1 go"; `rise-after-away.txt`): a waiting body - the
rise's and the safeguard's - is present only in the cells the game runs
around the player (an interior: the player's own cell; outside: the same
worldspace within uGridsToLoad / 2 cells, the setting read at 0x00B06A2C),
since a left interior keeps its 3D in the cell buffer (run 1: the swap came
in the left hall, a walker in T-pose beside the corpse). A reference the
game freed with its cell is kept as missing, its clock standing, for three
game days (`MissingLogic.h`; run 2 had dropped it, and the same reference
lay there dead again at the return); co-save WAIT and SAFE version 2 carry
the day it went missing. Run 3 PASS: missing, present again, risen 20 s
after the return. **Open:** the three days are from memory (about the
game's cell reset), not read; the player leaving within a swap's two
seconds; the feel and the cost in the headset.

### 4.11c Hordes wait out of sight - `[Horde] GateHordesMost=1`, `GateNearUnits=8000`, `LoadedGrid=5` (Nadi 2026-11-11, built 2026-11-11)

Why: OBNG's actor census at Anvil's docks (2026-11-11, OBNG repo
`artifacts/shadow/obng-profile-anvil-docks/20261111-101335/OBNG.log`) found
two Walkers hordes (groups 00 and 01, 14-15 walkers, OblivionWalkers log
of that run) holding before Anvil Main Gate 10 000-11 700 units from the
player, out of sight, each in high process with the full Actor::Update
every frame - about half of the actors' 5 ms a frame there. A hold at a
gate was unlimited (4.11b): every group within CityRange came and stayed,
up to 16 groups of 9 - the crowd Nadi once met at a gate that was no siege.
Nadi (2026-11-11): hordes wait out of sight and come when their turn is,
and at most a few a gate.

What (`HordeLogic.h` `MayHold`, `HoldAtGate`, `WaitAway`,
`OutsideLoadedGrid`; `HordeLogicTest` TestGateWait):
- A group near its gate holds there only if fewer than GateHordesMost
  others hold at that gate (0: any) and the player is outdoors in Tamriel
  within GateNearUnits of it (0: always; the player not outdoors in Tamriel
  - in a city's own worldspace, inside - counts as near, as no walker of
  Tamriel is in the player's grid then).
- Otherwise it waits: its marker straight away from the player from its
  leader, at the first 512-unit step outside the grid of LoadedGrid x
  LoadedGrid exterior cells around the player's cell (the engine's
  uGridsToLoad, 5 by default - read from the INI, not from the engine).
  The spot is set once: a player who walks up to it meets the horde.
- Each step a waiting group let to hold moves up to its gate (the same
  hold spot as before), and a holding group no longer let (the player gone
  beyond GateNearUnits) goes off to wait. A noise draws a waiting group as
  any other (4.20.2).
- Only a holding group begins a siege (4.12, NoteHordeAtGate) - so a horde
  begins one only with the player near, as the siege's walkers show only
  within 8000 units.
- Log: "Horde: group NN waits out of the player's grid near <gate>" and
  "... moves up to hold at <gate>", with the marker and the player's
  distance (200 lines a session); the group summary says "waiting out of
  sight". INI, LINK (170..172, header "Hordes - waiting out of sight",
  version 31 - a save of version 30 takes the plugin INI's values once).

Derived, not measured: that a horde outside the loaded grid leaves the
full update (OBNG's reading from the distances; the engine's rule not
read) - to measure with OBNG's census once a run shows hordes waiting.
Walkers that walk out of the grid may leave the process lists and their
group (as any walker out of reach - the group is formed anew when they come
back in). Harness: `harness/horde-gate-wait.txt` via
`tools/horde-gate-wait.sh`. Run 1 (2026-11-11 11:12, Linux, headless,
`artifacts/hand-script/horde-gate-wait/20261111-111253/`): "Horde: on" with
1 and 8000; a group held at Anvil Main Gate, and a second group near it
waited ("group 02 waits out of the player's grid near Anvil Main Gate -
marker at -180139 -24623, the player 1817 units from the gate") - the cap
seen. Not seen: the holding group going off with the player away, and a
waiting group moving up - the hold began a siege at once (4.12), its
walkers joined the groups (a group led by siege walker 2600095A) and went
back to the pool when the player left, so neither group was left for those
steps. The runner now turns [Siege] Enabled off for the run (restored
after; the deployed INI had no [Siege] section - added for the run). Run 2
(11:33, `.../20261111-113336/`): no siege; a group held at the gate, but no
second group came near it (one batch went into a group of the save's), and
the player's moves by `cow` load the grid anew - the holding group ended
and the slots were taken by others, so the cap, the going off and the
moving up were not seen. The scenario now moves the player by `setpos`;
run 3 queued.
Found in both runs: four or five groups of the harness save (eight
followers each) stood some 6000 units north of Anvil Main Gate around
-191200, -21700 for minutes - "2000 to its marker" step after step, the
leaders moving a few hundred units at most, new headings every
StaleSeconds without progress. Out of sight, inside the loaded grid, far
from the gate: 4.11c does not touch them, and they are likely the bulk of
OBNG's census (75 of 98 high-process actors Walkers horde members >= 10 000
units off, 2026-11-11). Where: Oblivion.esm puts Whitmond Farm's corn
field there (CornStalk flora at z ~1430, fences, a fence gate 000975ED,
unlocked), Maeva the Buxom (00185FE7) works it 9-18 (UESP). Nadi
(2026-11-11): they stood about the farm and followed him when he came - so
not fenced in. OBNG's census of 11:56 (Windows list) had three walkers there
at 0 units/s beside Maeva. Hypothesis, not measured: the marker goes to the
leader's height (`MoveTo <leader> dx dy 0`), the field lies on a hill
(rocks 500 units south already 100-200 lower) - a marker 2000 units
downhill hangs in the air, and the travel package does not get there.
Built against it (proof switch `[Horde] MarkerOnGround=1`, INI only): the
marker's MoveTo carries the land's height under its spot as the z offset -
TES::GetTerrainHeight, thiscall 0x00440590 on the TES singleton at
0x00B333A0 (xOBSE's GetTerrainHeight, GameData.cpp/Commands_Cell.cpp; `ret 8`
read off the EXE), the leader's height where no loaded cell is
(`MarkerHeightOffset`, HordeLogicTest TestMarkerHeight). The group summary
logs the leader's z, the marker's z and the land's. A/B to settle it:
`tools/horde-stuck-farm.sh` runs `harness/horde-stuck-farm.txt` with the
switch 0 and 1 and prints each leader's way and the marker's height over
the land - run 2026-11-11 12:54 (A, off) and 12:56 (B, on),
`artifacts/hand-script/horde-stuck-farm/`: not settled by it - in both, the
farm groups fell apart within seconds of forming ("9 walkers here, 0 fit,
0 groups" step after step in B): Slow aggression (4.20.x) had each walker
"turn on" a dozen actors within 1000 units after 5-10 s - Maeva, the
player (tdetect notwithstanding) and creatures that died there to walkers
in these runs: CreatureSheep 000151DD and CreatureSheepRam 0005D558
(Oblivion.esm), MOO creatures (2300C07F/C086) - and a walker in combat is
unfit for its group. The marker's height: A's leaders on the field at z
1360-1372 with the land 1367-1391 under their first spots - no marker in the
air there; group 01 on the hill east at z 4983 with the land 3945 under its
spot (1038 below) walked 2018 units in A all the same. So the marker's
height is not shown to be the cause; the switch stays on (a marker on the
land is right either way). The pictures of headless runs are black. Gate
run 3 (12:59): the batches placed at the gate formed no group at all (the
same slow aggression near the gate), so 4.11c's going off and moving up are
still not seen. Next: the slow aggression's line names its target's base,
kind and distance, and a group member's unfitness its reason.

### 4.12 City siege - `[Siege] Enabled=1`, `WalkersAtGate=24`, `ChancePerDayPercent=10`, `WalkersMin=40`, `WalkersMax=120`, `PauseDays=3` (designed 2026-10-26, built 2026-11-04)

**Built 2026-11-04** (Nadi: "ja mach 1-4", the guards' toll 2 a game hour,
and a new wish: "was aktuell belagert wird wird auch teil von rumors also
bei allen npcs"). SiegeLogic.h (SiegeLogicTest) and Siege.cpp:

1. **The state**: per city active, gate row, walkers left, the toll's day,
   the pause; a chance a game day per city (rolled once per new whole day,
   however many passed), or a horde the player sees holding at a gate
   (Horde.cpp NoteHordeAtGate). Co-save `SIEG` version 1. `[Siege]` in the
   INI and LINK (seven entries after 4.17's, version 10); test switches
   `TestGate` (a kCityGates row, -1 off) and `TestEndSeconds`.
2. **The gate shut - dropped the same day** (Nadi, 2026-11-04: "als player
   würde ich schon gerne die stadt verlassen können um mitzuhelfen bei der
   belagerung", go A; the lock held only the player - travellers pass a
   locked gate, 2026-10-27): the gate stays open, nothing is locked. A gate
   a build of that day locked (the co-save's bit) is unlocked at the load
   and at its siege's end. What was built and seen first: both doors (CityGates.h now has the city-side door,
   tools/city-gates.py) `Lock 100`, read back with GetLocked/GetLockLevel
   into the quest variables siege_lock and siege_lock_level; a door locked
   before is left alone; unlocked at the end. A lock outlives a load the
   save has no change for (siege-lock.txt 16:02: still locked after the
   harness's reload) - so before a load or a new game the session's locks
   are given back, and after the co-save is read its sieges lock again.
3. **The siege seen**: 100 ACRE of vanilla looks with a head in the ESP
   (0x953.., persistent, initially disabled, the holding cell); while the
   player is outdoors in Tamriel within 8000 units of the besieged gate,
   WalkersAtGate of them are enabled and moved in rows from 900 units out
   (SiegeSpot), refilled as they end (a slot never used first, else a
   corpse's, raised with SetDestroyed 0 and Resurrect); the gate guards
   (4.11b) come out for them by themselves. A walker of the siege ended
   (4.17's end) counts off - noted in the death path, counted at the next
   step. Away, the guards' toll; the player leaving puts them back in the
   pool; at a load every pool walker is disabled.
4. **The Courier**: 16 new editions (besieged and lifted per city,
   0x9B7..0x9C6, NEWS version 3); a siege on is the news before all else.
5. **Rumors** (new): a GLOB per city (0x9C7..0x9CE, 1 while besieged) and
   an INFO per city in Oblivion.esm's Rumors topic (INFOGENERAL 000000D7,
   the DIAL overridden with the Walkers quest's QSTI added), condition
   GetGlobalValue == 1 (function 74, as 246 of Oblivion.esm's INFOs use it),
   not random, so it comes first while the city is besieged.

**Seen in the game** (Linux, headless): `siege-lock.txt` 16:05 and 16:20 -
the outer door locked (read back 1, level 100) and unlocked (0), given back
before the reload, the rumor global 1 then 0, the broadsheets on edition 18
then 26; `siege-walkers.txt` 16:15 - 24 out before Anvil Castle Gate, five
guards out for them, 30 ended one by one to "the siege is over", the gate
unlocked, 30 back in the pool. **Not seen:** an NPC saying the rumor (no
harness for dialogue), a day's roll beginning one, a horde beginning one,
the toll ending one, a save and load with a siege on. **Found:** the inner
door 00006B96 of Anvil Castle Gate reads locked at 100 in the harness save
before any siege (Oblivion.esm has no XLOC on it) - probably the lock test
of 2026-10-27 kept in OBVRHarness.ess; the siege leaves it as it is.
**Settled (2026-11-04, siege-door-read.txt):** the eight city-side doors
read locked only because a gate's two doors share one lock. Bravil's inner
door 00005603 read 0 unloaded and loaded with no siege (20:33); with
Bravil's siege the outer door's Lock 100 made it read locked 1, level 100,
unloaded and loaded, and the outer's Unlock made it read 0 (20:36). So the
siege locks and unlocks the outer door only, reads both back, and leaves a
gate alone when either read locked before; the whole run again PASS with
the new lines (20:39).

**Seen in the whole** (`tools/siege-harness.sh`, harness/siege-full.txt,
2026-11-04 20:27, all 13 checks): the test gate and the day's roll at 100
percent besieging all eight cities, the walkers out and counted off, a save
and load with the siege on (the lock given back, read from the co-save,
locked again, the walkers out again), leaving, four and two game days of
the guards' toll ending every siege, every lock undone, the rumors and the
Courier's besieged and lifted editions.


What (Nadi, 2026-10-26): a siege is a horde of walkers before one of a
city's gates, outside the walls only ("belagerung ist nur vor der stadt am
tor. erstmal"). It happens whether the player is there or not ("1. ja").
While it lasts the gate is shut ("tor zu bis vorbei"); the walkers do not
come into the city - those that follow the player in may (no city rule,
Nadi: "keine stadt regel"; with the gate shut none do). The first plan's
walkers in the streets are dropped ("walker in städten will ich nicht").

Built towards it: 4.11b - hordes near the player lean toward the cities and
hold at a gate, the gate guards come out, fight and go back in; 4.9 - the
Courier reports a gate attacked. What is missing, as designed:

1. **The siege as a city's state** (pure logic, `SiegeLogic.h`, co-save):
   when it begins, how many walkers stand before which gate, how many the
   guards cut down as the game hours pass, when it ends (none left). It
   runs on game time, so it goes on while the player is anywhere else.
2. **The siege seen**: when the player comes near the besieged gate, the
   plugin brings out walkers before it - a pool of walker references in the
   ESP like the gate guards' (PlaceAtMe's actors stay in the save for
   good), enabled and moved to the gate, the guards (4.11b) coming out to
   them. A walker killed there counts off the siege.
3. **The gate shut**: the besieged gate's two doors (the Tamriel side and
   the city side) locked with the engine's Lock at level 100, "needs a key"
   (the CS wiki's Lock page: 100 = Needs a key; the player cannot pick it),
   unlocked at the end; what the plugin locked kept in the co-save, a door
   that was locked before left as it was.
4. **The Courier**: siege editions, the same pipeline as 4.9 (Nadi's note
   under 4.9).

Decided (Nadi, 2026-10-27: "1. passt 2. einstellbar von 12-100 default 24,
für mein windows 100. 3. passt"; the build not started - "4.12 noch nich
starten"):

- **How a siege begins**: both - a chance a game day per city while the
  player is elsewhere, and a horde the player saw hold at a gate (4.11b);
  a pause per city after one. Set (Nadi, 2026-10-27: "1. passt"), all in
  the INI: `[Siege] ChancePerDayPercent=10` a city and game day,
  `WalkersMin=40`, `WalkersMax=120` in a siege (of them `WalkersAtGate` at
  once), `PauseDays=3` a city after one. Start values, not measured: how
  often that comes in an evening's play shows only in play.
- **Walkers before the gate at once**: `[Siege] WalkersAtGate=24`, clamped
  to 12..100, from a larger count, the next coming as one falls; Nadi's
  Windows live INI gets 100 when the key exists. Derived from the
  measurement of 2026-10-26 (`perf-walkers-in-view.txt`, some 0.18 ms of CPU
  a walker in view and scene pass, two passes a frame in VR, Linux CPU): 24
  in view some 8.6 ms a frame, 100 some 36 ms - the rate at 100 falls far
  under half (said to Nadi; the walkers out of view cost less, not
  measured). Measured since by the performance session
  (`perf-walkers-crowd.txt`, Linux, the Beyond at 75 Hz, placed walkers
  standing, 2026-10-27, one run): 25 walkers 13.7 ms frames, 50 24.2 ms,
  100 51 ms - at 100 about a fifth of the headset's rate. The pool in the ESP holds at least 100 (240 disabled cost
  nothing seen, `perf-siege-pool.txt`).
- **Which gates**: only the besieged one is shut; the player leaves by
  another, or by fast travel.
- Unverified: whether the game's people who travel between cities (merchants,
  quest people) wait at a locked gate or go round; a mod removed during a
  siege leaves the gate locked (the plugin's Enabled=0 should unlock it).

Measured first: what a pool of disabled walker references costs
(`perf-siege-pool.txt`, `tools/esp-write.py --test-walker-pool 30`,
2026-10-26 20:47/20:51, one run each): **nothing seen** - 240 disabled
walkers in the holding cell, frames 13.36 against 13.35-13.39 ms, the scene
pass 0.87-0.90 against 0.90-0.93 ms, and none of them on the process lists.
On a cell change and a load (`perf-siege-pool-load.txt`, 2026-10-27 09:30
deployed ESP and 09:33 with `--test-walker-pool 30`, one run each, Linux,
the Beyond at 75 Hz): the longest frame of each coc 142.6 / 150.5 ms
against 151.1 / 161.2 ms with the 240 references, the save's load 1420.7
against 1439.9 ms - some 10 to 20 ms more, within what one run each can
tell apart (derived: not a cost to design around). The cost of a siege is
the walkers in view, not the pool.

The game's travellers at a shut gate (`siege-gate-travel.txt` and its
control `-open`, 2026-10-27 09:24 and 09:27, one run each): Anvil's patrol
guard AnvilGuardCastlePatrolDay01 (0000BFD8), his travel package taking him
from the city through the Anvil Castle Gate to AnvilCastleGateMarker in
Tamriel, the player at the marker (the city not loaded, the guard in low
process): he came out into Tamriel between 90 and 120 s with the gate open
**and** with both doors (00006B96, 00006FBA) locked at 100. Not yet
settled: whether the lock took - the console's answer says nothing of that,
and the rerun's read-back failed (10:25 and 10:28: `00006FBA.activate
player` moved the player through neither the open nor the locked door; he
stood on the bridge in both, shot 10, so it tells nothing). The plugin will
lock the doors itself (point 3), and reading a door's lock is part of that -
the cheapest step that settles it. MOO has a locks module of its own (`Maskar's Oblivion
Overhaul for locks.ini`), not read. If the lock held, a low-process
traveller passes a shut gate - the siege then shuts the gate for the player,
not for the game's people.

Cost: **medium to large** - the state and its tests small to medium (the
co-save and the clock are 4.9's), the pool and bringing it out medium (the
guards' pool is the pattern), the lock small, the editions small; the risk
is the cost of the walkers in view and how the game's travellers take a
locked gate.

### 4.13 Extra spawns - `[Replace] ExtraPercent=0`

What: more walkers in the wilderness and dungeons than the replaced spawns
give, by a percentage.

How: a second injection: the plugin adds walker entries to the wilderness
and lair lists beside the originals, weighted by the percentage, so some
of those spawn points become walkers without taking anything away.

Built 2026-10-24 evening: in the same pass as the replacement, every list
with an entry of its own left (a creature or a person not switched to
walkers) gets entries pointing at WalkersZombieVariant beside each of its
levels - `ExtraEntries`: size * p / (100 - p) of them, the fraction one more
for that share of lists by the list's own fixed draw, up to 90 percent and
64 a level. The engine picks alike among the entries of a window of levels
(CalcElement), so a share per level holds for any window. The entries come
off the engine's own heap (FormHeap_Allocate 0x00401F00, as xOBSE's
TESLeveledList::CreateData takes them), each behind the last entry of its
level, so the list stays sorted the way the pick walks it; a list gets them
once a session. `spawn-extra.txt` PASS 2026-10-24 21:15 with
ExtraPercent=50: 4675 entries in 540 lists at the main menu, 321 in 39
more after the load; LL1BanditHedgeWizard placed six times gave six of its
own people (MOO's bandits) and 33 walkers. Open: a save that carries a
list changed by a script (AddToLeveledList) brings that list back as saved;
not run.

Cost: **small** (was cheap; the heap and the order were the work).

### 4.14 Infection - `[Infection] Enabled=1`, `BiteChancePercent=25`, `PlayerInfection=1`

On the list of ideas again 2026-11-04 (4.20.3). Comes with patient zero
(4.23 A, decided 2026-11-26) as the player's part of it.

What: a walker's bite gives Zombie Rot, a disease: fatigue and health drain
over days, cured by Cure Disease like any other. An infected NPC who dies
rises even with `OnlyInfected=1`. The player dies of it if untreated (the
game's own death).

How: the ESP's disease (Oblivion's own mechanism, as 28 Days' "Touch of the
Worm King"); the walkers' attack carries it with the chance set. No
script: the engine applies diseases on hit itself.

Cost: **cheap** for the disease; the rise filter is a flag read.

### 4.15 No loot - `[Zombies] NoLoot=1`

What (Nadi, 2026-10-24): activating a dead walker opens nothing. Not the
risen (Nadi, 2026-10-24 afternoon: "sonst bricht das ja alles" - their gear
and quest items went over to the walker): they stay lootable whatever
NoLoot says.

How (built 2026-10-24): the death watch notes a walker's death; the next
frame tick sets the corpse destroyed (`SetDestroyed 1`, section 2) - a flag
the save keeps, so a corpse stays closed when `NoLoot` is set to 0 later.
`NoLoot=0` leaves them lootable. `spawn-replace.txt` PASS 11:14, its control
with NoLoot=0 opened the container (11:15).

The risen kept apart (built 2026-10-24 afternoon): the swap notes its
walker's reference the frame it finds it - before the kill that drops it,
which runs the death watch too and had set it destroyed until then - in a
set of up to 256 (the oldest goes), kept in the co-save (record `RISN`;
those gone from the game dropped at each save). `BlocksLoot` takes a dead
walker only when it is not in the set. A risen walker set destroyed by the
build before stays so in that save. `rise-loot.txt` PASS 2026-10-24 20:36:
the bandit up as walker FF000EEC, killed again, the activate opened
"(Container)", no "can no longer be activated" in the plugin's log.

Cost: **cheap.**

### 4.16 Tempo - see 4.4; `[Zombies] AttackSpeedMultiplier=0.8`

The attack speed goes through the same sequence-offset mechanism OBVR's
EnemyAttackSpeed uses (OBVR attack-tempo lesson: the weapon speed is
additive in the sequence offset).

Not built, not planned for now (Nadi, 2026-10-24 evening: "wont
implement", maybe later; README). Blocked (2026-10-24 evening, read in OBVR's
src/game/AttackTempo.cpp): slowing a sequence moves its offset back, and a
key in the overlap fires twice (a blow lands twice), so OBVR re-points the
one key-firing call 0x00477AB1 at a wrapper, and it checks the bytes first
and leaves a call that is not the game's own alone. A second copy of that
in this plugin would meet OBVR's patch (or OBVR meet ours) and one of the
two would stand down; with OBVR the walkers fighting the player already run
at its EnemyAttackSpeed (default 75 %). The ways:
1. OBVR applies a factor per actor that this plugin hands it (OBSE plugin
   messaging: the walker records), multiplied with its own - medium, two
   repositories, without OBVR no tempo.
2. One shared tempo: OBVR's AttackTempo moves into this plugin or a small
   plugin of its own both use - medium to large.
3. The walkers' own combat style in the ESP (TESCreature +0x118): attack
   chance and hold times, no patch - small, but it is the frequency, not
   the tempo of a blow.
Recommended: 1 for the tempo, 3 at once for the frequency if wanted.
Nadi decides.

Cost: **medium** (was given as small before the patch conflict was read).

### 4.17 Only a lost head ends a walker - `[Zombies] DieOnlyBeheaded=1`, `RiseAgainSeconds=20`, `RiseAgainJitterSeconds=10` (built 2026-10-30)

What (Nadi, 2026-10-25: "walker nur sterben wenn geköpft. default an.
ansonsten resurrect[en] die immer"): a walker that falls gets up again, every
time, until its head is cut off. Every walker: the replaced spawns (4.6), the
extra spawns (4.13) and the risen (4.1). It is the walkers' own answer to
MOO's zombie resurrect (7a), which stays off.

**Built 2026-10-30** (Nadi: "jo"; EndLogic.h, EndLogicTest): the death watch
decides per walker (WalkerFallVerdict) - up again on the waiting list
(Requeue, the clock RiseAgainIn), or the end: the rule off, no head to lose
(ACBS No Head), the head noted, or no cutter at all (below).
The due walker is raised as itself (Raise -> RaiseAsSelf, no clone). OBVR's
'WGDM' {on} and 'WGHD' {refId, kind 1 cut / 2 crushed} come through the
grab's OBVR listener (registered at xOBSE's PostLoad); a head is noted at
once (HeadNotes, for a death in the same frame) and acted on at the next
frame tick (StepHeads: off the list for good - lootless, fame -, or killed
when still alive). **Without a cutter every kill ends a walker** (Nadi,
2026-10-30: "bei Dismemberment=0 killt jeder schlag und walker steht auch
nicht auf") - OBVR's Dismemberment=0, flat, no OBVR: no rise at all. It
replaces the power attack's kill of point 6 (2026-10-25, b): VR plays no
power attack (OBVR's strike calls the engine's AttackHandling itself, no
anim - OBVR, 2026-10-30), so xOBSE's IsPowerAttacking read 0 in
end-power-attack.txt (19:50, 19:53). NoLoot and Fame wait for the end. The headless are left out of the rise's candidates and unlinked from
WalkersAnyWalker at the start (ReplaceSettings::headlessWalkers, from the
INI). LINK: three entries after the categories (113..115), version 9.
**Seen in the game** (OBVR's dismember-walkers-job.txt, 19:40, and
end-power-attack.txt): a walker downs and gets up in place, ended by a cut
while it lies; a person cut at the killing blow or as a corpse stays down.
**Not seen yet:** the unlinked spawn list, the no-cutter end
(harness/end-no-cutter.txt). A walker lying
to rise again can be searched (NoLoot sets destroyed only at the end).

**Open - flat with dismemberment** (Nadi, 2026-10-30: "in Flat: dism=1
spieler muss zombies powerattacken um sie final zu killen und deren kopf
fliegt weg, dism=0 einfach umhauen"; flat players play without OBVR, "obvr
ist eine vr mod. das abtrennen will ich später aus obvr extrahieren"). The
four cases: VR dism=1 only a cut ends a walker (built); VR dism=0 every kill
ends it (built); flat dism=0 every kill ends it (built - no cutter speaks);
flat dism=1 a power attack's kill ends it and its head flies off (not
built). Planned: the cut extracted from OBVR into a plugin of its own, which
in flat cuts the head at a power attack's kill (the engine plays the power
attack there, xOBSE's IsPowerAttacking or OnAttack tells it) and speaks
'WGDM' and 'WGHD' as OBVR does - Walkers then needs only to listen to that
plugin's name beside "OBVR" (Grab.cpp registers the listener by sender
name). Nothing of it in Walkers before then - decided by Nadi 2026-10-30
("a"): wait for the extraction, no interim power attack rule in Walkers;
until then flat plays as dism=0.

How (as proposed 2026-10-25):

1. **Down, then up.** The death watch (built) notes a walker's death and puts
   it on 4.1's waiting list (co-save) with `RiseAgainSeconds` plus a random
   share of `RiseAgainJitterSeconds`. When its time comes the plugin raises
   the same reference with the engine's Resurrect(1, has3D, animate=1) - the
   call 4.1 uses, measured on a zombie creature (section 7, question 7). No
   swap and no clone: it is a walker already. Its health comes back with the
   resurrect (4.5's share stays on the record).
2. **The head.** OBVR cuts heads off (OBVR `docs/dismemberment-spec.md`,
   designed 2026-10-25, not built): on the blow that kills, with a blade or
   an axe fast enough on the neck, and on a corpse's neck at any time. A
   killing blow to the head with a blunt weapon ends a walker too, as a
   crushed head with nothing cut (decided by Nadi 2026-10-25, a). OBVR tells
   other plugins of both through OBSE's plugin messaging (the actor's
   reference and the part; the same channel 4.10 planned). A walker whose
   head is off or crushed leaves the waiting list for good and is noted dead
   in the co-save; a cut head stays off through OBVR's own co-save. Arrows
   and spells only drop a walker: no part is known for them.
3. **The way to end one**, follows from 1 and 2: down a walker with anything,
   then take its head off before it gets up - or take it off, or crush it,
   with the blow that downs it.
4. **Order.** OBVR cuts once it sees the death, so its message comes after
   the death watch, and the rise is seconds later: the cut lands in time. A
   cut for a walker not on the list (already ended, or never a walker) is
   ignored.
5. **No headless walkers while it is on** (Nadi, 2026-10-27: "die kopflosen
   müssen dann nicht verwendet werden wenn wir später death only by
   decapitation gebaut haben und dieser toggle an ist"): a walker without a
   head could never be ended. With `DieOnlyBeheaded=1` the spawns' variant
   list and the rise leave out the headless walkers (ACBS No Head, 0x8000:
   25 of the 64 - vanilla 0x90E, 0x913, 0x914, 0x915, 0x91A, and 20 of
   MOO's looks - read off the ESP of 2026-10-27); the plugin reads the flag
   off the records at the start, so no list is kept by hand. The variant list's headless entries get count 0
   or are unlinked (to be measured which the engine takes), the rise draws
   from those with a head. Walkers already headless
   in a save (made with the toggle off) stay as they are: proposed, they end
   as before 4.17 (killed once). Cost small, built with 4.17.
6. **Superseded 2026-10-30: without a cutter every kill ends a walker** (see
   Built above). The plan of 2026-10-25 (b) was: a power attack ends a walker. No OBVR, OBVR with `Dismemberment=0`, or an OBVR that
   sends no cuts: a walker whose killing blow was a power attack (any melee
   power attack, fists included) stays down; every other death rises again.
   OBVR tells at its start (and after an INI reload) whether it cuts; with a
   cutter the head rule of 2 applies instead, never both. How the plugin
   knows the blow was a power attack (Proposed): xOBSE has `IsPowerAttacking`
   and an `OnAttack` event at the start of every melee attack (deepwiki
   llde/xOBSE, EventManager); the plugin notes the attacker's power attack
   at OnAttack, clears it at OnRelease, and reads the killer's note at
   OnDeath. Unverified: what `IsPowerAttacking` reads, whether the killer's
   attack is still on at the death, and whether OBVR's power strike by a
   fast swing counts (it hands the engine a power attack; the harness will
   tell).
7. **The others.**
   - 4.15 NoLoot: the corpse is set destroyed only at the end for good (the
     cut, the crushed head, or without a cutter the power attack's kill),
     not at each fall; whether a destroyed reference can be raised is
     not read, so the plugin never tries it.
   - 4.8 Fame: counts the ends, not the falls.
   - 4.10 HeadshotsOnly: a different rule (body hits do no harm); both can be
     on - then only head hits drop a walker and only a cut ends it.
   - Unloaded cells: a walker due while its cell is unloaded gets up when the
     cell loads, as 4.1's waiting list does.

Decided by Nadi 2026-10-25: (a) a killing blunt blow to the head ends a
walker; (b) without a cutter a power attack's kill ends it; (c) no cap on
the rises - a walker gets up as often as it falls.

Cost: **small** here - the death watch, the waiting list, the resurrect and
the co-save are built; new are the message receiver, the power attack note
(two events, one flag per attacker), the choice between the two rules and
the NoLoot and Fame ordering. The cut itself is OBVR's, **medium to large**
and not built; the messages in OBVR are cheap. Until the cut exists the
power attack rule of 5 is the one in play, in VR too.

Tests: pure - which rule is in play (a cutter or not); a walker's death
goes on the list, a person's does not (4.1 decides those); with a cutter a
cut or a crushed head takes it off, a late or foreign message is ignored, a
power attack does not; without one a power attack's kill takes it off,
a normal blow, an arrow or a spell does not; no cap - the tenth fall rises
like the first. Harness with a stand-in for OBVR's message (a debug console
command on the plugin's opcode base 0x2B00 that hands the plugin a cut for
a reference): a walker killed with `kill` gets up after the delay, again
and again; given the cut, it stays down and cannot be looted. Without the
stand-in: the player kills a walker with a normal attack (it rises) and
with a power attack (it stays down) - flat, and with OBVR's fast swing.
Then with OBVR's cut: the corpse cut of OBVR's spec.

#### 4.17a Others' kills - `[Zombies] OthersEndPercent=100` - BUILT 2026-11-09

Found by Nadi (Windows, 2026-11-08): a walker that a guard, a bandit or a
companion kills gets up again and again - only OBVR cuts heads, and only the
player's blows reach it; the refugees' kills had their own rule (4.20.6,
'WGCT'). Options given 2026-11-09: A every kill by someone else ends it (OBVR
asked to cut the head), B the same by a chance, C only guards. Nadi: "B".
- A walker felled by a killer that is not the player, not a camp's refugee
  and not a walker (its base one of the 64 walker records) ends by
  OthersEndPercent (0-100, default 100; `OthersEnd`: the roll's last two
  digits under it), OBVR asked to cut its head ('WGCT', as a refugee's kill:
  `WalkerFall::EndedByOther`). A roll missed: it gets up again as ever.
  Without a cutter every kill ends it already (EndedNoCutter). No killer
  (a fall, a trap without owner): it gets up again.
- INI and LINK (setting 166, LINK version 28, 167 settings). EndLogicTest
  covers the verdict and the roll.
- Harness gate-guards.txt 2026-11-09, Linux headless, default INI, **PASS**:
  Anvil's gate guards out (seven, for 7 then 31 walkers), 90 walkers "ended
  (felled by someone else - OBVR asked to cut its head)" - killers the pool
  guards, Anvil's own guards and others (0004F001, 00185FE7, 0004E9A8) -
  none "gets up again". OBVR answered "head is cut off" for 21 of the 90:
  the rest not confirmed; the walkers end either way. OBVR measured it
  (its OBVR.log of the run, 2026-11-09): not its roster cap - OBVR keeps 16
  cut parts at once (Dismember.cpp kCutsMost=16); of the 24 'WGCT' it
  logged, 17 "head cut", 7 "NOT cut: sixteen parts cut already - no room"
  (its log stops at 24 lines; the rest likely the same). Fix on OBVR's side
  (more places, or the oldest corpse's recycled), waiting for Nadi's go -
  the guess of a roster cap was wrong.
  Nadi's go 2026-11-09: OBVR raised them to 128 (OBVR e9ecad0, OBVR.dll
  33557bf8). gate-guards again (OBVR's run 115135, Linux headless):
  **91 felled by others, 91 heads cut off**, none refused. The log's
  dispatch line said "felled by a refugee" for these too - fixed to "a
  refugee or someone else".

#### 4.17b Shots and spells to the head - `[Headshots] Arrows=1`, `Bolts=1`, `HeadRadius=30`, `Overkill=1`, `Fire=1`, `FireSeconds=6` - BUILT 2026-11-14, not run in the game

Nadi, 2026-11-14 (Windows test): "dringendes feature: kopfschüsse zählen
auch als beheaded. wie machen wir das mit magic", then "go kopfschuss.
magie: B C D". Each counts for any shooter or caster, as 4.17a, and goes
the way of OBVR's cut (`HeadLostTo`: the head noted for the death watch, a
living walker killed at the next tick; StepHeads).
- **Arrows** (xOBSE OnHit): the arrows in the hit walker's cell whose
  CollisionData names it (xOBSE GameObjects.h: ArrowProjectile +0x5C the
  data, in it +0x24 what it hit, +0x28 the NiNode, "seen Bip01 Spine"),
  each judged once (`FreshShot` - an arrow stays stuck and is found again);
  its node a head or neck bone (`IsHeadBone`) - the walker ends. The
  projectiles' classes by their vtables, read off the EXE's RTTI
  2026-11-14 (ArrowProjectile 0x00A6F08C; Ball 0x00A75944, Bolt 0x00A75BC4,
  Fog 0x00A75EFC, Spray 0x00A76594).
- **C, spell bolts** (xOBSE OnMagicEffectHit: the target, the effect's
  code): the spell projectiles within 300 units of the walker, each once,
  their position against "Bip01 Head"'s - within `HeadRadius` it ends. A
  spell has no node; the projectile's position at the effect's landing is
  taken as where it struck - **derived, not measured**: the log names every
  distance ("Headshot: spell projectile ... N units from its head") for the
  first look.
- **D, overkill** (xOBSE OnHealthDamage, before the damage: its float bits,
  the attacker, the actor): within 500 ms of a magic effect landing on the
  walker, damage of its whole base health (GetBaseActorValue 0x005F1910,
  health 8) or more ends it. Note: with HealthPercent=15 a walker's health
  is small (20 in the guards' log line), so most damage spells will do it -
  to be seen in play. `OverkillPercent=100` (2026-11-15, 10 to 500): the
  share of the base health one hit must take; the records' 80 at
  HealthPercent 15 is 12, so 100 ends a walker at a 12 point spell already
  - above 100 asks a bigger one. The default stays 100, the behaviour
  before it.
- **B, fire** (OnMagicEffectHit, 'FIDG'): a walker dying within
  `FireSeconds` of a fire damage hit burns and stays down (at its death
  watch). A fire spell's damage over time longer than FireSeconds is not
  covered.
- In LINK since 2026-11-15 (version 41, header "Only a lost head ends a
  walker - shots, spells and fire"): all seven.
- Tests: `HeadshotLogicTest` (head bones, each projectile once, the bolt's
  radius, overkill and the spell's window, burning and the clock's wrap).
  Not run in the game: whether the arrow's collision data is set when OnHit
  comes, the bolts' distances, OnHealthDamage's order against OnDeath.

### 4.18 LINK - the settings in the game's menu

What (Nadi, 2026-10-27: "Link support ... dann muss ich keine inis anpassen
sondern kanns ingame tun"; the split "ok passt für mich so"): Maskar's LINK
(Nexus 50144, 1.4) shows 27 of the plugin's settings in its in-game menu
(the 26 agreed and NoLevelingXP, 4.3b); the fine values stay in
`Data\OBSE\Plugins\OblivionWalkers.ini`. LINK++ (Nexus 53352) reads mods
made for LINK the same way (its description); not tried.

How (built 2026-10-27, `LinkLogic.h`, `QuestVars.cpp`, LINK's readme 3.2/3.3
read): the ESP holds the quest Walkers (0x94B, start game enabled) with the
script WalkersLinkScript (0x94C) that declares the settings' variables
(`ini_rise_enabled` ... `ini_courier`, all floats) and `ini_version`; the
variable list is read off `LinkLogic.h` by `tools/esp-write.py`, one table
for both. At every start the plugin writes `Data\OblivionWalkers.cfg` (the
menu: four headers, toggles and sliders) and `Data\OblivionWalkers.ini`
(set lines at the plugin INI's values - LINK's defaults button). At the
first look after a load (`StartOf`): without LINK the plugin INI's values
go into the variables, every load (the INI decides); with LINK and the
save's `ini_version` not 1 the same once, then the save's values decide.
Once a second with LINK the plugin reads the variables and applies a change
at once: health and pace written on the walker records anew, the spawn
counts into the variant list, the horde, the gate guards and the news
configured anew; the rest is read where it is used. Since 2026-10-29
`ini_replace_enabled` and the categories' toggles point the lists' entries
anew at once (4.6a). **Deviation, named:** `ini_extra_percent` takes effect
at the next start (its entries are added once a session) - the menu's
description says so.

Test: `LinkLogicTest` (the table, the values both ways and their ranges,
the effects, the load's decision, both files), `QuestVarLogicTest` (a
variable by name). Harness `link-settings.txt` (LINK in the Linux install,
three variables set by the console): 2026-10-27 16:22 PASS (LINK 1.4 from
Nadi's Windows install, for the run only) - "LINK: loaded, the save had
none of this version - the plugin INI's values written into the quest's 27
of 27 variables", then within a second of the console's sets "ini_health_
percent now 40" with the 64 walkers' health written anew (32 of 80),
"ini_max_count now 4" with the counts "1 1 2 2 2 3 3 3 4 4", "ini_courier
now 0". Seen too: the first write comes before the save's quest data is
read and is done again after it (two such lines) - harmless. Not run: the
menu itself (Nadi's, Windows).

**The sliders hold whole numbers only (2026-11-14, LINK version 39).**
LINK's slider keeps a position, not the value. Read off LINK.esp's scripts:
`LINKUpdateSliderMarkerFromSettingKeyFunctionScript` sets the position to
"( currentvalue - LINK.settingsmin[settingkey] ) /
LINK.settingsstep[settingkey]" in a short - cut off - and
`LINKUpdateSliderValueStringFromSettingKeyFunctionScript` writes "(
slidervalue * LINK.settingsstep[settingkey] ) + LINK.settingsmin[settingkey]",
cut to the decimals through a short, back as the setting's value; the page's
script calls it for every slider it shows. So a value that is not exactly a
position of its slider is another one once its page was open: Nadi's Windows
log of 2026-11-13 has "ini_grab_chance now 65", "ini_siege_min now 36",
"ini_siege_max now 116" and "ini_night_speed now 1.25" in one step (66 at 0
by 5; 40 and 120 at 1 by 5; 1.30 at 0.5 by 0.05, which the plugin had written
as the float 1.2999999, position 15). Nadi the next day: he had opened the
menu to change them, in VR, and the sliders would not move (that is OBVR's
part: its session is told). Simulated for every position of the 109 sliders
at 24 and at 53 bits: the steps 0.05 and 0.1 lose positions at both. Fix:
the six fractions with such steps are whole numbers in LINK - the walkers'
pace, the night's pace, the pull toward a city and the struggle's "harder
per walker" in percent, the struggle's gap and the lunge's time in
milliseconds (`LinkScaled`; the plugin INI keeps its fractions; the lunge's
variable keeps its name `ini_grab_lunge_seconds`, the ESP's script is not
written anew) - the grab's chance goes by 1, the siege's counts from 5 by 5.
The steps 0.25 and 0.5 are exact and stay. `LinkLogicTest` TestSliders asks
every position of every slider and every default both ways through LINK's
two formulas, at 24 and at 53 bits. Version 39: a save's values are replaced
by the plugin INI's once. Not covered: a value in the plugin INI that is no
position of its slider (a siege of 42) is still cut by LINK when its page
opens. Seen in the game: harness link-page 20261114-081926, PASS (7a).

### 4.19 Grabbed and overwhelmed - `[Grab] Enabled=1`, `ChancePercent=66`, `BitesToDie=3`, `BiteSeconds=4`, `BiteHealthPercent=20`, `StruggleHits=2`, `TearFreeDistance=1000`, `BiteResetSeconds=30`, test switch `TestGrabSeconds=0` (built 2026-10-28, A + B)

What (Nadi, 2026-10-28: "wenn von zuvielen zombies umzingelt, greifen oder
halten die einen fest und iwann ist man tot... also so wie Saints and
Sinners VR"): a walker that reaches the player grabs an arm and holds it;
held, the player is slowed, then rooted; not freed in time, the walker
bites; held by too many, the player dies.

**The reference, read 2026-10-28:**

- Skydance's tech blog (unrealengine.com, 2020-04-24, P. Akemann): walkers
  grab the player "by either arm (including two Walkers at once)"; player
  and walkers are then "locked into a common animation state", the player's
  hand is taken out of physics and its motion drives a 2D blendspace "to
  simulate the struggle to escape"; it ends with the walker dislodged and
  staggering back, or the player bitten. The player can at the same time
  grab a walker's head with the other hand, which holds it still for a stab.
  The walkers themselves are animated (mocap and hand-made), with an active
  ragdoll on the upper body only while no grab or stab connects them.
- Game Developer, "Designing around panic" (2020-04-08): a walker AI decides
  "who grabs you on which arm"; an earlier build let a third grab the neck,
  dropped as "too much for the player"; shaking a walker off was made simple
  and clearly explained.
- Players (r/PSVR "How do I shake off zombies", r/SaintsAndSinners "What
  actually kills you", Steam discussion 1742265917492234829): free yourself
  by a wide shake or pull of the held arm ("range of movement is more
  important than speed"), by pushing the walker off or braining it with the
  other hand; a walker hurts you over time while you fight it off.

**What already exists to build on** (read in this repo and OBVR):

| Piece | Where | Status |
| --- | --- | --- |
| A walker's landed hit on the player passes AttackHandling 0x005FEBF0 with the walker as attacker (EDI at the armor site) | 4.3, `SkillUseStub` | **measured** ("HELD BACK" for walker hits, 2026-10-27) - the natural trigger of a grab |
| Messages between Walkers and OBVR | 4.3 SKEX, xOBSE MessagingInterface | built one way (Walkers to OBVR); the way back is not |
| `SetRestrained 1`: the actor does not move but keeps thinking; on the player it blocks turning left/right, not up/down | CS wiki SetRestrained | **read**, not tried on a walker in combat |
| `PlayIdle idle forceIdle` (xOBSE): an IDLE record's KF on any actor, queued through ActorAnimData | CS wiki PlayIdle, deepwiki llde/xOBSE `Cmd_PlayIdle_Execute` | **read**; a KF can only come through an IDLE record |
| Custom KF: an animation-only export, the sequence named `SpecialIdle_<name>`, bone priority set high | CS wiki "Blender/Creating a Character Animation", "Exporting Character Animations from Blender" | **read** (old tutorials; whether today's Blender NifTools addon exports Oblivion KF cleanly: **not verified**) |
| Stagger, shove, hand position and speed, hand-to-body contact, the input gate of the player's movement | OBVR (CombatRing, Shove, MeleeHits, 0x0040DC61) | built in OBVR |
| The bite's disease | 4.14 | designed |

**A design, for Nadi to decide:**

1. **Grab** (`GrabLogic.h`, pure): a walker's landed hit on the player
   becomes, by `[Grab] ChancePercent`, a grab of the arm on its side
   instead of the blow's damage. Two arms, so at most two holders (S&S's
   choice); a third and further walkers around a held player count as
   "pressing in".
2. **Held**: a holder roots the player (one already since 2026-10-30)
   (VR: OBVR's input gate; flat: `SetRestrained` on the player, or the
   plugin's own movement hook if the turn block feels bad). The holder is
   restrained before the player, faces the player and plays the hold.
3. **Bite**: a holder not shaken off within `BiteSeconds` bites - damage
   and the infection chance of 4.14 - and holds on.
4. **Overwhelmed**: two holders and `OverwhelmCount` (3?) walkers in
   reach for `OverwhelmSeconds` - the player dies (the engine's own death;
   god mode and essential respected).
5. **Free**: VR - OBVR pulls the held hand toward the holder (the spring
   it already has for weapon weight) and frees it at a wide shake or pull of
   that hand, at a shove or a head blow from the other hand; the walker
   staggers back (OBVR's shove). Flat - attack or block presses fill a
   struggle bar, each costing fatigue; a power attack frees one holder.
   Both: killing the holder frees.

**The animations - the real question:**

| Option | What it gives | Cost and why |
| --- | --- | --- |
| A. None new: the holder restrained, its attack held back, its own idle | the mechanics, no look of a grab | **cheap** - two console-level calls; looks like a walker standing at the player |
| B. Two or three KF made by a script: hold (arms forward, clutching, leaning in), bite (head lunge), maybe pull | a believable grab from a few keyframes per arm and head bone; IDLE records from `tools/esp-write.py`, `PlayIdle` from the plugin | **medium** - pyffi is installed on Linux and writes NIF/KF; new are the KF writer and the poses; risk: whether the engine plays a script-made KF without fixing in NifSkope (NonAccum, priorities, text keys), the look of hand-set keys |
| C. Hand-made in Blender | the best look, like S&S's | **large** - an animator's work; the addon's Oblivion KF export not verified |
| D. Walker's arms bent toward the player's real arm each frame (IK on the walker's skeleton) | in VR the hands sit on the arm wherever it is | **large** - OBVR moves the player's bones, never another actor's; new per-frame bone writing on NPCs, its cost with many walkers unmeasured |

The player needs no animation in VR (OBVR draws the player's arms); flat in
first person a camera shake and the HUD bar would do, a struggle idle for
third person is optional.

**Cost, whole:**

| Part | Cost | Why |
| --- | --- | --- |
| `GrabLogic.h` (arms, holders, timers, bite, overwhelm, struggle) | small | pure logic, flows unit-testable |
| Grab at the walker's landed hit | small | the AttackHandling site is hooked already (4.3) |
| Holding walker and player (restrain, face, keep its attack back) | medium | engine unknown: whether a restrained walker in combat keeps swinging and turning; 4.16's attack tempo may help |
| Animations | B medium / C large / D large | see above |
| OBVR: pulled hand, shake to free, messages back to Walkers | medium | builds on OBVR's spring, shove and contacts; feel only in the headset |
| Flat struggle, bite, death | small | fatigue, damage, Kill, 4.14's disease |
| Harness: walkers around a held player, freed and overwhelmed | medium | OBVR's harness, headless; the feel needs Nadi |

Together **large**, mostly for the animations and the VR feel.
Recommended: A first, as a spike, then B - A answers the engine's unknowns
for little and is a playable grab already; B gives the look without an
animator; C or D only if B looks wrong in the headset. The cheapest step
that settles the open unknown: a harness run in which a walker reaches the
held player with `SetRestrained 1` on both (does it keep attacking or
turning?), and a scan of the vanilla idle KFs for a pose with the arms
forward that B could start from.

Open, Nadi's to decide: instant death when overwhelmed, or bites until
dead; the third walker at the neck (S&S dropped it); whether a grab should
also come from the walkers' own attack start rather than a landed hit.

Decided (Nadi, 2026-10-28: "go a + b. 1) einstellbar wieviele bisse player
aushält, default 3 2) nein 3) treffer"): the player takes `BitesToDie`
bites, the last kills; no walker at the neck; a grab only at a landed hit.

**Built 2026-10-28** (`GrabLogic.h`, `Grab.cpp`, `tools/grab-anims.py`, the
ESP's IDLE 0x94D..0x952):

- The grab: xOBSE's OnHit (the rise's handler) hands each hit on; at the
  next frame a walker's hit on the player grabs by the chance the arm on
  the walker's side (`SideOf`: the player's heading at +0x28), the other
  when that one is held, none when both are. The player's landed blows on a
  holder count toward `StruggleHits`.
- Held: every frame the holder's HighProcess movement flags (+0x1FC) lose
  every step and pace (it stands), the player's lose the run with one
  holder and every step with two (`HeldPlayerFlags`) - nothing is in the
  save, a load starts free.
- The bites: each holder on its own clock; the damage through xOBSE's
  `ModAV2 Health -N` (the damage modifier, its docs via deepwiki), a bite
  that leaves nothing through `Kill <holder>`; god mode (0x0065D820, as
  OBVR reads it) leaves a point. After the last bite every holder lets go.
- The animations (option B): `tools/grab-anims.py` reads the zombie's own
  KFs out of Oblivion - Meshes.bsa and writes WalkersGrabHold.kf
  (Walk01ArmsUp's upper body, a loop at priority 70), WalkersGrabBite.kf
  (the forward power attack's spine, neck and head with the hold's arms, a
  clamp of 1.67 s) and WalkersGrabLetGo.kf (Stagger whole) beneath
  Creatures\Zombie\IdleAnims and MOO\zombie\IdleAnims (MOO's zombie
  skeleton has the same 69 bones by name, read with pyffi). The ESP's IDLE
  records name them, follow the zombie's IdleSway (0002ACCD) in the idle
  tree and carry a condition never true (GetRandomPercent < 0), so no
  zombie picks them on its own. The plugin plays them as xOBSE's PlayIdle
  does (the anim data from the actor's virtual +0x164, then 0x00477DB0
  thiscall (idle, actor, 4, 3), "ret 10h" read with llvm-objdump), the hold
  asked again each second (a no-op while it plays).
- OBVR: the holders go to OBVR as message 'WGRB' (count, then reference
  and arm per holder) whenever one takes hold or lets go; a 'WGFR' from
  OBVR (one word, the holder) lets that one go.
- **VR shake** (Nadi, 2026-10-28: "abschütteln in vr. Ähnlich wie saints and
  sinners"). How Saints & Sinners does it: a walker grabs either arm (two at
  once), the held hand leaves physics and its movement drives the struggle,
  which ends with the walker dislodged and staggering back or the player
  bitten (Skydance on the Unreal Engine tech blog, "The Grapple"); players
  shake the held hand up and down, or push the walker off with the free hand
  (r/SaintsAndSinners kocc1j, Steam discussion 1742265917492234829). Split:
  - OBVR is the sensor: once it runs it sends 'WGVR' 0x52564757 (one word, 1
    in VR); it reads 'WGRB' and, for each held hand, sends 'WGSK'
    0x4B534757 (one word, the arm, 1 left 2 right) at each swing of that
    hand - a reversal of its movement after enough travel and speed, OBVR's
    thresholds. A shove or blow of the free hand on a holder may send
    'WGFR' (that holder), as S&S's push. Pulling the held hand toward the
    holder is OBVR's feel, not needed for the count.
  - Walkers decides (GrabLogic.h StepShake, ShakeStrokesNeeded): per arm,
    `ShakeStrokes` (6) strokes times the crowd and the tiredness of the
    presses' formula, none more than `StruggleGapSeconds` apart, shake that
    arm's holder off (LetGo Shaken, "You break free.", its stagger); each
    stroke costs `ShakeFatigue` (2). After 'WGVR' 1 the grab's line says
    "Shake it off (n)". The Block key and blows still work in VR. Time
    runs out by the bites, as flat.
  - LINK: "VR: swings to shake free" and "VR: fatigue per swing", last in
    the list (indices 66, 67) under the grab's advanced header - 68 in all,
    version 6.
- **One holder roots, no line in VR** (Nadi, 2026-10-30, at the headset: "griff
  kommt zwar aber ich kann einfach weg. und die notification zeile bringts
  auch nicht. sains & sinners machts besser mit der einblendung"; "go A. go
  B"). A: one holder already roots the player (PlayerHold has no Slowed any
  more); walking off frees no one - `TearFreeDistance` is 1000 by default,
  only a jump apart (a door, a teleport) lets go; free by blows, Block, the
  shake or the holder's death. LINK "Let-go distance" 100..3000, version 8.
  B: after 'WGVR' 1 no line is said at all (GrabText false); instead Walkers
  sends OBVR 'WGBT' 0x54424757 at each bite (four words: the arm, the bite,
  BitesToDie, 1 for the last), and OBVR shows grab and bite on the body: a
  jolt in the held hand at 'WGRB', a stronger one and a red flash at
  'WGBT', its stick movement locked while 'WGRB' counts a holder (the
  engine's movement flags do not reach OBVR's own locomotion - not
  verified, OBVR's to check). The room itself cannot be locked. The holder's
  hands on the player's arm (IK on the walker's skeleton) is the next,
  larger step, not built.
- **In reach of the arm** (Nadi, 2026-11-04, "B", OBVR building the grip IK:
  a walker grabs only when it already stands in reach of the arm, a jump only
  if small and forgivable). OBVR streams 'WGHP' 0x50484757 {arm 1/2, the
  forearm's world x, y, z} for both arms ten times a second in VR; at a
  landed hit the walker's nearer shoulder (Bip01 L/R UpperArm, world
  position) to that forearm: within `ReachUnits` (37, OBVR's measure of the
  zombie's arm) it holds as it stands, within `NudgeUnits` (10, OBVR's
  proposal, some 14 cm) more it holds and steps those units closer, beyond it
  is no grab. Flat, or no forearm known within a second: it holds where it
  hit, as before. The test grab still jumps: 30 units ahead of OBVR's forearm along the heading, facing it (in sight - the forearm lies behind the feet in VR).
  INI and LINK (version 12). The 45-unit move of ca2e81f and the 'WGHP'
  answer of e103534 replaced. Neither value tried in the headset.
- **The lunge, no damage** (Nadi, 2026-11-04: "go 1. also greifen die quasi
  normal an aber statt dmg und so halten die einen fest"; OBVR's harness: real
  hits land 69-87 units shoulder to forearm, so B grabbed almost never). A hit
  that grabs gives back the health it took (the player's health as the last
  frame left it, ModAV2 - the engine's damage itself is not stopped, the
  health bar may dip for a frame; a stagger or the hit's sound is not
  stopped either, not measured). In VR beyond `ReachUnits` the walker lunges
  the units it lacks, up to `LungeUnits` (100 since 17:30, first 60), over `LungeSeconds` (0.3) for 60 units and longer at that pace beyond,
  eased out, a MoveTo each frame toward the forearm, turned to it; beyond
  that no grab. LINK version 13 (NudgeUnits gone).
  - Built in Walkers 2026-10-28, unit flows PASS; OBVR's side handed to
    the OBVR session; the feel only in the headset.
- LINK: "Walkers grab", "Chance to grab", "Bites you take" under the header
  Grabbed (version 3, so a save of version 2 takes the INI's values again);
  since 2026-10-28 (Nadi: "können die auch in die link settings?") also
  "Presses to break free" (StrugglePresses 0..10), "Harder per walker"
  (StruggleCrowdStep 0..1), "Fatigue per press" (StruggleFatigue 0..20) and
  "Grab messages" (Messages) - version 4.
- Since 2026-10-28 (Nadi: "GPL-3.0 und ja" to all of them, AGENTS.md's rule)
  every INI setting LINK can show is in the menu: 31 more under six
  "- advanced" headers after the others (the rise's swap timings and
  corpse match, the names and MOO, the horde's radii and headings, the gate
  radius and clearing time, the safeguard and the news, the grab's timings,
  damage, strikes, distances and the crowd's cap and radius) - 66 in all,
  version 5. **INI-only, named:** `Name` (text), `[ReplaceCreatures]` and
  `[ReplaceExceptions]` (lists; their categories are in the menu, 4.6a), `StruggleControl` (a control), the test switches `TestKillSeconds`
  and `TestGrabSeconds`, and the proof and fallback switches `AsCreature`,
  `CloneBase`, `ZombieRace`, `LookAfterSeconds` (the race path behind
  AsCreature=0) and `HoldDeathSound`. `RenameToWalker` and `RenameVanilla`
  take effect at the next start (the records are named once a session).

**Deviations, named:**
- The holder's own blows go on while it holds: the grab does not take the
  hit's damage away (the design's "instead of the blow's damage"); the hold
  at priority 70 covers its swing. Taking the damage away needs a hook in
  the hit's damage path - not looked for.
- A power attack does not free a holder at once: OnHit does not say whether
  the blow was a power attack; every landed blow counts toward StruggleHits.
- A bite at low health can kill before the last bite: a bite is damage, the
  count is when death comes at the latest.
- The bites are forgotten after BiteResetSeconds free - my choice, so a
  fight hours ago does not count; Nadi's to change.
- No infection from a bite: 4.14 is not built.

**Seen in the game** (`harness/grab-hold.txt`, three runs 2026-10-28 06:58-07:04,
Linux, god mode): the grab at the first landed hit, left and right arm by
side, "2 hold, the player rooted"; the bites every 4 s, the third the last,
then both let go and the count starts anew; the slowed player on the stick
backward at a walk ("moved 51 / 81 / 117 units in the last 1.0 s (flags now
0102)") - the per-frame write holds against the player's own input - and
torn free at 160 units; the idle queue taking each of the three idles
("played: 1"). **Not seen:** the rooted player pushing the stick (derived:
the same write), a bite's damage (god mode keeps the health), the lethal
bite without god mode, the player's blows on a holder, MOO's skeleton, and
the animations' look - the holders stood beside the camera, out of the
pictures; "played" says the idle was queued, not how it looks.

**The animations in the picture** (`harness/grab-anims.txt`, 2026-10-28
07:36, with the test switch `[Grab] TestGrabSeconds` - the nearest walker
moved 80 units before the player, turned to face it, grabbing as at a hit;
a run waiting for a landed hit had the walker wander off): the engine plays
all three script-made KFs. The hold: upper body bent forward, both arms
raised and reaching, swaying; the bite: the head lunges at the camera; the
let-go: the stagger carries it back, and the hold's loop ends - it walks
off as itself. **Not right yet:** the hands do not close on the player's
arm - Walk01ArmsUp's arms reach wide past the body, from about a metre.
Nadi, 2026-10-28: "ok erstmal 1., 2. können wir machen wenn 1.
shice ist". **Option 1 built** (`tools/grab-anims.py` GRIP_TARGETS): each
upper arm turned, one turn for the whole loop, so the shoulder-to-hand line
points 50 units ahead at chest height, the hands 24 apart - read off the
skeleton and the keys offline: the left hand from (-24, 43, 101) to (-12,
45, 90), the right from (25, 26, 88) to (12, 32, 94); the sway kept (keyed
interpolators at the B-spline's own times). The test walker stands 62
units before the player. Run 2026-10-28 07:47 (grab-anims, PASS): the arms
come in before the body, the hands low and together at the player's
middle, no longer reaching wide past it. Whether it reads as holding an
arm is the headset's; option D stays the fallback.

**Option D, noted for later** (Nadi, 2026-10-28: "notiere option d"): the
walker's hands bent onto the player's real arm every frame - IK on the
walker's own skeleton, nothing VR in it. The target differs: in VR the
player's arm bones as OBVR sets them from the controller (read off the
player's skeleton, no message needed); flat the arm bone of the player's
own animation - little to see in first person, a hold on the arm in third.
Cost **large** either way: writing another actor's bones each frame is new
(OBVR writes the player's only), its cost with many walkers unmeasured.
Built only if option 1's fixed pose does not hold up in the headset.

**Flat (A + B, Nadi 2026-10-28: "go A + B"):**
- A, the lines on the screen (`Messages=1`): through the console's
  Message, "A walker grabs your left arm! Strike it or mash Block.", "Two
  walkers hold you - you cannot move!", "Bitten! (2 of 3)", "The walkers
  overwhelm you.", "You break free." (`GrabText`).
- B, wrenching free by the key (`StrugglePresses=4`, `StruggleCrowdStep=0.5`,
  `StruggleCrowdMost=3`, `StruggleCrowdRadius=300`, `StruggleGapSeconds=0.8`,
  `StruggleFatigue=5`, `StruggleControl=6` Block): presses of the control,
  none more than 0.8 s apart, and the longest holder lets go ("wrenched
  off"); each press costs 5 fatigue (`ModAV2 Fatigue`). How many (Nadi,
  2026-10-28: "wieviel ausdauer man noch hat und wie viele walker einen
  umzingeln umso schwerer wenn man es nicht in zeit schafft -> death",
  then "go" on the formula): 4 x crowd (1 + 0.5 per walker within 300
  units beyond the first, at most x3) x tiredness (1 fresh to 2 with no
  fatigue left) - one walker fresh 4, three 8, five 12, three with a
  quarter left 14 (`StrugglePressesNeeded`), looked at once a second; the
  number stands in the grab's line ("mash Block (8)"). The time is the
  bites' (no clock of its own, as proposed and agreed): the last kills. The
  presses' own fatigue makes a long struggle harder. Run 2026-10-28 08:18
  (grab-struggle, PASS): one walker near, fatigue full - "1 of 4" .. the
  fourth "wrenched off". Not seen: more walkers near, a tired player, the
  presses' fatigue (god mode kept it at 145). The control's state
  is read as xOBSE's IsControlPressed reads it (OSInputGlobals at
  OSGlobals 0x00B33398 +0x20: the control map's key +0x1B7E and mouse
  button +0x1B9B, the keys +0x18F4, the buttons +0x1B2C), not behind a
  menu. Works for VR players too, with whatever OBVR sends as Block.
Test: `GrabLogicTest` (the struggle's flows, the texts); harness
`grab-struggle.txt` 2026-10-28 08:09 PASS - six presses of the harness's E
(StruggleControl 13, Jump) counted 1..5 of 6, the sixth "wrenched off",
"You break free." on the screen. Not run: the game without OBVR, the
mouse's Block, the grab's own line in a picture.

Test: `GrabLogicTest` (every flow of side, grab, hold, bites, damage, let
go, forgetting, the message), `LinkLogicTest` (the three settings).

### Later (named by Nadi, not in the first build)

- Barricades (28 Days' door locks by Security skill, walkers breaking them).
- Extra guards around the cities.
- Guard parties that attack Oblivion gates and always lose when the player
  is not there.

### 4.20 Ideas of 2026-11-04 - not built, not decided

Proposed by Claude, Nadi: "geil notiere alle ideeen in specs". Each with
what it does in play and its cost; none is decided or started. The
recommendation of that day: first Nadi's headset test and a 0.2.0 release,
then 4.20.1, with 4.20.5 as a cheap side dish.

#### 4.20.1 Walker blood as a disguise - `[Disguise] Enabled=1`, `Seconds=180` - BUILT 2026-11-09

**Walkers down after the raise, again (2026-11-11, Nadi's Windows log):**
13 raised walkers at Whitmond Farm "not up 20 s after the raise", knocked
state 3 (11) or 6 (2), health full, no package, no fight; all of MOO's and
the vanilla looks alike (bases 3700091B..948); never on Linux. Read off
the EXE (the knocked update 0x006545E0, its table at 0x00654C58): 4 thrown,
3 down - the get-up idle looked for (IdleManager 0x00521450; none: "No
'GetUp' animation found for actor '%s'." and it stays 3), 5 the get-up
playing - back to 3 when the animation stops before its end, 6 the blend
out - to 0 when done. The zombies' get-up idles exist for both skeletons
(Oblivion.esm 00092159/0009215A Creatures\Zombie, MOO.esp
MOOIdleZombieGetUpFaceUp/Down MOO\zombie; IsFacingUp ==/!= 1, fn 107 != 0),
so "none found" is not the likely branch; a get-up stopped before its end
and tried again is (Nadi's "twitching"). Built: the walk rule (a run turned
to a walk, every frame) leaves a walker that gets up alone
(`WalkRuleApplies`; it turned some walkers' runs 4000+ times); and the
raise watch keeps the get-up's trail (`NoteKnocked`: tries into 5, falls
back 5 to 3, the walk rule's held-back rewrites while down), told in the
"not up" line. RiseLogicTest TestKnockedTrail. Not shown yet that this is
the cause - the next Windows log's "not up" lines will tell (tries and
falls back counted).

**LINK values lost, 2026-11-11 (Nadi's Windows log, found by OBVR):** two
loads read `ini_version` 32 and every setting 0 - every slider to its
least (rise off, hordes off, speed 0.2); a load of the same session's day
before had read good values; never seen in older logs. OBVR writes no quest
variables (its laser only clicks LINK's menu). Cause open; candidates: a
save holding zeros, or b021941's first sync at the first tick after a load
reading before the engine restored the quest's variables. Guard
(`LinkLooksEmpty`, `StartOf(..., empty)`, LinkLogicTest TestEmpty): this
version but every setting with a least above 0 reading 0 - the INI's values
go in ("the save had this version but no values (guard)"). Diagnosis: the
first look logs the frames since the load, the version, how many variables
were found and two raw values. Nadi (2026-11-11): the sliders could not be
moved on Windows (only to their max), so Nadi pressed LINK's Defaults - LINK
runs Data\OblivionWalkers.ini as a batch (LINK.esp
LINKOnClickGenericModsConfigMenuDefaultsLoadIniFunctionScript). Harness
`link-save-load.txt` (18:5x, Linux, LINK++): that batch, a save, two loads -
each load "first look 1 frames after the load - version 32, 174 of 174
variables there, values set", "the save's values decide", no change after:
the first tick reads the save's values, and they survive. The Windows zeros
are not reproduced; open (the Windows LINK, the save Nadi loaded). Again
2026-11-12 09:56 with 5ba1a32: PASS - the checker
(tools/link-save-load-check.py) judges only the script's two reloads; the
harness's own save loads before them with no Walkers values (version 0,
EMPTY - right there, the guard writes the INI's).

**Bug fixed 2026-11-11 (Nadi, Windows):** in a hand-to-hand fight a beaten
NPC (00023502) fell by the player's hands and the disguise came on - log
"Disguise: OBVR's gesture smeared from 00023502", "on (OBVR's gesture)".
Cause: Walkers took OBVR's 'WGBL' as it came; OBVR's side says "OBVR only
sends dead bodies; which of them count is Walkers' call" (OBVR
vr/WalkersDisguise.h), and Walkers never made that call. Now
(`SmearAccepted`, DisguiseLogicTest TestSmear) the corpse must be a walker
and dead, as for the dialog; otherwise "no disguise (walker 0, dead 0)".
That OBVR took a knocked-down, living NPC for a dead body is OBVR's to look
at (told).

The player smears himself with a fallen walker's blood (activates its
corpse, a choice in a small menu or a held activate): for a few game
minutes the walkers take him for one of theirs and leave him be - until he
strikes one, or it rains, or the time runs out. Sneaking through a horde
becomes a thing. Cost **medium**: the corpse's activation caught (an
activate hook or a script on the walker records), the walkers made
peaceful to the player for the time (their aggression or a faction
relation, measured first - the "peaceful walkers" bug of 7a shows a faction
change does it), a screen tint and a line while it lasts; unit flows for
the clock and what ends it, a harness walking the player through walkers.
Open: what counts as "strikes one" in VR (OBVR's hits), whether the guards
mind.

**Built 2026-11-09** (Nadi: "go 4.20.1"; then: the time in real minutes -
"echte", 3 game minutes being 6 real seconds at the game's TimeScale 30; a
confirm dialog - "ok mit confirm dialog, also iwas wie do you want to rub
..."; the walkers fighting stop - "ok"; any rain ends it - "jo").
`DisguiseLogic.h`, `Disguise.cpp`, `DisguiseLogicTest`; INI `[Disguise]
Enabled=1`, `Seconds=180`, `Test=0` (a test switch); LINK 167..168 (version
29, 169 settings).
- Asked: the player, sneaking, activates a dead walker (xOBSE's OnActivate:
  arg0 the activated, arg1 the activator - measured, the run below). The
  dialog is the game's own message box (xOBSE GameAPI.cpp for 1.2.416:
  ShowMessageBox 0x00579C10 with its callback 0x005003E0, the button pressed
  at 0x00B09E24, 0xFF none - as xOBSE's MessageBoxEx sets it up), "Rub it on"
  / "Leave it", the answer read each frame. Normal activation loots as ever
  (the loot window still opens: OnActivate only tells).
- On: Seconds real seconds (the frame's time); the slow aggression (4.21)
  skips the player as a target; with the slow aggression off the walker
  records' aggression is held at 0 while it lasts; no grab; the walkers in
  combat near are told StopCombat once (all of them - also those fighting
  someone else; they turn on that one again by the slow aggression); the
  ability "Walker Blood" (ESP SPEL 0xA45, a copy of SEAbOrderKnight2 with
  Resist Disease 1 %) on the player; OBVR told ('WGDS' 1/0).
- Ends: the time; the player striking a walker (OnHit); swimming (the
  process's movement flag 0x800); rain outdoors (the sky's weather,
  precipitation 3 at TESWeather +0x53); switched off. A line for each.
- VR: OBVR's gesture sends 'WGBL' (the corpse) - the disguise on without the
  dialog; OBVR's side (the gesture, the dark rim, blood on the hands) is
  OBVR's to build.
- The movement flags are read at the process's +0x1FC (16 bits), as OBVR
  reads its sneak eye. Calling BaseProcess::GetMovementFlags through its
  vtable slot 0xAF returned garbage and broke the frame (run 14:37: the
  disguise ended in the frame it began) - not used.
- Harness `disguise` (tools/disguise-harness.sh: Test=1, Seconds=40),
  2026-11-09, Linux headless, **PASS** (14:5x): left Ctrl held, the player
  activates a living walker - "OnActivate - FF000F86 and 00000014 (the player
  the second; walker 1, dead 0, movement flags 00000400)": the order and the
  sneak flag; the walker turns on the player (slow aggression, 10.1 s); the
  dialog shown 25 s after the load, answered by the console's
  SetButtonPressed 0 - "button 0", "on - 40 real seconds", "1 walkers
  fighting told StopCombat"; no "turns on" for 40 s with the walker moved to
  600 units; "off - The walker blood has dried"; moved back to 600, "turns
  on 00000014, near it 7.1 s".
- The blood shown (Nadi, 2026-11-09: "A + C machen wir doch eine schwarz
  rote vignette 3 min und bild dunkler auch"): A, flat and in VR - Oblivion.esm's
  effectDamage (000C7941, a dark red membrane: fill b9 00 00, edge 71 00 00,
  no particles) played on the player by PlayMagicShaderVisuals for Seconds,
  stopped at the end, played anew when smeared again; C, in VR - the
  vignette black and red, the picture darker and blood on the hands, OBVR's
  on 'WGDS' (Nadi's go there, 2026-11-09). Flat, no vignette and no darker
  picture: Oblivion has no screen effect for it - a full-screen HUD tile of
  our own would be medium, offered - WON'T DO (Nadi, 2026-11-09). Harness disguise again, PASS:
  "PlayMagicShaderVisuals 000C7941 40", then "StopMagicShaderVisuals" at
  the end (the console answers 0 either way, as for AddScriptPackage) - how
  it looks is not seen (headless).
- OBVR's side, 2026-11-09 (OBVR 3ec71a4, OBVR.dll 0d413a80; its harness
  walkers-disguise, Linux headless, PASS by OBVR's report): its gesture sent
  'WGBL' FF000F89, taken here - "on (OBVR's gesture) - 40 real seconds" -
  'WGDS' 1 and 0 received there, the vignette in and out. Blood on the
  hands: OBVR laid a decal on the first-person hand, not seen in its
  pictures at first; seen since OBVR e39911b (OBVR.dll a68625b3, its run
  through our Test=1 dialog, by OBVR's report).
- Not seen: the dialog in the real flow (a dead walker activated while
  sneaking - the run offers it as that would), the rain and the swim ends
  (the run stood indoors, precipitation 1), the ability's icon, the
  StopCombat ending a fight in the picture (headless), the headset, OBVR's
  gesture.

#### 4.20.2 Noise draws them - `[Noise] Enabled=1`, `Radius=1200`, `SearchSeconds=30`, `TravelSeconds=60` - BUILT 2026-11-05

A blow that lands, a spell cast and a thing thrown in VR draw the hordes
near it. Nadi, 2026-11-05: "go 5", in the INI and LINK, on by default.

How (`NoiseLogic.h`, `HordeLogic.h` HearNoise and StepHorde, `Horde.cpp`,
`Rise.cpp`):
- The noises: xOBSE's OnHit (where the hit actor stands), OnSpellCast and
  OnScrollCast (where the caster stands; the spell's blow, where it lands,
  comes as an OnHit), and OBVR's 'WNOI' (16 bytes: x, y, z floats, a kind
  word 1 = thrown; the player's worldspace). Outdoors only - the hordes are.
  Queued as they come, a noise within SearchUnits of one queued already
  dropped, heard at the horde's next look (once a second).
- Heard by every group with a fit walker (not fighting) within `Radius` in
  the same worldspace. Its marker goes on the spot, the leader is led there,
  its followers follow. On the spot (ReachUnits, 300) - or after
  `TravelSeconds` on the way - they search for `SearchSeconds`, the marker
  hopping within 400 units of the spot every 10 s; then the marker goes
  LeadUnits ahead again (a group that held a gate holds it again).
- A noise within 400 units of the spot a group searches makes the search
  last anew (a fight going on); one farther off draws it on.
- A walker that sees the player fights as ever: the engine's combat makes it
  unfit, it drops out of its group (4.11).
- LINK (version 19): `ini_noise_enabled`, `ini_noise_radius` (200-5000),
  `ini_noise_search` (5-120 s), the horde configured anew on a change.

Deviations from the design of 2026-11-05, none silent:
- Per group, not per walker: a group goes as a whole when one of its fit
  walkers hears - the horde's markers and packages are reused, no new
  package per walker. Walkers the horde does not hold (low process, inside)
  do not react.
- Spells are heard at the caster (OnSpellCast), not through
  OnMagicEffectHit: the latter also comes for effects not cast at that
  moment (derived from xOBSE's EventManager - it marks every magic effect
  applied; not measured in the game).
- The throw: Walkers takes 'WNOI'; OBVR sends it since its 8d6d2a2
  (2026-11-05, `[Hands] ThrowNoise=1`): once a throw, at its first hard stop
  or where it comes to rest - OBVR's harness throw-noise-weapon: "'WNOI' to
  Walkers taken" (OBVR's measurement, not run here).

Measured (harness/noise-draws.txt through tools/noise-harness.sh, Linux,
headless, 2026-11-05 14:20, PASS): some hundred walkers out at Tamriel
-29,5, three attacking the untouchable player. 33 noises heard (blows and
spells - the spells a fight's off to the south-west); groups drawn from
1057 and 1328 units away ("marker to ..., on the noise for ..."); group 10
at the noise and searching after 1 to 13 s, drawn on as its fight moved.
Not seen in the game: a search running out (each fight went on through the
run; NoiseLogicTest covers it), the throw, the headset. The first run
(14:14, with tdetect) had no blow land at all; the second (14:17) showed the
fighters' own group counted as hearing - since then only fit walkers hear.

#### 4.20.3 Infection - see 4.14

Back on the list as an idea of that day (Nadi, 2026-10-26: at the very end).
A bite infects; the player who dies infected rises as a walker (a game over,
or a curse to cure); a chapel or a potion cures. Cost **medium**.

#### 4.20.4 Walker kinds - `[Kinds] RunnerPercent=2`, `BloatedPercent=5`, `ArmoredPercent=5` - WON'T DO (Nadi, 2026-11-09: the design does not please him; kept here)

Rare kinds among the spawns and the risen: a runner (runs - the exception
to 4.4), a bloated one (a poison cloud where it falls), an armored one (a
helmet - only a hard blow to the head counts, or the cut). Cost **medium
each**: the records and the rules are there (the looks, the pace, 4.17),
new are each kind's effect, its look and its share in the lists; unit flows
for the shares, a harness per kind.

#### 4.20.5 Nights are worse - `[Night] Enabled=1`, `SpeedMultiplier=1.3`, `SpawnPercent=150`, `HordeLeadPercent=150`, `StartHour=20`, `EndHour=6`, `RampHours=1` - BUILT 2026-11-05

At night the walkers are quicker, the spawns give more, the hordes move on
farther; dawn calms them. Nadi, 2026-11-05: "go 3", in the INI and LINK, on
by default.

How (`NightLogic.h`, `Rise.cpp` StepNight, `Replace.cpp`, `Horde.cpp`):
- Once a second the hour (GameHour off GameDaysPassed's clock) gives the
  night's share: 0 by day, 1 at full night, rising over `RampHours` after
  `StartHour` and falling over `RampHours` before `EndHour` (across midnight
  when the start is the later hour; start and end alike: no night). In 12
  steps a ramp hour - the records and the list are written only when the
  step changes.
- The pace: the 64 walker records' Speed (4.4) at `[Zombies]
  SpeedMultiplier` times the night's factor (up to `SpeedMultiplier` 1.3).
  Measured: a live walker takes the record's new Speed within the 2 s of
  the log (below).
- The spawns: each count slot of the variant list (4.6) at `SpawnPercent`
  of the day's, rounded, at most 20 (`kNightWalkersPerSpawnMost`; the day's
  most is 10) - the defaults' 1..10 become 2..15.
- The hordes: the marker `HordeLeadPercent` of `[Horde] LeadUnits` ahead
  (a guess at "move farther", Nadi's word; the pace makes them cover more
  ground on its own too). Not seen in a run with a horde yet.
- The rumor: the ESP's GLOB `WalkersNight` (local 0x9D7) is 1 while
  `Enabled`, an INFO of the Rumors topic (0x9D8) said while it is 1 - at
  random among the vanilla rumors (DATA flags 0x02, as Oblivion.esm's 76
  rumors without a condition), not before them as the siege's are. Not
  heard in the game yet.
- Not changed: the grab's chance, the siege's rules. The siege's walkers
  share the walker records, so they are quicker at night too (derived; the
  pace has one value per record).
- LINK (version 18): on/off, the pace, the spawns, the horde's lead, the
  start and the end hour - live, the next second's step applies them.
  `RampHours` only in the INI. LINK's slider holds the pace to 0.5..2.0: an
  INI value past it is read back clamped once LINK is loaded (3 read as 2,
  14:05).

Tests: `NightLogicTest` (the hours, the ramps, across midnight or not, no
night, off, the clock unknown, the steps, the factors, the counts),
`LinkLogicTest` (the six at 128..133). Harness `night-pace.txt` through
`tools/night-harness.sh` (`SpeedMultiplier=2`, `RampHours=0`), PASS
2026-11-05 14:12: noon "step 0 of 12", 1:00 "step 12 of 12 - pace x2.00,
spawns 150 %, the horde's lead x1.50", record 26000803 from 10 to 19, the
counts "2 3 5 6 8 9 11 12 14 15 (150 % of the day's)", 12:00 back to 10 and
"1 2 ... 10"; the walker (record 2600091B) at 97, 81, 112 units/s at night,
35 to 84 (mean about 55) by day after. Open: the headset's feel, a horde at
night, the rumor heard.

#### 4.20.6 Survivors' camps - `[Survivors] Enabled=1` - step 1 (defending) BUILT 2026-11-05, step 2 (escort, things, news, camp life) BUILT 2026-11-08

Groups of refugees on the roads and in small camps, to escort to a city or
to hold against a horde; a camp overrun becomes walkers. Cost **large**:
NPC groups, their packages and places, the fight's outcome, the news.
Nadi, 2026-11-05: "go 4.20.6 (default on)". Built as the design's first
step - the camps and their defence; the escort (step 2) is not built.

How (`CampLogic.h`, `CampPlaces.h`, `CampSpots.h`, `Camps.cpp`,
`tools/camp-places.py`, `tools/esp-write.py`):
- Places: twelve, proposed by `tools/camp-places.py` off Oblivion.esm's
  roads (the ROAD record's points and links, sampled every 1000 units): at
  least 9000 units from every city gate, 2500 from every door, 2000 from
  every map marker, moved 450 units off the road to its flatter side, the
  land within 400 units varying at most 90 (LAND VHGT); each the farthest
  from those picked before. Named after the nearest map marker (no Oblivion
  gate's): near Hrota Cave, Walker Camp, Darkfathom Cave, Ceyatatar,
  Crestbridge Camp, Bruma Caverns, Pillaged Mine, Bawn, Mortal Camp, Fort
  Urasek, Mingo Cave, Dragonclaw Rock. Not picked by Nadi yet (the "still to
  settle" below) - a place is a row of `CampPlaces.h`; the ESP and
  `CampSpots.h` are written anew from it.
- The ESP: fourteen refugee bases (copies of Oblivion.esm's generic bandits
  and marauders for faces, races and sexes - six men, six women, a trading
  man and woman - without factions, packages, scripts, spells and things;
  "Refugee", generic so the rise takes them, aggression 5, confidence 70,
  dressed in lower-class clothes with a rusty weapon). Each camp in
  Tamriel's persistent cell (00023777, the ESP carries Tamriel's WRLD record
  verbatim but its OFST table): thirteen people (six men, six women, the
  trader - persistent, initially disabled), a map marker "Refugee Camp"
  (hidden until found), a campfire (DExteriorCampFire300, the flame node,
  three log piles), two tents with a bedroll each, two bedrolls by the fire,
  each on the land's height. The trader sells as Thoronir (services 0x359F)
  from one merchant chest in the holding cell (XMRC). A pool of 24 walkers
  (two camps of twelve), two markers and two travel packages in the holding
  cell.
- The roster: PeoplePerCamp (2..6) of the slots, WomenPercent of them women
  (rounded half up), and the trader (Trader). A living camp nobody of which
  is lost takes a changed setting at once; one that lost people when it
  comes back.
- Attacks: each new game day, each living camp by AttackChancePercent, at a
  random hour of that day; AttackWalkersMin..Max walkers. The camp shown
  (the player within 6000 units, outdoors, at most CampsAttackedAtOnce of
  them, the nearest first): up to twelve walkers at once out of the pool on
  a ring 1600 units out, away from the road, led at the camp by the travel
  package (the marker moved onto the camp's map marker); each walker ended
  (4.17) counts off, the next comes out; no horde takes them (busy). Not
  shown: the toll each game hour - RefugeeKillsPerHour walkers cut down (a
  part carried), one refugee lost by LossPercentPerHour (disabled).
- Ends: the last walker ended with a refugee alive holds the camp; shown
  during the attack it is defended - ModPCFame FamePoints (RewardFame),
  Gold (RewardGold) and always a line ("The refugees near ... are safe") and
  UIQuestUpdate's sound; held away, nothing. The last refugee dead (in the
  game: each step reads the people of a camp the player is at) overruns it:
  those killed in the game rise (generic, the safeguard leaves them alone -
  `Victim::campPerson`); the walkers left and, away, the ones lost stay at
  the camp, among its tents when the player comes (the pool). Each new day
  an overrun camp comes back by ReturnChancePercent: its dead raised
  (Resurrect), stripped and dressed anew (the rise moved their things onto
  their walkers), all enabled where they lay.
- Co-save "CAMP" v1: the last day rolled, per camp status, roster, lost,
  walkers left, the coming attack, the toll's day and carry.
- LINK (version 20): all fifteen (137..151), live. `TestCamp` only in the
  INI (a test switch).

Deviations from the design, none silent:
- The escort, "gold or things" and the news: built 2026-11-08 (step 2,
  below).
- Rewards come only for an attack the player was at when it was shown; a
  camp that holds while he is away gives none.
- The end rule at camps (4.17): with DieOnlyBeheaded=1 and OBVR cutting
  heads, a walker the refugees felled got up again - the run of 14:56 below,
  no attack could end. Nadi, 2026-11-05: "go A, aber der kopf fliegt einfach
  ab egal ob trifft oder nicht beim kill": a walker felled by a camp's
  refugee ends (EndLogic.h `EndedByRefugee`, its killer one of the camps'
  people), and OBVR is asked to cut its head off wherever the blow landed -
  'WGCT' to OBVR, one word, the walker's reference, sent the frame after the
  death; OBVR answers with its 'WGHD' as for a cut of its own. OBVR's side:
  its adcdbda (2026-11-05) - camp-defend twice PASS on OBVR's side, every
  'WGCT' walker "its head cut" and its 'WGHD' taken; a pool walker raised
  again gets its head back (the engine rebuilds it at the Resurrect, OBVR
  forgets the cut of an actor alive again - its dismember-resurrect PASS).
  OBVR's measurements, not run here. OBVR notes its roster stops at 64
  actors (a camp attack had 142): 'WGCT' works around it, its killing-blow
  search does not yet.
- The refugees stood where they were put (no packages) until 2026-11-08:
  since then they sleep and wander about where they stand (step 2, below).

Measured (harness/camp-defend.txt through tools/camp-harness.sh, Linux,
headless, 2026-11-05, PASS both): the twelve camps set up at the load (7
enabled, 6 disabled each - roster 11C7: three men, three women, the trader).
14:56, the INI's DieOnlyBeheaded=1 and OBVR cutting heads: TestCamp=7
attacked, the player at it, six walkers out on the ring (MoveTo answered 1
each), the refugees felled all six (their killers the refugees' IDs), each
"down - it gets up again"; a refugee killed rose as walker 26000938 - none
ended, so the attack could not end. 15:00, CAMP_ENDS=1 (DieOnlyBeheaded=0):
two refugees killed by walkers (both rising), the six walkers ended one by
one, "camp 07 near Bawn defended ... (+1 fame, 150 gold)". Found and fixed on
the way: the walkers were led in the step they came out - now the step
after. The console answers 0 for AddScriptPackage and PlaySound whether they
take or not (the horde's lines say the same of AddScriptPackage): the walkers
reached the camp and fought; the sound not heard (headless).
Not seen in the game: the toll away, an overrun, a camp coming back (the dead
raised and dressed), the trader's barter, the map markers on the map, the
props' looks and collision, the reward's gold and fame in the player's
stats, the headset. CampLogicTest covers the flows of the decisions.

15:1x, after "go A" (DieOnlyBeheaded=1, OBVR cutting): five walkers felled by
the refugees, each "felled by a refugee - OBVR asked to cut its head ('WGCT'
dispatched: 1)" and "ended at camp 07 ... N left"; one refugee dead (rising);
the sixth walker still fighting when the run ended. The head flying off not
seen (OBVR does not handle 'WGCT' yet; headless).

Open for Nadi: the escort (step 2) - built 2026-11-08, below.

**Step 2, BUILT 2026-11-08** (Nadi, 2026-11-08: "go A B C D. 1) passt, und
reward gibts/skaliert je nachdem wieviele überleben. 2) ja" - A the escort,
B things, C the news, D the refugees' camp life; 1 the failure rule proposed
- all dead, or left behind farther than 5000 units; 2 a reward of its own on
arrival). Settings (INI and LINK 160..165, LINK version 27, 166 settings):
`RewardThings=1`, `Escort=1`, `EscortFame=2`, `EscortGold=300`,
`EscortBehindUnits=5000`, `EscortStayDays=7`; test switches INI only:
`TestEscort=N`, `TestEscortBehind=1`.
- B, things: a defended camp gives one thing, an escort one for each two
  who made it (rounded up). A thing is an entry of one of Oblivion.esm's
  LL1LootWeapon100 (00032D6E), LL1LootArmor100 (00032D79) or
  LL1LootPotions2Average (00058F36), drawn at random, picked by the plugin
  for the player's level (`PickLeveled`: the top level at or below his, and
  every entry down to 8 below it; nested lists followed) and given by
  AddItem. Derived, not read off the engine: the 8 is the game's default
  iLevItemLevelDifferenceMax (UESP's leveled lists page), the player's level
  read at his TESNPC's TESActorBaseData +0x0E (xOBSE GameForms.h) - logged at
  each thing ("at the player's level N"). Not used: AddItem with the list
  itself (whether the engine resolves a list there is not documented - CS
  wiki AddItem says nothing; xOBSE's CalcLeveledItem exists but is a script
  function).
- C, the news: two Courier editions, "Refugees Saved on the Road!" (a camp
  defended or brought to a city) and "A Refugee Camp Overrun" - the camps'
  latest within RecentDays, after the sieges and the attacked cities, before
  a horde heading (`ChooseEdition`; co-save NEWS version 4). The books are
  generic: they name no camp (the editions are pre-written ESP books). A
  rumor at random among the others while the camps are on (global
  WalkersCamps).
- D, camp life: the refugees' bases carry two packages - sleep near where
  they stand at night (a copy of aaaSleepCurrent22x8, 000A3A5A: 22:00 for 8
  hours, 1000 units) and wander about it otherwise (TWander, 000177D6, at 600
  units); "EvaluatePackage" after each Enable, so "where they stand" is the
  camp after a kit moved. Whether they lie down on the camp's bedrolls and
  how it looks: not seen (headless).
- A, the escort: the refugees' greeting (GREETING, 000000C8, two lines with
  the speaker one of the 14 refugee bases by GetIsID, OR'd, and the global
  WalkersEscortOffer at 1) asks to be led to the city and adds the topic
  "Safety"; its line's result script sets WalkersEscortAsk to 1 (the
  compiled bytes of Oblivion.esm's INFO 000A343E "set HighwaymanGotMoney to
  1", its SCRO swapped). The plugin sets the offer (1 while a living,
  unattacked camp with a kit is within 3000 units and no escort runs, 2 on
  the way - their greeting then "Keep going ..."), reads the ask, and begins
  the escort of the nearest such camp to the city gate whose outside spot is
  nearest the camp (`NearestGate`). Its people get the follow package
  (FollowPlayer's copy, 200 units) by AddScriptPackage, sent again every
  5 s (it does not take in dialogue - CS wiki AddScriptPackage). Each second
  outdoors: the nearest of them farther than EscortBehindUnits from the
  player fails it - RemoveScriptPackage, their kit freed, the camp living
  again (set up anew when the player comes); all dead fails it - the camp
  empty (`Left`), its dead rise as any; one within 1500 units of the gate
  brings them - fame and gold scaled by those who made it (`ScaledReward`,
  half up), things, the line "You brought N of M refugees safe to <gate>",
  the quest sound, the news; RemoveScriptPackage, they wander by the gate.
  Their kit stays with them while the player is within 18000 units of the
  gate, then is freed (they are in the city, unseen); EscortStayDays after
  the arrival they leave the game, the camp `Left` - settled again by
  ReturnChancePercent as an overrun camp. One escort at a time. Co-save
  CAMP version 3 (the escort's camp, gate, those set out, arrival day, kit;
  version 2 read with none); a save loaded on the way keeps the kit where
  its people are.
- Deviation, said now: "stays 7 game days in the city" - they stay by the
  gate outside while the player is near, then unseen; they are not moved
  into the city's worldspace (where inside is not chosen, and a MoveTo into
  another worldspace for 4 kits is unmeasured). Cheap to change if wanted.
  **Changed 2026-11-09** (Nadi: "Eskorte endet in stadt als toggle default
  an"): `EscortIntoCity=1` (INI and LINK 169, LINK version 30, 170
  settings). Arrived, they are moved into the city through the gate - MoveTo
  its city-side door with the offset of the spot the Tamriel-side door's own
  teleport puts one on (tools/city-gates.py, CityGates.h inDx/inDy/inDz),
  side by side - and wander its streets. Their kit is out while the player
  walks the city's worldspace (the city-side door's) or stands within 18000
  units of the gate outside (`EscortKitWanted`); freed otherwise and put back
  in the city's streets when he comes again (SetUpKit); EscortStayDays on
  they leave. Off: as before, by the gate. On the way the escorted kit is now
  kept wherever the player goes - before, a door into a house freed it (the
  distances read -1 indoors).
  Harness camp-escort 2026-11-09, PASS: "7 taken into the city by Skingrad
  West Gate (MoveTo its city-side door 00007DE0)", the line "... - they go
  into the city"; 45 s after the load all 7 in worldspace 0001C31D
  (Skingrad's) with the player outside; the player taken in, all 7 there,
  325-573 units from him. Not seen: how they look and walk there, the kit
  put back on a second visit, the 7 days' end in the city.
- Unknowns, for the harness and the headset: whether the greeting wins over
  the vanilla greetings for a refugee (PNAM none - first in the topic - as
  the siege's rumors come first; not measured), whether the follow package
  holds across a load, whether the followers keep up through doors.
- Harness `camp-escort` (tools/camp-harness.sh CAMP_SCENARIO=escort, with
  ESCORT_BEHIND=1 the failure): the ask set as the yes would, the distance
  after 20 s, then arrival at the gate (or the failure).
- Harness `camp-escort` 2026-11-08 20:4x, Linux headless, **PASS**: camp 07
  near Wellspring Cave asked (offer 1), the escort begun to Imperial City
  Prison Gate, AddScriptPackage to 7; one refugee killed on the way by a
  walker near (slot 1, rising); 20 s after the ask the six living stood 197
  to 699 units from the player (set out some 1500 off) - **they follow**;
  taken to the gate: "You brought 6 of 7 refugees safe to Imperial City
  Prison Gate (+2 fame, 257 gold, some of their things)" - 2 x 6/7 = 1.7 to 2,
  300 x 6/7 = 257; the things FurGreaves and IronBoots off LL1LootArmor100 at
  the player's level 1 (read: plausible for the harness save, not checked
  against the game's own). The third drew nothing off
  LL1LootPotions2Average (its entries start at level 2) - since then the
  next list is tried. Not run: the failure (ESCORT_BEHIND=1 - Nadi stopped
  the session for Windows), the greeting and topic in dialogue, camp life
  (sleep, wander), the news books, the headset.
- Harness camp-escort with ESCORT_BEHIND=1, 2026-11-09, four runs: the
  failure PASSes each time ("left behind; 7 go back to the camp" once the
  player is 7000 off).
- **Bug - the follow was unreliable (fixed below)** (the same four runs): 20 s after
  the ask most had not come - 6 of 7 at 1170-1550 (run 1), 6 of 7 at
  1330-1835 with the resend off (EscortFollowSeconds=0, run 2: the resend is
  not the cause), 6 of 7 at 1810-2150 (run 3), 4 of 7 at 1400-1560 (run 4).
  The probe (Horde.cpp ActorPackageNow) read what they run: those near the
  player the follow package (26000A42); the others their own wander
  (26000A43) - the script package gone - or a package the engine made at
  run time (FF00xxxx); none in combat. The run of 2026-11-08 (all six near)
  had a fight at the camp. Not known yet: why the script package drops
  (AddScriptPackage keeps it "until it is done" - CS wiki; FollowPlayer's
  PKDT flags 0x00400004, must complete) and what the FF packages are. Many
  walkers were near (99 loaded, 12 hordes).
  Measured 2026-11-09 (probe each second for 20 s, TestEscort): the three
  that came ran WalkersRefugeeWander (type 5) at the ask, then the follow
  package (type 1) from the next second and closed in (1544 to 190 units in
  7 s). The four that stayed ran a package the engine made (FF00xxxx) of
  type 18 - past xOBSE's enum (Find 0 .. CombatController 12, 0x0D) - from
  before the ask to the end, two of them sharing one (slots 0 and 12, slots
  1 and 6), none in combat, not moving. Derived: two refugees talking to
  each other (an engine-made package shared by a pair, an interrupt;
  AddScriptPackage does not take during one - CS wiki). Not read off the
  engine: what type 18 is. **Read 2026-11-14:** the handler of
  GetCurrentAIPackage (0x004F78B0, the command table's entry at 0x00B0D9F0)
  switches on the package's byte at +0x20 over 33 types (jump table
  0x004F7A6C) and returns the numbers the CS wiki lists for the command
  (cs.uesp.net/wiki/GetCurrentAIPackage): the byte 18 gives 6, DIALOGUE -
  the talk between two, as derived; the byte 20 gives 12, GREET; 12 gives 5
  COMBAT, 13 COMBAT_LOW, 14 ACTIVATE, 15 ALARM, 16 FLEE, 17 TRESPASS, 19
  SPECTATOR, 21 GET_UP, 0 to 11 as xOBSE's enum.
  **Fixed 2026-11-09** (Nadi: "a"): at the first look a second after the
  ask, then every EscortFollowSeconds, one running a package the engine made
  (its ID's top byte 0xFF) and not fighting is disabled, enabled the next
  second and given the follow (`EscortResets`; re-enabled at once when the
  escort ends in that second). Harness camp-escort twice, **PASS**: 6 of 7
  held by type 18 each run, all reset; 20 s after the ask all 7 within
  148-262 units of the player (the probe: they closed in from 1100-1700 in
  some 12 s); the failure run "left behind"; the arrival run "You brought
  7 of 7 refugees safe to Bravil (+2 fame, 300 gold, some of their things)" -
  four things, all at the player's level 1. Not seen: the blink of the reset
  (headless).

Dynamic camps (Nadi, 2026-11-05/06: "Go dynamic") - **BUILT 2026-11-06**,
props open (below). `CampCount` default 64 (INI and LINK, LINK version 21,
153 settings), `CampSpacingUnits` 10000 (about 140 m, INI only; Nadi: "ok").
- Places: `tools/camp-places.py` prints `src/CampCandidates.h` - 140
  candidates (21 by the roads, 119 off them): flat land above the water,
  within 12000 units of a road point (Tamriel's land goes on past the border
  and up the peaks; the first list without it put camps at 283136,-107008 and
  z 49808), 450 units clear of every tree, rock and other solid reference and
  each prop 300, away from gates, doors and map markers, 2500 apart. Each
  carries its props', people's and walker spots' heights.
- Measured off the file: the land the player reaches, free of trees and
  rocks, holds only 64 to 71 camps 10000 apart (200 random orders of the 140);
  with 900 units clear only some 35. So 64 at 140 m is at the edge:
  `RollCampPlaces` tries up to 8 orders and keeps the one placing most; a
  camp left without a place is out of play (logged).
- Rolled once per game (a new game, or CampCount raised), kept in the co-save
  'CAMP' version 2 (64 camps, 28 bytes each, the place added). Version 1 (the
  twelve fixed camps) is not read: those camps are rolled anew.
- ESP (since Nadi's "A", 2026-11-06, below): at every candidate its map
  marker (persistent, initially disabled, hidden until found, 0xAA7 + the
  candidate) and its props in their exterior cells (156 cells' CELL records
  copied from Oblivion.esm, nested in their blocks and sub-blocks), the
  marker their enable parent. The plugin moves nothing: it enables the
  markers of the candidates in play and disables the rest. The plain ESP
  lays out all eleven props (1540 references, their IDs past 0xFFF - only
  the props, which the plugin never looks up); the ESL eight (one log pile
  of three, one bedroll by the fire of two: 1120, the last ID 0xF93) - Nadi,
  2026-11-06: "Mach die esp großzügiger. und die esl light".
- 4 kits of 13 people (persistent, initially disabled). A kit goes to a camp
  within 14000 units of the player, the nearest first, and is freed past
  18000 (`ChooseCampKits`); 52 refugees instead of 156. A kit's dead are
  raised and dressed before it moves and taken off the rise's list
  (`UnlistRising`).
- `TestCamp=N` now also takes the player to camp N, 30 s after the load (the
  harness cannot know where it was rolled), and 15 s after the attack drops
  the player from 600 units onto the camp's first tent, then onto the ground
  toward the road.
- Harness `camp-defend` 2026-11-06 12:03 PASS: 64 places rolled, camp 07 near
  Wellspring Cave attacked, kit 0 moved there, six walkers out and led, all
  six cut down by the refugees ('WGCT' each), defended with the reward.
- Gone: the twelve fixed places (CampPlaces.h, CampSpots.h), the probe's
  code (CampProbeLogic.h, camp-probe.txt/.sh - in history at d9f4e6d).

Harness `camp-defend` 2026-11-06 13:14 PASS with the props in the ESP: 64
places rolled, "64 candidates' markers and props enabled, the other 76
disabled (0 not found)", camp 07 near Imperial Sewer attacked, the six
walkers out, led and cut down, defended with the reward. The drop onto the
first tent (38109,63453) stopped at 3685 - the land there 3584 (Oblivion.esm,
tools/camp-places.py ground_at), 101 over it, the tent's roof as at the
first probe (103) - then slid to 3663: **the tent is solid**. Not seen: the
camps' looks, the map markers on the world map (whether a disabled marker
stays off it), the ESL variant in the game.

Superseded (Nadi chose A) - the props across the map (measured 2026-11-06, the far probe, camp
07's tent to camp 04's place 77000 units off, the player dropped onto the
tent's spot and a ground spot):

| How | after | the tent's spot |
|---|---|---|
| SetPos x y z + Update3D | the player taken there (MoveTo) | ground (1016) |
| same | Update3D there again | ground (1016) |
| MoveTo the far map marker + Update3D | taken there | ground (1019) |
| same | Update3D there | ground (1016) |
| same | SaveGame, Load | ground (1009) |

The tent's top would stop a fall near 1103 (its base 1000; at camp 07 the
top read 103 over the base). MoveTo set its parent cell to the far one
(000066DB to 00006059), the word at 0x3C (read as its 3D node, offset
unverified) held its old value after Update3D. So a prop moved across the
map is **not solid** there, whatever was tried; within the loaded cells
(500 units) SetPos + Update3D was. Whether it is seen there is not known
(headless pictures are black). The kits' props are moved that way now: the
camps work (people, walkers, rewards), the tents likely stand unseen or
without collision. Options for Nadi, 2026-11-06 (A chosen):
- A: the props laid out at every candidate in the ESP (140 x 11 = 1540
  references in their exterior cells, each under one persistent enable
  parent per candidate, initially disabled), the plugin enabling a camp's
  parent - the engine's own way, nothing moved. Cost medium: the ESP's
  exterior cell groups are new (some 140 cells' CELL records copied), the
  kits keep only the people.
- B: PlaceAtMe the props at a kit's setting up and delete them on freeing -
  the new reference catching unknown (the console gives it back to no one),
  medium and unmeasured.
- C: probe further (moved while the far cells are loaded, Disable before the
  move) - small each, the outcome unknown.

Probe run 2026-11-06 09:4x (`tools/camp-probe.sh`, `harness/camp-probe.txt`,
[Survivors] TestProbe=7, src/CampProbeLogic.h): camp 07's first tent
(26000AC6) moved 500 units out by SetPos x/y, the player dropped from 600
units above onto the new and the old spot after each step. Measured (where
each fall first stopped; the tent's top reads 2327, the new spot's ground
2173, the old spot's 2243):

| After | new spot | old spot |
|---|---|---|
| nothing (before the move) | 2176 (ground) | 2327 (tent) |
| SetPos | 2177 (ground) | 2327 (tent) |
| Disable + Enable | 2173 (ground) | 2329 (tent) |
| Update3D | **2327 (tent)** | **2243 (ground)** |

- SetPos moves the reference (its position reads the new place) but not the
  collision; Disable/Enable does not either; **Update3D does** - the
  collision follows to the new spot and leaves the old.
- The tent keeps its z (2224): at the new spot, 52 units lower, it floats.
  Moved props need the new spot's ground (derived: precomputed with the
  places, as tools/camp-places.py reads the land).
- The map marker's reference reads the new place after SetPos; whether the
  world map shows it there is **not seen** (the headless pictures are black).
- The cells reloaded (player 30000 units off and back): **inconclusive** -
  the player hung at the drop height for both drops (did not fall within 4 s
  after 10 s back); not needed, Update3D answers it.

Grab shock sound (Nadi, 2026-11-06: "go B"; then "default #1, wir bieten
aber alle drei in LINK und oder ini an") - **BUILT 2026-11-06**: a stinger of
about 2 s when a walker's grab begins (Grab.cpp PlayShock, at the hold idle
and the test grab), `[Grab] ShockSound` 1..3 (0 none, default 1) in the INI
and LINK (setting 153, LINK version 22). The three WAVs are the project's own,
synthesised by `tools/grab-shock-sounds.py` (no samples; the freesound CC0
candidates were rejected), under `sounds/fx/OblivionWalkers/`, deployed and
packed to `Data\Sound\fx\OblivionWalkers\`; three SOUN records in the ESP
(0xAA4..0xAA6, copies of UIQuestUpdate 00185DD3, a 2D sound), played by
`PlaySound` on the player, none within 3 s of the last (GrabLogic.h
ShockSoundDue, GrabLogicTest). Harness `grab-hold` 2026-11-06 12:4x PASS
(ChancePercent=100 for the run): "Grab: shock sound 1 (PlaySound 26000AA4
answered 0)" right with the grab. Whether it is heard is not known (headless;
the console's answer is no success flag) - for the headset.

#### 4.20.7 Refugees hold dungeons - designed with Nadi 2026-11-11; steps 1-5 BUILT 2026-11-13 (the places, the people, the walkers, the journal, the dialogue, the rumors, the reward), harness PASS, headset open

Refugees hole up in dungeons; walkers try to get in. Idea of 2026-11-05,
the vision settled in a question round on 2026-11-11 (Nadi's answers):

- **Places**: every dungeon kind - forts, mines, caves and Ayleid ruins -
  but never one a quest needs (main quest, guilds, Daedra, side quests).
- **Choice of places**: a fixed pool of checked candidates, the situation
  dynamic - as the camps (4.20.6: the places fixed, who lives there, the
  attacks and the overruns rolled at run time). A script checks every
  dungeon beforehand (its door in Tamriel, room at the arrival point, no
  quest's) into a pool of some 20-40; at run time the game rolls which of
  them is held, besieged or to be cleared, and that changes over time.
- **At once**: 3-5 places active (INI).
- **Where they live**: sometimes inside only, sometimes both (some outside
  in front of the door, the rest inside).
- **Variants**, equally likely by default, each weight in the INI:
  1. Refuge - held and quiet, trade and a bed.
  2. Besieged - held, walkers storm it, the player helps.
  3. To clear - bandits or creatures inside, the refugees wait outside;
     the player clears it, then they move in.
  4. Walker dungeon - an overrun place; cleared, it can be taken again.
  The occupants of a held place are disabled while it is held.
- **Overrun**: the dead refugees rise as walkers, the place becomes a
  walker dungeon (variant 4) - the circle closes with "take it".
- **What the player does**: defend, rest (refuge), bring refugees there
  (an escort from a camp to the place instead of a city), take a place.
- **Quest display**: a real journal quest with stages (e.g. "Fort X is
  besieged" -> "Clear Fort X" -> "Defended"), the place's map marker as
  the quest target, vanilla's quest-updated sound.
- **Dialogue**: 2-4 topics a variant - a greeting by the place's state,
  "What happened?", "How can I help?", trade/rest; conditioned on the
  place's state, silent (no voice), as the escort's lines (quest priority
  50, see 7a).
- **Finding one**: all of - rumors and dialogue (refugees, guards,
  innkeepers), finding it oneself (the quest starts on entering), a
  messenger who comes to the player (as vanilla's), the Black Horse
  Courier, and MOO's notice board.
- **Reward**: as the camps' (fame, gold, a thing - their settings).

**MOO's notice board** (read 2026-11-11 off the installed MOO 5.0.7:
`Maskar's Oblivion Overhaul Readme.pdf` chapter 8, `... for
compatibility.ini`, `... for quests.ini`): the readme names the board's
notice kinds only (creature invasions, houses for sale, wanted npcs,
stolen, lost items, missing pets, the player's bounty, the Shivering Isles
door) and no way for another mod to post one; the INIs configure only the
boards' places (`MOO.ini_noticeboard_<city>_xpos/ypos/zpos`,
`MOO.ini_noticeboard_worldspace`). So a notice of ours on MOO's board is not
offered - not checked: MOO.esp's scripts (whether a notice list could be
written from outside; reverse engineering, fragile across MOO updates).
Proposed: a notice of our own (an ESP object, read to start the quest)
placed next to MOO's board when MOO is loaded - its position read from
those INI variables - and at the city gate or the inn otherwise.

Found on the way: `... for quests.ini` lists, by map marker, the places
MOO holds back until a quest is done (campsites, Ayleid ruins, ...) - a
cross-check for our list of quest places, not a replacement for reading
Oblivion.esm. MOO also changes dungeons itself (dungeon extensions, vampire
invasions turning a region's dungeons' inhabitants into vampires) - a place
of ours must not be one MOO took over; how to read that is open.

Cost: **large** in all (the variants, an interior cell's people and attacks
through the door, the journal quest with stages, the dialogue, five ways to
find one). Reused: the camps' pool, roster, attack and end logic, the rise,
the escort, the ESP writer (quests, INFOs), the rumors, the Courier.

Open, to measure before building: whether a held place stays held across
its cell reset (the engine respawns leveled occupants after 3 days);
whether the spawn replacement (4.6) or a held place wins over its
occupants; how walkers behave in an interior cell that is not loaded (the
toll away, as the camps'); the roster cap (64; a camp attack had 142
actors) shared with the camps; the price of far actors (OBNG measured
2026-11-11 at Anvil's docks some 14-15 walkers ~150 m away in full high
process every frame, about half of the actors' 5 ms). First step, cheap:
the candidate count (the script over Oblivion.esm, quest places out).

**Candidate count, 2026-11-13** (`tools/dungeon-candidates.py`, its rules in
its header): 327 interiors have a door in Tamriel; 213 of them are
dungeons by their map marker (90 caves, 50 Ayleid ruins, 48 forts, 25
mines). Out: a quest names something of it (84 - its references, cells,
the door outside or its map marker, a unique person of a quest, a quest
item; object scripts that run a quest; MOO's held-back markers add one,
Fort Irony), fewer than 6 path grid points within 1024 units of the
arrival (29), an owned cell (5). Left with Oblivion.esm: **107** (38
caves, 24 ruins, 33 forts, 12 mines); with Oblivion.esm, UOP, the DLCs and
Knights read for their quests: the same 107; with Nadi's Windows load
order (63 plugins - first read as the Linux one: an OBNG run had linked the
Windows list in at the time): **83** - Quest of the Week (QOTW0xx, 17
places) and Better Cities' quests (BAN..., 6) take the rest, nearly all
through a quest's stage result script (SCRO) or target (QSTA). Nadi's own
Linux list (39 plugins, no QOTW, no Better Cities): 107. Cells per dungeon: 27 one,
49 two, 26 three, 5 four; the room at the arrival 6 to 56 points (median
11). Three dungeons have two doors in.
Not caught (UESP, read 2026-11-13): Vilverin ("quest-related": selling its
Ayleid statue starts Umbacano's quest - the statue carries no quest flag)
and Lost Boy Cavern ("quest-related", a lich boss) are in the pool; quests
that send people there by their AI packages are not read. So the pool of
20-40 taken from the 107 is to be checked against UESP's place pages
(their "quest-related" mark), one page each. A mod's quest in the player's
own load order (QOTW, Better Cities) the pool cannot know at build time.

**The pool in the game, built 2026-11-13** (Nadi: "passt A + B"): the 107
go into `src/DungeonCandidates.h` (`tools/dungeon-candidates.py --header`,
read with Oblivion.esm, UOP, the DLCs and Knights), each with its cells.
At the first tick `Dungeons.cpp` takes out
- A: one whose cell a loaded quest names, or holds a reference a loaded
  quest names - its script, its stages' result scripts, its targets, the
  names Replace.cpp's CollectQuestNames reads anyway (KeepQuestLists, 7a),
  now also each named reference's parent cell (+0x40);
- B: one the INI's `[Dungeons] Skip` names, by its name or a cell's form ID
  in hex (a list: INI only, not LINK).
Log: "Dungeons: X out - a loaded quest names something in it | [Dungeons]
Skip names it", "Dungeons: 107 candidates, N in the pool, ...". Flows:
tests/DungeonLogicTest.cpp. What A does not see (the build-time scan does,
for Oblivion.esm): dialogue lines' conditions and result scripts (read off
the file on demand, not in memory), object scripts that run a quest, the
unique people a quest names by their record.
Run `harness/dungeon-pool.txt` 2026-11-13 11:28 (Linux, Nadi's 39 plugins):
"Quests: 606 quests read, 12648 names", "718 cells named or holding a
named reference", "Dungeons: 107 candidates, 107 in the pool, 0 out by a
loaded quest" - as the build-time scan of that list says (107).
With the Windows list (OBNG tools/run-with-windows-mods.py, 12:02): "107
candidates, 86 in the pool, 21 out" - Culotte, Charcoal Cave and Fort
Empire missed: Quest of the Week and Better Cities name their MAP MARKERS
(QOTW048 CulotteMapMarker, AqueductQuest CharcoalCaveMapMarker,
BANGHCGoldHorseRanks FortEmpireMapMarker - in Tamriel's persistent cell,
no cell of the dungeon). Since then a candidate carries its door outside
and its map marker, and a quest naming either takes it out. Run 2 (12:04):
"1243 cells named ..., 4322 references named", "107 candidates, 83 in the
pool, 24 out" - the build-time 83. Not the same 24: Ondo is out at build
time only (an object script that runs a quest, DMDungeon06Tafel - A does
not read object scripts; [Dungeons] Skip is for it), Haunted Mine in the
game only (a mod's quest names a reference a mod placed in it - the
build-time scan reads Oblivion.esm's references only).

**The pool's size, 2026-11-13** (Nadi: the 20-40 are no backup - the
situation is dynamic either way; "user können wechseln: A oder B. A ist
default"): `[Dungeons] OnlyChosen` (LINK 174, version 33), 0 the default -
every candidate free of quests may be held; 1 - only the chosen ones.
UESP checked for every candidate (`tools/dungeon-uesp.py` ->
`tools/dungeon-uesp.tsv`, each place page's "Related Quests" and its
"quest-related" mark, 2026-11-13): 16 more are a quest's - A Venerable
Vintage's six forts (Aurus, Carmala, Dirich, Magia, Scinia, Vlastarus),
The Collector's four ruins (Culotte, Vilverin, Welke, Wendir), Black Bow
Bandits (Rockmilk, Undertow), Beldaburo (A Wound In Time), Fort Coldcorn
(The Unbeaten Path), Lost Boy Cavern (its lich), Mingo Cave (The Crimson
Cave) - their quests use dialogue, books and items, not what the scan
reads. Candidates now **91** (34 caves, 19 ruins, 26 forts, 12 mines); the
chosen **32**: at least 10 path grid points at the arrival, three cells at
most, doors 12000 units apart, the roomiest first, shares of 9 caves, 8
ruins, 9 forts, 6 mines (`--chosen-*`). OnlyChosen changes the pool at
once (StepDungeonPool, the log line "Dungeons: ... (OnlyChosen=N) ..."). Runs 2026-11-13
13:0x (Linux, Nadi's list): "91 candidates, 91 in the pool (OnlyChosen=0)",
LINK "175 of 175 variables"; with OnlyChosen=1 and Skip=Fort Ash, 0001ABCD
in the live INI (put back after): "Fort Ash ... out - [Dungeons] Skip names
it", "91 candidates, 31 in the pool (OnlyChosen=1), ... 1 by [Dungeons] Skip
(2 entries), 59 not chosen". Lesson: a new LINK variable needs the ESP
written anew (tools/esp-write.py) - build-linux.sh --deploy only copies it;
the first deploy showed "174 of 175 variables".

**Step 2, the situation - built 2026-11-13 as logic only**
(`src/DungeonSiteLogic.h`, flows in tests/DungeonSiteLogicTest.cpp; not
in the game, no INI or LINK keys yet - they come with step 3). ActiveMin
3 to ActiveMax 5 places active (rolled once), their doors SpacingUnits
15000 apart, each a variant by its weight (25 each): Refuge (PeopleMin 3
to PeopleMax 6 inside - 4 to 8 until 2026-11-13 evening, Nadi: "3-6
besser"; eight had held a siege of ten without the player; LINK version
38 so a save's 4 to 8 is replaced), Besieged (people and AttackWalkersMin 8 to
AttackWalkersMax 16 walkers), ToClear (the people waiting outside),
WalkerDungeon (walkers, nobody). A refuge is attacked by
AttackChancePercent 15 a game day (days missed rolled for, one attack at
most). A siege away is counted off as the camps' (RefugeeKillsPerHour 2,
LossPercentPerHour 25 - one lost first, then the kills; seven days at
most at a time); near, the game fights it out: each walker ended counts
off, the last with someone alive holds it - Defended if the player was
near, else Held - and the last person dead overruns it into a walker
dungeon, the lost rising there. ToClear and WalkerDungeon wait for the
player to clear them, then they are a refuge (those waiting move in, or
new people come). A place unseen for LeaveAfterDays 7 is given up (never
during a siege) and another is rolled. The defaults are mine, taken from
the camps' where they had one; Nadi (2026-11-13): every value settable,
in the INI and LINK, mine as the defaults - `[Dungeons]` Enabled, ActiveMin,
ActiveMax, WeightRefuge, WeightBesieged, WeightToClear,
WeightWalkerDungeon, SpacingUnits, PeopleMin, PeopleMax,
AttackChancePercent, AttackWalkersMin, AttackWalkersMax,
RefugeeKillsPerHour, LossPercentPerHour, LeaveAfterDays (LINK 175..190,
version 34).

**Step 3, in the game.** 3a (8546fbe): the sites rolled, stepped once a
game second with the player near or not (in a cell of the place, or within
6000 units of its door outside), logged, kept in the co-save ('DNGN');
`harness/dungeon-sites.txt` PASS 2026-11-13 (a save's five read back; in
eight fast game days attacks, tolls, places given up and others rolled).
3b (3396fa6), the people and the occupants (`src/DungeonKitLogic.h`,
`Dungeons.cpp`; flows in tests/DungeonKitLogicTest.cpp):
- **One kit of people** in the ESP (0xA47..0xA53: the camps' bases - six
  men, six women, a trader with the camps' chest - persistent, initially
  disabled, in the holding cell). It stands at the held site (a refuge, a
  besieged place) the player is near - inside it first, else the nearest
  door; it stays while another is less than 2000 units nearer. The sites
  elsewhere are numbers only.
- **Where they stand**: each candidate carries the door inside its first
  cell and up to 13 spots - path grid points 160 to 2048 units from the
  arrival, 110 apart (`tools/dungeon-candidates.py`; every one of the 91
  has 12 or 13). A person is moved by `MoveTo <door inside> dx dy dz`, 16
  above its point, enabled, its packages asked anew (the camps' sleep and
  wander near where it stands). A man, a woman, a man ... for the site's
  people; the trader with them in a quiet refuge.
- **Its dead**: looked for once a second; one of the people dead counts off
  the site (DungeonPersonDied - the last overruns it), the corpse lies for
  the rise. Shown again later (the kit back at the place), a dead one is
  raised and dressed as the camps' are.
- **The occupants**: when the player enters a cell of a held place - the
  frame his cell changes - its reference list is read once (TESObjectCELL
  +0x48): every actor alive that is not the player, not of the kit, not on
  the player's follower list (ExtraFollower 0x23: companions, summons), not
  a walker the rise made, and not disabled already, is disabled and noted
  with its cell (512 at most, co-save 'DNGO', form IDs resolved at the
  load). A place held no more (overrun, given up, `[Dungeons] Enabled=0`):
  when he enters the cell, those noted for it are enabled again, the list
  shortened. So a cell reset's new spawns are taken out at the next visit,
  and the spawn replacement's walkers in a held place too.
- **Cost** (Nadi, 2026-11-13: extremely performant): a frame only the
  player's cell against the last frame's; the kit told one person a frame
  (after a load all at once); a cell read through once on entering.
- `[Dungeons] TestSite=<name>` (INI only, a test switch): that candidate
  the first site, a refuge of PeopleMax.
Runs `harness/dungeon-refuge.txt` via `tools/dungeon-refuge.sh`,
2026-11-13 15:02-15:10 (Linux, headless; TestSite=Fort Ash): PASS, every
check - "the kit to site 0 Fort Ash (fort; refuge, 8 people and the
trader)", three seconds on "9 shown, 9 enabled, 9 in its first cell
00015E2A, 0 with their 3D" (the player still outside); inside "Fort Ash
(cell 00015E2A, 337 references) is held - 35 occupants taken out" (25, 35
and 43 in three runs: the spawn replacement's walkers, 1 to 10 a spawn);
the kit's first man killed by the console - "one of its people 25000A47
died; 7 people left"; after a save and a load "35 occupants taken out of
held dungeons read", "0 occupants taken out" (they still are), the kit
there again "8 shown, 8 enabled, ... 8 with their 3D", the dead one left
dead; `set Walkers.ini_dungeons_enabled to 0` - "the kit off Fort Ash",
"is held no more - 35 of 35 occupants put back".
Found by the first run: a console Disable takes hold only after the frame
(the flag 0x800 still clear right after it) - a person enabled already is
now only moved, never disabled and enabled in one frame (the kit stayed
away after a load); and the kit's dead lying in the place stay dead across
a load (the living stand in for the site's people).
Measured (StepTiming): the dungeons' step ~2 us a frame; the kit's
placing at most 1.2 ms in a frame for nine frames (MoveTo ~300 us, Enable
~650 us); entering the held cell 2.7 ms once (43 Disable lines, under the
door's loading); putting 43 back at once 10 ms - since then four a frame
when it happens with the player inside.
Not seen: the harness's pictures inside the fort are black (also with the
console's tlb) - that the people stand on the floor is read off the log's
"the farthest N units from its spot, the lowest M beneath it". Run
2026-11-13 15:3x (a5e3c0c): after the load "8 shown, 8 enabled, ... 8 with
their 3D; the farthest 6 units from its spot, the lowest 7 beneath it" -
put 16 above their path grid points they settle 9 above them, none fell
through; 47 occupants put back four a frame, the longest frame of it 2.3
ms (10.4 ms at once before).
**Step 5, the walkers and the place to clear** (0dff48f, a840057;
flows in tests/DungeonKitLogicTest.cpp and DungeonSiteLogicTest.cpp):
- **A pool of twelve walkers** in the ESP (0xA54..0xA5F, persistent,
  initially disabled, the camps' way) for the siege or walker dungeon the
  player is near. `[Dungeons] WalkersAtOnce=6` (LINK 191, version 35) of
  the site's walkers are in the place at a time, one put in a frame; a
  slot never used first, else one lying ended raised. A siege's come in on
  the four spots nearest the door, its people stand on the far spots; a
  walker dungeon's first six stand spread over its spots, whoever follows
  comes in by the door.
- **Counted off**: a pool walker ended for good (4.17 - Rise.cpp's death
  path, as the camps') takes one off the site: a siege's last with
  someone alive - held, defended with the player there, a refuge again; a
  walker dungeon's last - cleared and taken, new people (PeopleMin..Max).
  The ended lie where they fell while the player is near; the pool goes
  back in when he is gone. No horde takes a pool walker; a walker a kit
  person fells is ended (the camps' rule).
- **A walker dungeon's cells** lose the game's occupants as a held place's.
- **A place to clear**: its occupants stay. The kit waits outside - each
  candidate carries up to twelve spots before its door outside: a fan
  from where one comes out of it (the door inside's XTEL), away from the
  door, on the land's height (LAND, within 160 of that point's; 52 of the
  91 have twelve, 4 none - there they wait out of sight). With the player
  in one of its cells that cell is read once a second until nobody living
  is left in it but him, his followers and our own (the walkers risen
  from its dead count as living); every cell so (a bit each, in the
  co-save) and it is cleared: taken, those who waited its people.
- **Moving in**: a kit put into a place with the player inside - he
  cleared it - comes in by the door (the spots from the door on), not
  onto its spots out of nowhere.
- `[Dungeons] TestSiteState=1..4` (INI only): TestSite's state - a
  refuge, besieged, to clear, a walker dungeon.
Runs `tools/dungeon-walkers.sh`, 2026-11-13 15:40-15:46 (0dff48f, Fort
Ash): siege PASS - "the pool to site 0 Fort Ash (besieged; 8 walkers, 6 at
once)", six "into Fort Ash (... by the door ...)", the console's kills
counted "7 walkers left" .. "2", two more in, "0 walkers left",
"defended - now refuge, 8 people"; taken PASS - a walker dungeon's six
"among its spots", "taken - now refuge, 8 people", the kit in; fight (the
game's own, a look): the walkers turned on the refugees (slow aggression,
"its time near 25000A4E ran out"), the eight refugees ended all ten in
under 110 s, none of them died - "defended". The dungeons' step 1.3-1.5
us a frame during the fight; a walker put in at most 0.9 ms in its frame.
Runs 2026-11-13 15:52-15:57 (a840057): clear PASS (Echo Mine, one cell) -
"the kit to site 0 Echo Mine (mine; to clear, 8 people) - waiting
outside; ... 12 outside", three seconds on "8 shown, 8 enabled, ... 8
with their 3D; the farthest 492 units from its spot, the lowest 30
beneath it" (on the land; why one stood 492 units off after three seconds
is not looked into - the camps' wander package, or they made room for
each other); inside nothing noted while its occupants lived; after the
console's killall "Echo Mine (cell 00015C2F, 1 of 1) - nobody living left
in it; cells cleared 01 - the place is cleared", "taken - now refuge, 8
people", "those who waited outside move in by the door (9)", "9 shown, 9
enabled, 9 in its first cell"; siege and taken PASS again - the ended lie
(no "back in the pool" with the player there), a taken place's kit "in by
the door". A person put outside with the player near (its 3D loaded at
once) cost up to 2.7 ms in its frame, inside up to 0.9 ms.
**Step 4, the journal, the dialogue, the rumors, the reward** (Nadi,
2026-11-13: "go journal"; `src/DungeonQuestLogic.h`, flows in
tests/DungeonQuestLogicTest.cpp):
- **A quest for every place** in the ESP: `WalkersDungeonNNN` (the
  candidate's index), named "Refugees at <place>", its log entries naming
  the place, the place's map marker its target (no condition: a completed
  quest cannot be the active one). 91 quests, their local IDs down from
  0xFFF by the index; the camps' props end below them in the ESL and step
  over them in the plain ESP. Why one a place: the journal's text is read
  off the file - a quest's name or entry cannot be written at run time.
- **The stages**: 5 heard of, 10 a quiet refuge, 20 besieged, 30 to
  clear, 40 fallen (a walker dungeon), 50 defended, 55 the siege he knew
  of beaten off without him, 60 cleared and taken, 90 the refugees have
  left. 10, 50, 55, 60 and 90 complete the quest; the others leave
  something to do. Repeated stages are allowed (a place is besieged more
  than once); a quest completed before is taken off "completed" first
  (xOBSE's `UncompleteQuest`).
- **When he is told**: inside the place, or - a place to clear, whose
  people wait before the door - within 1500 units of the door (the spec's
  "the quest starts on entering"); by the event when a place is defended
  or taken (with the reward) or given up with its quest open; and by
  hearing of it. The stage told last is kept with the site (co-save 'DNGN',
  a byte that was unused: old saves read 0, nothing told).
- **The game's own box**: every stage set opens "Quest added" or "Quest
  updated" with the entry and Continue, as each of the game's quests does,
  and holds the game until it is closed.
- **The reward** for a place defended or taken: the camps' (their
  settings - `[Survivors] RewardFame`, `FamePoints`, `RewardGold`, `Gold`,
  `RewardThings`: a thing for each person alive), a message naming it.
- **The dialogue**: a quest of its own, priority 55 (above the escort's
  50 - the kit's people are of the camps' bases); the kit's thirteen
  references speak by a global the plugin sets: 1 a refuge, 2 besieged, 3
  waiting before a place to clear, 4 a refuge he just defended or cleared.
  A greeting for each, and the topics "What happened?" and "How can I
  help?" with a line for each state. Silent, as the escort's. No "rest"
  topic: there are no beds yet.
- **Rumors**: while there is news - a place whose state he does not know;
  a siege first, then a place to clear, a fallen place, a refuge - the
  Rumors topic has a line of ours before the game's (one for each kind,
  none names the place); said, its result script sets a global, the plugin
  tells that place's stage and shows its map marker (`ShowMap`): the
  journal names the place.
- `[Dungeons] Journal=1`, `Rumors=1` (LINK 192, 193, version 36).
- **Found on the way**: the quests' targets took all 91 candidates out of
  the pool (A reads every loaded quest's targets) - the dungeons' own
  quests are now left out by their editor ID. With repeated stages the
  engine's stage stays the highest ever set (SetStage 20 after 50 writes
  the entry, `GetStage` stays 50) - so the target has no stage condition.
  RunScriptLine2's answer to SetStage reads 0 though it worked. OblivionESL
  limits only the local IDs (0x800..0xFFF), no count of records
  (ESLManager.h, ESLLoadPatch.cpp, read 2026-11-13) - tools/esp-write.py's
  check of 2048 records was mine and is gone.
Runs 2026-11-13 18:36-18:42, `tools/dungeon-walkers.sh` (the test site
alone, ActiveMin=ActiveMax=1; the boxes closed by xOBSE's CloseAllMenus):
taken PASS - the console's "set WalkersDungeonHeard to 1" outside, "stage
40 (heard; told 0 before), taken off completed first", the quest's flags
09 (running), the last walker ended "stage 60 (taken; told 40 before)",
flags 0B (completed), "Fort Ash is cleared - refugees move in (+1 fame,
150 gold, a thing of theirs)"; clear PASS - "stage 30 (seen ...)" before
Echo Mine's door, "stage 60 (taken ...)"; siege PASS - "stage 20 (heard
...)", inside nothing new, "stage 50 (defended ...)" flags 0B, the reward,
a game day on (AttackChancePercent=100) "attacked", "stage 20 (seen; told
50 before), taken off completed first", flags 09 and the game's box "Quest
updated - Refugees at Fort Ash ... Walkers are storming Fort Ash" (the
picture); talk PASS - "the kit's people speak as 3", the first man
activated by the console: the dialogue menu "Refugee" with "How can I
help?", "Rumors", "What happened?" (the picture - the topics come only
from our greeting; the greeting's own text had gone from the screen after
four seconds). A map marker shown: flags 0000 before, 0001 after (Bedrock
Break, the run of 18:33); Fort Ash's and Echo Mine's were 0003 already in
the test save.
Not seen in a run: a rumor said by an NPC (its global is set by the
console), the lines of the two topics, the stages 5, 10, 55 and 90 in the
game (their flows are the unit tests'), the journal with `Journal=0`.

**Step 4b, more ways to hear of a place** (2026-11-13; the unit flows in
tests/DungeonQuestLogicTest.cpp, NewsLogicTest.cpp and
DungeonNoticeLogicTest.cpp; runs below):
- **A runner for help**: with news of a siege or of a place to clear, the
  player in the open land (out of doors in Tamriel's own worldspace,
  `MessengerLand` - since 2026-11-14: sent in Anvil's streets he never came
  up, 7a), one of the refugees ("Refugee Runner", a base of his
  own, his reference in the holding cell) is put on the land 800 units
  behind the player (`LandHeightAt`), a second on told `StartConversation
  player` (as 27 of Oblivion.esm's scripts say it) and every ten seconds
  again; his greeting - one for a siege, one for a place to clear - sets
  "heard" as a rumor does; then he stays about (the refugees' wander
  package) until the player is 1500 units off, or ninety seconds, and is
  taken away. A minute without reaching the player and he gives up.
  `[Dungeons] MessengerHours=24` between two at the soonest, 0 never (LINK
  194, version 37). Not kept in the save (after a load he is taken in; the
  next may come at once). A dead runner is not replaced - open.
- **The Courier**: edition 36, "Refugees Take to the Old Forts!", in place
  of the general one while a held dungeon is news and nothing else is to
  report (`NewsState::refuges`, said by the dungeons each second, not kept
  in the save).
- **Reading tells**: the game's book menu is looked at once a second
  (xOBSE GetMenuByType's table 0x00B13970, a BookMenu's book at +0x34);
  that edition or the refugees' notice newly opened tells the news as a
  rumor does. Neither paper names the place - the journal does.
- **The notice** (Nadi, 2026-11-13: option 1 - next to MOO's board, else
  at the city's gate; `src/DungeonNoticeLogic.h`): "Notice: Help Wanted",
  a scroll that cannot be taken (DATA flags 3, as Oblivion.esm's
  StoreHours 000C4284) - it stays where it is and is read there. Two books
  and two references a city: for MOO's boards the model of MOO's own
  "Wanted" notice (MODL, MODB, MODT off MOO.esp's MOONoticeObjectWanted;
  0xA84, its references 0xA85..0xA8C) - a vanilla paper has physics and
  falls off the board (seen with WantedPoster02: it lay in the grass
  beneath); for the gates the Courier's sheet, lying on the ground (0xA76,
  0xA7C..0xA83). MOO's boards, read off MOO.esp's scripts:
  MOOPlaceNoticeBoardsFunctionScript places a board a city with PlaceAtMe
  at `MOO.ini_noticeboard_<city>_xpos/_ypos/_zpos` (a new reference each
  game - no form ID to hold on to), a bit a board in
  `MOO.placednoticeboards` (closed cities) or `placednoticeboardsopen`;
  its three notices hang at the board's place less an offset a notice,
  25 to 50 above the board, turned 90 / an angle of the city's / 175-185
  (MOOPlaceNoticeToMarkerFunctionScript). The plugin reads those variables
  once a second until each city's notice is seen to: MOO's board placed -
  ours between the board's middle notice and the one beside it, at the
  middle of that height, moved there by the console's MoveTo from the
  marker MOO's own placer uses; MOO not loaded, its boards off, or no
  board a minute after the load - before the city's first gate
  (CityGates.h), on the ground where one comes out. A notice at its spot
  already (a save's) costs no console line. MOO's variables read 0 until
  MOO's own start has set them (a second after the load: boards 0,
  worldspace 0, placed 00 - its INI saying boards on), so "off" is
  believed only after the minute.
Runs 2026-11-13 19:36-20:08 (Linux, Nadi's list with MOO; the test site
alone): **notice** PASS - at 2 s "hung on MOO's board" for all eight
(placed FF), Anvil's at -190445 -28655 431 turned 90 237.7 180; the eye
pictures (Debug.EyeDump; the desktop picture of a headless run is black
but for the menus) show Anvil's board with MOO's "Undead" and "For sale"
and ours, "Wanted", upright beside them, a sheet's width free between -
with MOO's angles; upright about z alone it lies flat through the board;
activated by the console: the book menu, "news - the player reads
...A84", "stage 5 (heard ...". **runner** PASS - "sent with news of kind 2
(MoveTo player 255 -758 40 ...; the land there 440, the player at 408)",
"told to speak to the player (... 1110 units from him, his 3D 1)", he
came up within some twenty seconds and spoke (the dialogue menu, "Refugee
Runner"), his greeting's result script set the global: "news - told to
the player (site 0)", "stage 20 (heard ...", the map marker's flags 0000
to 0001, "he told his news", the player moved away: "taken away". So a
line's result script "set <global> to 1" is proven in a spoken line - the
rumors' and the escort's are the same bytes. **paper** PASS - the gate's
notice equipped by the console: "the player reads ...A76", "stage 20
(heard ...", closed: "the book menu now holds 00000000"; "News: on - 37
editions".
Found by these runs: (1) the runner said his "took you for someone else"
line with a siege as news - a topic's lines are not tried in the file's
order; that line now holds only when the news is neither kind (CTDA not
equal, 0x20). (2) The scenarios' "set gamehour to 12" set the clock back;
StepDungeonSite counted the toll's hours negative, as an unsigned count
some four billion: with kills and losses set the siege ended at once (why
the first paper run found a refuge), with both 0 the game stood still
(OBVR's watchdog: the render thread in the toll's loop, 10 s without a
frame). Fixed (the toll counted from now when the clock is behind;
DungeonSiteLogicTest's TestClockSetBack, 45 s red before); the camps'
and the sieges' tolls had the guard already.
Not seen: the Courier's edition 36 on a broadsheet in an inn; a notice
before a gate (MOO was loaded); the boards of the other seven cities
(their log lines only); Better Cities' cities on Windows. The siege
scenario after the toll's fix: the run of 20:10 ended with "SteamVR quit
... the game told to quit" (SteamVR had run out of memory - Nadi), run
again 20:42 PASS, every check (20261113-204259).

**Step 4c, the beds and the runner's replacement** (Nadi, 2026-11-13: "Go
toten boten und betten"; then: no more harness runs, he tests on Windows):
- **A dead runner** is raised and dressed again before his next errand
  (`MessengerFit`: the kit's Raise - off the rise's list, Resurrect, the
  camps' first outfit); one who rose as a walker himself (the rise without
  a creature, not the default) is lost and nobody comes. Unit flows only;
  `tools/dungeon-walkers.sh runner-dead` is written and was not run.
- **Beds**: four bedrolls in the ESP (the camps' BedrollSideEntry,
  0xA8F..0xA92, in the holding cell), `[Dungeons] Beds=3` of them (0 to 4;
  LINK 195) laid one a second where the kit stands inside a place - on the
  candidate's spots from the far end, the last left to the trader -, taken
  away when the kit stands elsewhere; the topic "A place to rest" for a
  refuge (states 1 and 4). **Not working in the one run made**
  (`tools/dungeon-walkers.sh beds`, 20261113-211250): the log has "beds -
  bed 0 laid in Fort Ash on spot 11 (MoveTo 0009DCB2 1123 20 -118 answered
  1)", bed 1 on 10, bed 2 on 9, and "3 taken away" at the end - but the eye
  pictures 110 units before bed 0 and bed 1 show the floor without a
  bedroll, and the bed activated for the player opened no sleep menu. Cause
  not found: the kit's people moved the same way stand there (actors); the
  notices moved so in an exterior show; a piece of furniture moved into an
  interior cell before the player enters it is the case not seen to work.
  Open bug - see 7a.
- The people's default 3 to 6 (above), LINK version 38.

**Step 6, a siege's walkers before the door** (Nadi, 2026-11-14: "go
Walker vor der Tür bei einer Dungeon-Belagerung"; flows in
tests/DungeonSiteLogicTest.cpp, TestBeforeTheDoor):
- **The share**: `[Dungeons] WalkersOutsidePercent=50` (LINK 196
  "Dungeons: walkers before the door", 0 to 100 by 10; LINK version 40) of
  a siege's walkers stand before the place's door, rounded down
  (`WalkersBefore`); the others are inside. 0: all inside, as before. Set
  when the siege begins (a place rolled besieged, a refuge attacked);
  `DungeonSite::before`, a byte of the co-save's site image that was unused
  (a save of before reads 0: its sieges stay inside). A walker dungeon's
  are all inside; a place overrun has nobody before the door.
- **Where**: on the spots before the door the kit waits on at a place to
  clear (`OutsideSpot`, a fan from where one comes out, on the land), moved
  by the door outside. A place without such spots (4 of the 91) has all of
  them inside (`PoolPlaceFor`, `DungeonWalkersAt`).
- **The pool** (the twelve) serves both: with the player before the door
  those outside come out first, WalkersAtOnce at a time, then those inside
  are put in ahead of him into slots not in use (`PoolAhead`) - they stand
  there when he comes in, nobody appears by the door before his eyes. With
  him inside the pool fills the place; whoever lives or lies outside stays
  there (he may come out again). A slot for the next walker (`PoolSlotOrder`):
  one not in use, else one lying ended where the player is not, else one
  alive at the other place (unseen; the count is by number), and only last
  one lying where he is.
- **Counted off**: one ended before the door takes one off the siege and
  one off those outside; the people's kills away (the toll) take those
  inside first. Never more before the door than walkers left.
- **Walked past**: with the player inside and nobody left inside, those
  before the door break in after him (`DungeonBreakIn`) - the living
  outside go back in the pool unseen and come in by the door.
- **The last one outside ended** with him still outside: the pool fills
  the place (they are there already); the ended lie where they fell.
- Not changed: the journal tells of a siege on entering or hearing of it,
  not at the sight of the walkers before the door (the quest's box would
  open in the fight - Nadi's open point); the toll away; the reward.
- `[Dungeons] TestSite` with TestSiteState=2 gives its siege the share too
  (`ForceSite`).
Harness `tools/dungeon-walkers.sh`, 2026-11-14 (Fort Ash, eight walkers,
half before the door, the console's kills):
**siege-outside** (harness/dungeon-outside.txt) 20261114-084932 **PASS** -
"the pool to site 0 Fort Ash (besieged; 8 walkers, 4 of them before the
door, 4 at once - before the door)", four "walker ... before Fort Ash
(slot 0..3, before the door; MoveTo 00066266 ...)", then four "into Fort
Ash (slot 4..7, by the door ...)" ahead of him; the eye picture shows
walkers standing on the grass before the fort's door, the next one them
lying there; the four killed "ended before the door; ... 4 walkers left, 0
of them before the door", "the pool at Fort Ash fills the place now"; in,
the four killed, "defended - now refuge", the quest's stages 20 and 50, the
reward once.
**siege-past** (harness/dungeon-outside-past.txt) 20261114-085644 **PASS** -
straight in ("fills the place now (8 walkers left, 4 of them before the
door)"), the four inside killed, "nobody left inside: the 4 before the door
break in (4 living taken off the ground outside)", four more "into Fort
Ash (slot 0..3, by the door ...)", nobody raised for it, killed -
"defended".
**siege** with WalkersOutsidePercent=0 (the runner sets it for every other
mode) 20261114-085417 **PASS** as before: six in at once, all inside.
The dungeons' step in these runs ([Debug] StepTiming, ten-second periods):
1.5 to 2.5 us a frame at rest; its most in a frame 4.4 to 4.5 ms in the
first period and 0.8 to 1.1 ms in the second - the same in the old siege's
run and on 2026-11-13, so no cost of those before the door shows in these
numbers (which frame holds their placing is not told apart). Seen in all
three and in the runs of 2026-11-13 alike: one frame of 24 to 34 ms in the period a journal stage is told (the
quest's box opens in it) - not looked into.
Not looked at: a fight before the door fought by the game (the runs had
tdetect on and the console's kills); what those outside do while the
player is inside; a place whose spots before the door lie badly; coming
out again with some left outside.
**fight-door** (harness/dungeon-fight-door.txt, ten walkers, eight people,
WalkersOutsidePercent=50) 20261114-092649 - a look: five walkers placed
before the door; the player 700 units south of it (tgm, no tdetect): all
five roused on him within 5.2 to 9.3 s and came at him (eye picture o25:
two at arm's length); inside, the eight people ended the five inside
(none of them died); "nobody left inside: the 5 before the door break in",
those five came in by the door and were ended too - "defended", the
reward, stage 50. Back outside: nobody left before the door.
**fight 5 12** 20261114-093059 - a look at a fight with five people and
twelve walkers (six before the door): the six inside ended, the six
outside broke in and were ended, no person died, "defended".
Not looked at: a fight before the door that ends some there (the player
fought nobody); a place whose spots before the door lie badly.
The journal's 20 to 44 ms frame, looked inside ([Debug] SampleLine=SetStage,
SamplerLogic.h: the main thread sampled every 200 us while the line ran):
"SetStage WalkersDungeon024 20" 44 and 43 ms, 148 and 144 samples; where
the thread stood: in d3dx9_27.dll (about a third of the samples), msvcrt,
ntdll and Oblivion.exe 0x007450xx/0x007453xx; on its stack the CRT's
__read_nolock (0x00998F76, file reads, 23 samples). The stage's own
script is empty and the quest's icon is the vanilla
Quest\icon_miscellaneous.dds: the time is the engine's - textures made by
D3DX and files read while the quest is told - derived: the engine's
"quest added" display (not read off the code). Stage 50 (completed): 6 to 7
ms, no D3DX. Not Walkers' to cut (every vanilla quest started does the
same, not measured); handed to OBNG as an engine candidate (2026-11-14).
Open: a living thing the player cannot reach (a slaughterfish, a
rat behind a wall) keeps a place from being cleared - the log names
nothing yet; the refugees win a siege of ten walkers without the player
(walkers at 15 % health) - the siege's numbers to tune with Nadi. Not measured: that a summoned creature stands on the player's
follower list (a companion with a follow package does, by the engine's
own door travel) - the log names how many followers were left.

#### 4.20 Designed with Nadi, 2026-11-05 (decided, not built)

Order of building, proposed: 4.20.5, 4.20.1, 4.20.2, 4.20.6. Every setting
below goes into the INI and LINK.

**4.20.6 Survivors' camps** - `[Survivors] Enabled=1`
- Places: both, as options - fixed places chosen by hand (some 12 along the
  roads, built by the ESP) on by default; random places off by default.
- What the player does: both - defend a camp against a horde, and escort
  its group to the nearest city; built in two steps, defending first.
- Reward, each settable: fame (on), a trader in the camp (on), "gold or
  things" (on - Nadi's "b on"), and without any of them a "quest completed"
  moment (a line, a sound - Nadi: "a gibt ein quest completed ereignis oder
  so").
- Attacks: a chance a camp and game day (15 percent), whether the player is
  there or not; away, the refugees lose by a chance, as the siege's toll.
- People: the share of men and women settable, 50/50 by default.
- Overrun: the dead rise as walkers (as designed in 4.20.6).

**4.20.1 Walker blood as a disguise** - `[Disguise] Enabled=1`
- Smearing: flat, activating a walker's corpse and a question; in VR a
  gesture (a hand in the corpse, then over the chest) - OBVR's gesture,
  a message to Walkers, as the shake.
- Lasts: settable, 3 game minutes by default.
- Breaks: an attack on a walker, and water (rain or swimming); running does
  not break it.
- Shown: a light red tint and a line; in VR a dark rim and blood on the
  hands (OBVR).
- The others: guards and people do not react (first step).

**4.20.2 Noise draws them** - `[Noise] Enabled=1`, `Radius=500`
- Noise: blows that land, spells, thrown things (xOBSE OnHit,
  OnMagicEffectHit, OBVR's throws); doors and traps not (no clean hook).
- Reach: settable, 500 units by default (Nadi; the proposal was 1500-3000
  by kind - 500 is some 7 m, asked back 2026-11-05).
- The walkers go to the spot and search it for 30 s, then back to their
  horde; one that sees the player attacks as ever.
- Distraction: yes - a thrown bottle draws them to where it breaks.

**4.20.5 Nights are worse** - `[Night] Enabled=1`, `SpeedMultiplier=1.3`, `SpawnPercent=150`
- At night the walkers are 1.3 times as quick and the spawns give 1.5 times
  as many; the grab's chance stays. Each settable.
- Night: 20:00 to 6:00, settable, the pace rising and falling over an hour.
- Told by a rumor ("at night they are quicker ...").

**Settled, 2026-11-05** (Nadi's answers):
- 4.20.2: `Radius=1200` by default for every noise - "die sind dumpf".
- 4.20.6: an escorted group stays in the city 7 game days, then leaves the
  game; an overrun camp comes back by a chance (a chance a game day once
  it lies empty, settable); camp people killed by walkers rise as walkers,
  the safeguard leaves them alone; at most `CampsAttackedAtOnce=1` near the
  player (settable), the others rolled in the background.
- 4.20.1: a disguised player is not grabbed; the disguise also holds before
  a siege's walkers.
- 4.20.5: at night the hordes move farther, the siege stays as it is.
- Order: 4.20.5, 4.20.1, 4.20.2, 4.20.6 - after the safeguard's raise at
  home (4.11b, "A") and Nadi's headset test.

**Still to settle when each is built:** the twelve camp places (Claude
proposes them off Oblivion.esm's roads, Nadi picks); the reward's amounts
(gold, fame points, the trader's goods); when an escort fails (the group
dead, or left behind farther than some distance); the chance a day a camp
comes back (proposed 10 percent).

### 4.21 Slow aggression - BUILT 2026-11-08, harness PASS, headset open

**Roused, then vanilla (2026-11-11, Nadi: "warum dann nicht einfach wieder
auf 100 setzen sobald der timer weg ist" - "bau").** Why: the fight sent
again every second (Keep, below) held walkers in fights they could not
reach - at Whitmond Farm a dozen targets each (Maeva, sheep, MOO creatures,
the player), the walkers out of their groups for good (4.11c's runs of
2026-11-11). The records' aggression must stay 0 - a record is shared by
every walker of its look - so it is raised per walker: `ModAV Aggression
100` on the reference (CS wiki SetActorValue: SetAV changes the base,
ModActorValue only the reference; kActorVal_Aggression 33, xOBSE). How
(AggressionLogic.h `NextRouse`, `Roused`; Rise.cpp StepSlowAggression,
CarryRouse; AggressionLogicTest TestRouse):
- A walker whose time near someone ran out is roused: its Aggression 100
  above its record's, one StartCombat on that one; from then on the
  engine's own rule picks its fights (any undead's - the player, people,
  animals). Keep is no longer acted on.
- A roused walker with nobody living near (within SlowAggressionUnits; not
  walkers, not the disguised player) for `SlowAggressionCalmSeconds` (10)
  calms: ModAV back by what it is above its record. With the rule off or
  the player disguised (4.20.1) every roused walker calms at once.
- Roused is read off the game (the walker's Aggression above its
  record's, 50 or more), so a save keeps it and nothing goes into the
  co-save; a roused walker loaded calms by the same rule.
- INI `[Zombies] SlowAggressionCalmSeconds=10`; LINK 173 (version 32,
  header "Walkers - slow aggression, calm again").
- Log: "Slow aggression: walker X's time near Y ran out", "walker X roused
  - the engine decides whom it fights (...)", "walker X calms down (...)".
Harness `harness/slow-aggression-rouse.txt` via
`tools/slow-aggression-rouse.sh`, 2026-11-11 18:55 (Linux, headless): roused
- "walker FF000FCA roused ... its time near 00000014 ran out; Aggression
above its record 0, now 100; ModAV Aggression 100 answered 1" - so ModAV
works per creature reference. Not seen then: the calming - corrected
2026-11-12: not the walker following the player, but the place (-29,5, a
deer herd's spawn points): others stayed near and one killed the walker.
Run 2026-11-12 09:58 at -29,-11 (no Oblivion.esm spawn or placed actor
within three cells; the player 3000 east): "walker FF000F9D roused (its
time near FF000F8D ran out ...)", then "calms down (nobody near for 10 s;
Aggression above its record 100, now 0; ModAV Aggression -100 answered 1)"
- the calm PASS. Three of MOO's people (2301CAEE x3, load index 0x23)
stood there and roused it first, not the player; the checker lists them,
a note now, not a failure. Farm A/B
of 18:57/19:00 with the rouse: the groups now form and walk (leaders 1000
to 2500 units in a run, against 0 and groups broken up before) - the stuck
farm was the fight resent every second. Gate run 4 (19:02): PASS, every
check - "group 05 waits out of the player's grid ... the player 8970 units
from the gate", "group 05 moves up to hold ... 1413 units". Not measured: that ModAV
Aggression works on a creature reference as the CS wiki says for actors,
and that the base GetBaseActorValue (0x005F1910) reads is the record the
plugin holds at 0.

What (Nadi, 2026-11-08): walkers are slow to anger. A walker turns on the
player or anyone else only once that one has stayed near it for 5 s. Default
on, 5 s; near is some 14 m (Nadi: "ja ok 14m"), no line of sight ("nein").

How (AggressionLogic.h, Rise.cpp StepSlowAggression):
- The walker records' aggression goes to 0 while the rule is on and back to
  each record's own (100, read at the start) when it is off. No walker starts
  a fight of its own.
- The records are kept every frame (Rise.cpp KeepWalkerRecords, together with
  the way back of NoLevelingXP, 7a).
- Every 0.5 s the plugin times every pair of a walker in high process and a
  living one within the range: the player, and every person or creature on
  the high process list that is no walker. Each new pair draws its time at
  random in the level's range (Nadi, 2026-11-08: "statt 5s machen wir ein
  random aus x,y"; then "bei weniger ist der rand 10,15s bei medium 5,10, bei
  hoch 1,5s default medium"): Low 10 to 15 s, Medium 5 to 10 s (the
  default), High 1 to 5 s, Custom the own fewest to most seconds (if the
  fewest is set above the most, the two are taken in order). A pair that
  stays near for its time in one go gets `StartCombat <that one>` on the walker,
  then again every second while it stays near (kNearKeepSeconds). Out of
  range, its clock starts anew.
- A walker that is hit fights back: that is the engine's own rule.

Settings: `[Zombies] SlowAggression=1`, `SlowAggressionLevel=Medium`
(Low/Medium/High/Custom or 0..3), `SlowAggressionSecondsMin=5`,
`SlowAggressionSecondsMax=10` (Custom only), `SlowAggressionUnits=1000`; in
LINK as the last five (version 25, header "Walkers - slow aggression", the
level a slider 0..3). The old `SlowAggressionSeconds` is not read any more.
Unit flows in AggressionLogicTest (the draw: NeededSeconds, the roll kept per
pair). The log line "turns on" names the drawn time.

Harness `harness/slow-aggression.txt`, 2026-11-08 (Linux, headless):
- 10:29 - one StartCombat only: the walker swung once ("hit on the player -
  no grab") and walked off, 429 units away at the end. Measured: with
  Aggression 0 the engine drops the fight StartCombat gave. Hence the fight
  sent again every second.
- 10:31 PASS - "Slow aggression: on - the 64 walker records' aggression 0",
  "walker FF000F85 turns on 00000014, near it 5.0 s", then it held the
  player's arm and bit three times until the player went down.
- `StartCombat` answers 0 through RunScriptLine2 although the fight starts
  (the hit and the grab follow): the answer is no success flag here.
- The test cannot show the calm phase: the walker came back to the player by
  itself while it stood 1500 units off (46 units at the next mark) - it walks
  to him without fighting. Not measured: the 5 s with no fight before.
- Levels (d1b0fe6), PASS: "for 5.0 to 10.0 s (level 1, drawn per pair)",
  "turns on 00000014, near it 6.6 s (drawn 6.5 of 5.0..10.0)", then the
  walker held the player's right arm. Only Medium run; Low, High and Custom
  only in the unit flows.
Not measured: how guards, sieges and camps feel with calm walkers (the
guards are sent by StartCombat already, 4.11b); the headset.

### 4.22 Daedra from Oblivion - Daedra instead of, or beside, the walkers (Nadi's idea, 2026-11-13; decided the same day - see "Decided" at the section's end; not built)

Nadi, 2026-11-13: swap the zombies for Dremora "and everything that runs
about the Oblivion world" - as a mod of its own or as a switch in this
one: 0 zombies, 1 Dremora, 2 both; and a new option for all of them: they
come only out of Oblivion gates and wander to the cities.

**What the game has** (read off Oblivion.esm 2026-11-13, tools/esm-spawns.py
and a look at Tamriel's references; UESP "Oblivion:Oblivion Gates", read
the same day):
- The Daedra: Dremora are NPCs of the race Dremora (00038010 - 0003E9A6 is DremoraFaction, corrected 2026-11-16; 96 NPC_
  records with "Dremora" in their editor ID), in seven ranks - Churl,
  Caitiff, Kynval, Kynreeve, Kynmarcher, Markynaz, Valkynaz - each as
  melee, archer and mage, and leveled lists of them
  (`LL0Dremora0Churl100` .. `LL0Dremora6Valkynaz100`, `LL1Dremora100`, the
  `...NOSUMMON` twins without the summoning spells). The beasts are
  creatures: scamps, clannfears, daedroths, flame, frost and storm
  atronachs, spider daedra, xivilai, with lists that rise with the
  player's level (`LL1DaedricBeast100`, `LL1Daedra100`, `LL1DaedraLvl100`,
  `LL1DaedricBeastOlivionGate100` - the ones that stand before a gate).
  The plugin knows all of them already, as replacement categories
  (CategoryLogic.h: Atronachs, Clannfears, Daedroths, Scamps, SpiderDaedra,
  Xivilai, Dremora).
- The gates: 99 map markers of the type Oblivion gate in Tamriel; 90
  doors of the base `OblivionGatetoOblivion` (88 enabled in the file, 2
  initially disabled), every one hanging on an enable parent (XESP), and
  the quests' own (MQ11's before the cities, MQ13's, MS94's). UESP: 100
  places, at most 60 open in one playthrough; one gate (Kvatch) at the
  start, 10 fixed ones after "Find the Heir" and each random gate by 25 %
  on entering its cell (25 at most), 7 more before cities and 50 % (50 at
  most) after "Dagon Shrine", fewer again after "Paradise", all closed
  when the main quest ends; one to four leveled Daedra stand before each.
  A gate is closed by taking its sigil stone.
- How a gate opens and closes (read off Oblivion.esm 2026-11-13: the
  scripts' text, SCTX, and the quests' stage results):
  - Each of the 90 doors has an enable parent of its own (90 distinct
    references of the base 00000034, all initially disabled, XESP flags
    0): the gate is there when its parent is enabled.
  - The door's script `OblivionGateRandomScript` (00084B06), in OnLoad:
    while `MQ00.openGates < MQ00.maxOpenGates` and the door is disabled
    (or was destroyed and `MQ00.allowGatesToReopen` is 1), it rolls
    `GetRandomPercent <= MQ00.randomGateChance`, enables its parent
    (`getParentRef`, `enable`) and adds 1 to `MQ00.openGates`.
  - The quest `MQ00` (0001E722, script 00023717) holds the numbers:
    `openGates`, `maxOpenGates`, `randomGateChance`, `destroyedGates`,
    `maxCreatureCount`, `allowGatesToReopen`, `nearOblivionGate`. They are
    set by stage results only: MQ03 stage 100 (max 25, chance 25,
    creatures 1, `openGates` 10), MQ06 stage 100 (50, 50), MQ15 stage 100
    (20, 25); `MQ16Script` sets max and chance to 0. Before MQ03 ends all
    are 0 - no random gate opens.
  - A closed gate reads `GetDestroyed == 1` on the door (the script then
    adds 1 to `MQ00.destroyedGates`); the door stays enabled. `openGates`
    is never counted down, so it is "ever opened", not "open now". With
    MQ16 at stage 100 an open gate closes itself on load
    (`ForceCloseOblivionGate`).
  - **Open, for the plugin:** the door is enabled and not destroyed. The
    engine field behind `GetDestroyed` is not read yet; it has to be,
    for a direct read (the performance rule: no console line per gate).
    **Read 2026-11-15** (branch `daedra`, C): GetDestroyed's eval
    0x004F82C0 answers bit 13 (0x2000) of the reference's form flags
    (+0x08); SetDestroyed sets it through 0x0046AA50. `GateLogic.h`
    `GateOpen`: door and parent not disabled (0x800), door not destroyed.
    `tools/oblivion-gates.py` writes `src/OblivionGates.h`: 103 gate doors
    in Tamriel - 90 random, 6 on the cities' script (MQ11's five, MS13's),
    7 the quests' own; all with an enable parent. GateLogicTest. Not seen
    in the game: the flags of a gate as it opens and closes.
    `../OBNG/knowledge/oblivion-gates.md`.
  - An open gate spawns by itself: `mySpawnMarker.placeatme
    LL1DaedricBeast100` at its parent, one every 10 s up to
    `MQ00.maxCreatureCount` (1), the count reset on every load of the gate
    (then after 60 s). It also sets the weather `OblivionStormTamriel`
    within 4000 units of the player and releases it beyond 5000 - idea 9
    has the game's own model to follow.
  - The cities' gates (`MQ11OblivionGateScript`, 00026EAF) spawn the same
    way and count `MQ11.closedGates`; they are opened by the quest, not by
    the roll.
  - Not read: which ten gates MQ03 opens at once, and the gates of MQ13,
    MQ14, MS48 and MS94 (their own scripts).

**A switch here, or a mod of its own?** Proposed: a switch here, one DLL.

| | a switch in Walkers | a mod of its own |
|---|---|---|
| reuse | hordes, gate guards, sieges, camps, dungeons, news, LINK, the co-save, the harness - all there | all of it copied or shared as a library first |
| "both" (2) | one budget, one horde logic, the two kinds told apart inside | two plugins rewriting the same leveled lists and marching on the same gates - they must be taught about each other |
| cost | medium to large (below) | large, and every later fix twice |
| against | the name "Walkers"; the opcode range and the ESP grow | - |

A second Nexus page with its own INI defaults (the same DLL and ESP,
`Kind=1`) would give the Daedra variant a face of its own at no code cost.

**The switch**, proposed `[Daedra] Kind=0|1|2` (LINK): 0 the walkers as
now, 1 Daedra in their place, 2 both. What each kind takes from the
walkers' rules:

| rule | walkers | Daedra |
|---|---|---|
| where they come from | the spawn replacement, the rise of the fallen | the spawn replacement with the game's Daedra lists, or the gates only (below) |
| the fallen rise (4.1) | yes | no - proposed; with 2: those the Daedra kill rise as walkers (the two plagues feed each other) |
| only a lost head ends one (4.17) | yes | no - they die as the game's |
| the grab and the bites (4.19) | yes | no; the Dremora fight with the game's weapons and spells |
| slow aggression (4.21), the disguise (4.20.1) | yes | no; a disguise of their own is an idea (below) |
| walk only, their own pace (4.4) | yes | no - they run and charge as the game's |
| hordes to the cities, gate guards, sieges, news, camps, dungeons | yes | yes - war bands in place of hordes |
| nights are worse (4.20.5) | yes | open: by the weather instead (below) |
| strength | HealthPercent, the level-free walker | the game's own leveling (the Lvl lists), a cap by INI |

Kind 2, proposed: `SharePercent=50` of the budget, the two hostile to each
other (factions: the walkers' creature faction against the Daedra's - a
three-way fight where a band meets a horde), each from its own origin.

**The new option for all kinds**, proposed `[Daedra] Origin=0|1` (LINK):
0 everywhere, as now (the leveled lists rewritten); 1 only out of open
Oblivion gates: the spawn replacement off (the world keeps the game's
spawns), a band forms at an open gate and walks to the nearest city
(HordeLogic's heading and CityPull, the gate hold and the siege as they
are). Per open gate `BandEveryHours` (say 12 game hours) and `BandSize`
(say 4-9), the bands of the gates far from the player counted as numbers
only until he is near (as the held dungeons' sites; the rule of 4.11c and
of the performance section: no actor far away). Closing a gate ends its
bands - the game's own gate closing gets a purpose: every gate closed is
one source less for the city behind it.
Before the main quest opens gates there is one gate (Kvatch). Options:
(a) nothing comes until gates open - true to the story, a quiet early
game; (b) `OpenGatesEarly=N`: the plugin opens N random gates itself -
what that does to the main quest's own count is not read, risk; (c) with
Origin=1 and no gate open, fall back to Origin=0. Recommended (a) with
(c) as an INI choice; (b) only after the gate script is read.
With walkers and Origin=1 the picture is odd (the dead out of a gate to
Oblivion) but allowed, as Nadi said "for all".

**Further ideas** (each to decide; cost in brackets):
1. War bands with a leader: a band is led by a Dremora two ranks above its
   men (the game's seven ranks); the leader down, the rest fall back to
   their gate or break up. [small on the horde's leader logic]
2. The fallen as fuel (Kind 2): whoever the Daedra kill rises as a walker;
   a band leaves a trail of walkers on its road. [cheap - the rise is there]
3. (Nadi, 2026-11-16: the main quest opens a gate before every city
   anyway, even if farther out. Read off OblivionGates.h the same day: the
   city gates of MQ11 stand 104 m (Bravil), 112 m (Leyawiin), 115 m
   (Chorrol), 116 m (Cheydinhal), 176 m (Anvil) and 187 m (Skingrad) before
   the city, Bruma's quest gates 74-196 m, Kvatch's 646 m from Anvil; the
   Imperial City has none. They count as open gates for step 3 once the
   quest enables them - a band then comes out of them toward their city.
   Design open below, 2026-11-16.)
   A siege gate: during a Daedra siege a small Oblivion gate burns before
   the city gate (a prop of the ESP at each of the 21 gates, disabled
   until then - the camps' props show how); no way in, only the look and
   the red sky. [medium; the sky and the music near it not read]
4. Gate pressure in the news and the rumors: the Courier and the guards
   name the gate that feeds a city's attacks ("the gate south of Skingrad")
   - the player learns which gate to close. [small - News and rumors exist]
5. "Close the gate" as a journal quest with the camps' reward, on the held
   dungeons' quest frame (4.20.7, step 4). [small once that frame is built]
6. Refugees flee the Daedra, not only the dead: camps and held dungeons
   are attacked by bands when Kind is 1 or 2; an overrun dungeon becomes
   a Daedra outpost with a boss instead of a walker dungeon. [small in
   logic, medium in the game - a boss, his loot]
7. A disguise of their own: in a full set of Daedric armor the Dremora
   take the player for one of theirs until he strikes or comes within a
   few steps. [small on the disguise's logic; the worn set to read]
8. Banished, not buried: a Daedra's body goes back to Oblivion some
   seconds after death (the game's summon-end shader), its loot left in a
   small pile - fewer bodies in the scene, cheaper frames after a big
   fight. [small to medium; also a help for performance]
9. The weather tells: a band on the march carries the gates' red sky a
   little way with it - the player sees an attack coming over the hill.
   [medium; forcing weather fights the other weather mods - off by default]
10. Legion patrols answer: where bands walk the roads, the Legion riders
    are doubled and ride toward the gate under attack (the gate guards'
    pool). [medium]
11. The summoners held back: spider daedra, the Dremora mages and
    xivilai multiply the actors with their summons - the `NOSUMMON` lists
    by default, `Summons=1` for those with the frames to spare.
    [cheap; a performance rule from the start]
12. One budget for everything alive: `InvadersMost=N` actors of either
    kind in the loaded area, the bands and hordes beyond it numbers - the
    cap Nadi's VR frame needs whatever the kind. [medium; it is the far
    hordes' option B of 4.11c, due anyway]
13. After the main quest: the gates are shut for good and the Daedra
    stop - the walkers remain (Kind 2 becomes Kind 0), or
    `AfterMainQuest=keep` lets a few gates reopen. [small; the reopening
    not read]

**Cost of the core** (Kind and Origin, without the ideas): medium to
large. Reused: categories, the spawn replacement, the horde, sieges,
guards, camps, dungeons, LINK, the co-save. New: the kind of each group
and what rules apply to it (every "is a walker" test in Rise.cpp, Horde.cpp,
Siege.cpp, Camps.cpp gets a second answer), bands formed at a gate, the
open gates read at run time, Daedra pools in the ESP beside the walker
pools (sieges, camps, dungeons), the faction between the two. Risks: the
gates' scripts (not read), NPC Dremora in a horde (the horde leads
creatures so far; packages on NPCs are the camps' experience), spell
casters in numbers (frame time - to measure with StepTiming before any
default is set), mods that change the Daedra (MOO adds its own). Tests:
unit flows for the kind's rules and the gate bands; harness: a band from
a forced-open gate to Kvatch or Skingrad, a mixed fight, the timing run
with 60 Daedra beside the 60 walkers' numbers.

**Decided** (Nadi, 2026-11-13):
- A switch in Walkers, one DLL: `[Daedra] Kind=0|1|2`, default 0. No mod
  of its own. (The second Nexus page with other INI defaults is a matter
  of the release, not decided.)
- What the Daedra keep of the walkers' rules: the table above as it
  stands - with Kind 2 those the Daedra kill rise as walkers; "nights are
  worse" becomes idea 9 (the weather), off by default.
- The early game with `Origin=1`: nothing comes until gates open (a). The
  plugin opens no gate itself ((b) is not built). The fallback (c) stays
  an INI choice, off by default, under a name that says what it does:
  `[Daedra] EverywhereUntilGatesOpen=0` (Nadi, 2026-11-14: keep it, a
  better name).
- All thirteen ideas, each with the default named in it.

**Build order** (proposed, each step with its tests before the next; not
started - Nadi's go for each):

| step | what | ideas | cost |
|---|---|---|---|
| 1 | The kind's rules as a unit (`KindLogic.h`): which of rise, head rule, grab, slow aggression, disguise, pace apply to a group; `[Daedra]` in the INI and LINK; Kind 1 with Origin 0 through the spawn replacement and the game's Daedra lists | 11 | medium - every "is a walker" test gets its second answer; the lists and categories are there |
| 2 | War bands: a horde of Daedra, Dremora (NPCs) among them, with a leader; the one budget | 1, 12 | medium to large - packages on NPCs in a horde are new; 12 is the far hordes' option B |
| 3 | `Origin=1`: the open gates read at run time, a band per open gate, far gates as numbers, a closed gate ends its bands | - | medium - the gates' logic is read (above); the field behind GetDestroyed is not |
| 4 | Kind 2: the two hostile to each other, `SharePercent`, the fallen as fuel | 2 | small to medium - a faction pair in the ESP, the rise is there |
| 5 | Sieges, gate guards, camps and held dungeons with Daedra pools; the outpost with its boss; banished bodies | 6, 8 | medium to large - new pools in the ESP, 8 needs the summon-end shader read |
| 6 | The news and rumors name the feeding gate; "close the gate" as a journal quest; after the main quest | 4, 5, 13 | small to medium - 5 waits for the journal frame of 4.20.7 step 4 |
| 7 | The looks: the siege gate prop, the marching weather, the Daedric disguise, the Legion's answer | 3, 9, 7, 10 | medium each; 3 and 9 touch sky and weather (9 off by default) |

**The key is `[Daedra] Mode`** (Nadi, 2026-11-16: a better name than
`Kind`; the section's "Kind 0..3" below are its old values): 0 the walkers, 1
the Daedra in their place, 2 both at war, 3 both as allies. LINK
`ini_daedra_mode`, "Daedra: who comes". Superseded 2026-11-20 by 4.24:
`[Walkers] Mode` (0, 1, 2) and `[Daedra] Mode` (0 off, 1 enemies, 2 allies).

**The section is `[Daedra]`** (Nadi, 2026-11-20: "Invaders" too generic).
It was `[Invaders]` until then, with `DaedraPercent` (now `SharePercent`)
and `DaedraAfterMainQuest` (now `AfterMainQuest`); the LINK variables were
`ini_invaders_*` (now `ini_daedra_*`, LINK version 48). No fallback to the
old names: the section never shipped (v0.1.0 is older). The code's own names
(`InvaderSettings`, `InvaderKind`, `rise.invaders`) stay - the Daedra are
the invaders there.

**The Daedra come only out of the gates** (Nadi, 2026-11-20, asked: he
took the Daedra for the gates' and not for the walkers' places; decided;
BUILT 2026-11-20; seen in the game 2026-11-20: daedra-gatesonly, -spawn, -band, -gate,
-mainquest, -fuel PASS). Each threat has its own source: the walkers everywhere
through the spawn replacement (the plague), the Daedra only out of open
Oblivion gates (the invasion), the necromancers out of their realms (4.23
B).

As built until then: `OnlyFromOblivionGates=0` by default - my proposal of
2026-11-13, never Nadi's decision - put the Daedra into the spawn
replacement by `SharePercent`; `=1` switched the whole replacement off,
so the walkers too came only out of the gates (`BandLogic.h`
ReplacementOn, `Bands.cpp` StepPlacing rolling each band's group). "The
walkers everywhere and the Daedra out of the gates" could not be set.

To change (design):
- The spawn replacement puts in walkers only (Mode 0, 2, 3) - never a
  Daedra. Mode 1 has no replacement at all: the world keeps its own
  creatures, nobody rises, the Daedra come out of the gates.
- A gate's band is always Daedra (no roll of the group).
- `OnlyFromOblivionGates` goes - it is always so for the Daedra.
  `EverywhereUntilGatesOpen` (default 0) stays for the Daedra alone:
  before the first gate opens they come through the replacement by
  `SharePercent`.
- `SharePercent` stays the side's roll where both can come - a siege, a
  camp's attack, a held dungeon's attackers (Mode 2, 3).
- The modes read: 0 no Daedra; 1 the Daedra alone (no walker
  apocalypse); 2 the walkers everywhere and the Daedra out of the gates,
  at war; 3 the same as allies. Superseded the same day by 4.24: the
  walkers are a switch of their own (`[Walkers] Mode`), and `[Daedra]
  Mode` is 0 off, 1 at war with the walkers, 2 their allies.
- The early game stays as decided 2026-11-13 (a): no gate open, no
  Daedra.

Cost: small to medium - ReplacementOn and the replacement's group by
mode, the band's group fixed, the INI and LINK key gone (LINK version
49); unit flows in KindLogicTest and BandLogicTest, the harness runs
`daedra-harness.sh spawn`, `band` and `gate` again. Sonnet 5.5 high: plain
code on read and tested logic; the risk is a run that took the Daedra
from the replacement (the camps', dungeons' and sieges' runs set Mode 1
for that).

**Kind 3, the allies** (Nadi, 2026-11-15): walkers and Daedra on one
side, the fallen rise as walkers - Kind 2's spawns and rise, without the
war between the two (`GroupsHostile` only for Kind 2).

**Step 1, BUILT 2026-11-15 on the branch `daedra`** (Nadi: A and
B without harness runs, then C; nothing wired into the game):
- A, the unit: `KindLogic.h` - `[Daedra] Kind` (0/1/2), `SharePercent=50`,
  `Summons=0` in the INI and LINK (version 42, header "Daedra from
  Oblivion", the descriptions say "not in the game yet"); `RulesOf(group)`
  row by row of the table above, `InPlay`, `MayRise` (Kind 1 nobody, Kind
  2 the fallen of either, a Daedra never), `ReplacementGroup` (Kind 2 by
  SharePercent), the seven Daedra categories by index (Atronachs,
  Clannfears, Daedroths, Scamps, SpiderDaedra, Xivilai, Dremora - the SI
  Hungers stay the walkers'), `CategoryReplaced` (with Daedra in play
  their own categories are never made walkers). KindLogicTest.
- B, idea 11's data: `tools/daedra-lists.py` reads Oblivion.esm and writes
  `src/DaedraLists.h`, each pair checked off the file - the original's
  spells, its leveled spell lists (LVSP) walked through, hold a summoning
  effect (code 'Z...'), the twin's none; a list's twin holds entry for
  entry the twins. **Read 2026-11-15:** 18 pairs - the seven ranks' lists
  (LL0Dremora0Churl100 .. 6Valkynaz100), LL0Xivilai100, the seven rank
  mages, the spider daedra, the two xivilai. The Dremora's melee and
  archers summon nothing: their NOSUMMON twins carry the same spell list
  (LL2CreatureDremora100) and only fewer things - 42 left out. The mages
  summon from LL2CreatureDremoraMage100 (ZCLA, ZDAE, ZFIA, ZSCA, ZSPD,
  ZSTA, ZXIV). **For the wiring:** the archer and mage lists
  (LL0Dremora*Archer100, *Mage100, LL1DremoraMage100) have no twin, so the
  ESP's own Daedra list must name the twins' actors itself
  (`InvaderForm`), not only the twin lists.
- **Wired 2026-11-15** (Nadi: "harness erlaubt. go 1-7"): the spawn
  replacement names the ESP's Daedra lists - `WalkersInvaderDaedra` (A93,
  one entry: LL1Daedra100 itself, so a mod's change to it is taken) and
  `WalkersInvaderDaedraNoSummon` (A94, LL1Daedra100's entries copied with
  the summoners' twins), in the free IDs after the held dungeons' beds.
  LL1Daedra100 itself is never rewritten: it stands 176 times in the
  game's own Oblivion and shrines. Kind 1: every replaced entry; Kind 2
  and 3: SharePercent of them by each entry's stable roll (`EntryRoll`,
  its address - a LINK change moves only the entries it must); the extra
  entries (4.13) follow the same roll. The Daedra's own categories stay
  the game's. The rise: `NoteDeath` asks `MayRise` - Kind 1 nobody, a
  Dremora (race 00038010; until 2026-11-16 the check read 0003E9A6, DremoraFaction's ID) never ("stays down (Invaders Kind ...)"). The
  "is a walker" tests need no second answer for step 1: a Daedra of the
  lists is none of the walker records, so the head rule, the grab, the
  pace and the disguise never touch it.
  Harness `daedra-spawn.txt` through `tools/daedra-harness.sh spawn 1`
  (`tools/linux-walkers.sh on|off` puts the walkers into the Linux game
  for the runs only): 2026-11-15 21:06 PASS - 3311 entries point at A94,
  247 of the Daedra's own categories kept; three LL0Goblin100 placed gave
  three stunted scamps (0003E9CB, the save's level 1), no goblin, no
  walker; killed, nobody waits to rise.
- **Step 4, read 2026-11-15** (`daedra-fight.txt`, `tools/daedra-harness.sh
  fight <Kind>`: the player unseen, a walker and a Churl placed 300 units
  before him): with Kind 0 the Churl's list became walkers (the Dremora
  category on) - no Daedra, the probe needs Kind 1 to 3. Kind 2, nothing
  of the factions changed, 21:2x PASS: after 45 s one of the two dead -
  the game's own factions (UndeadFaction vs DaedraFaction/DremoraFaction,
  no reaction between them, aggression 90-100) make them foes already.
  So Kind 2 needs no faction work; Kind 3 (allies) does: the walkers have
  to join a faction the Daedra like (DaedraFaction 00053FED reacts +100 to
  itself and DremoraFaction) - not built, the next harness run proves it.
  Runs stopped 2026-11-15 on Nadi's word via OBNG ("keine harness runs
  mehr"), the walkers out of the Linux game again.
- **Step 3, the logic BUILT 2026-11-15** (`BandLogic.h`, BandLogicTest;
  not wired, no INI or LINK keys yet): `Origin` 0/1,
  `EverywhereUntilGatesOpen` (`ReplacementOn`, `BandsOn`), a band per open
  gate at once and then every `BandEveryHours` (12), `BandSizeMin..Max`
  (4..9), far bands as numbers walking `UnitsPerHour` (10000 - a guess,
  to measure) to the nearest city (Arrived: the siege's pressure), a band
  within `NearUnits` (16384) of the player handed to the caller to place
  (Near), a closed gate ending its far bands (Ended) and its clock, a long
  jump of time forming one band, not a burst, `BandsMost` (32). The wiring
  (the 103 gates' flags read once a game minute, a Near band placed as a
  horde with the Daedra list) waits for a harness run.
- **Steps 2 and 3 wired 2026-11-16** (Nadi: "harness erlaubt. go"):
  `[Daedra] OnlyFromOblivionGates` (named `Origin`, then `OnlyFromGates`, until 2026-11-16 - Nadi: a
  clearer name; `Origin=1` below means `OnlyFromOblivionGates=1`), `EverywhereUntilGatesOpen`, `BandEveryHours`,
  `BandSizeMin`, `BandSizeMax`, `BandsMost` in the INI (LINK the first
  five, version 43; `NearUnits` 6000 now - inside the loaded grid, so a band
  is placed into loaded cells). `Bands.cpp`: every 5 s (Nadi, 2026-11-16: once a second was too often;
  `kGateLookSeconds`), in a game only
  (at the main menu the gates' flags are the file's - gate 0 read open
  there, closed after the load), the 103 gates' flags read, `StepBands` by
  the game's clock, the spawn replacement off while `ReplacementOn` says so
  (its lists pointed back, again on when a gate opens with the fallback).
  A Near band: the ESP's `WalkersBandMarker` (A95, in the horde markers'
  cell) moved to the band's spot (at least 3000 from the player, on the
  land), `PlaceAtMe` of the mode's list (the Daedra's A93/A94 or the
  walkers' 805; Mode 2 and 3 by SharePercent), the new FF actors within
  1500 units found the next second and handed to the horde as candidates -
  step 2: the horde leads a Daedra band as it leads walkers (leader,
  marker, followers, the gates and sieges). `[Daedra] TestBandSeconds`
  (test switch). Harness `daedra-band.txt` (`tools/daedra-harness.sh band
  <Mode>`, outdoors at cow Tamriel -3 3): 2026-11-16 Mode 1 PASS - 8
  stunted scamps placed, found, one group formed, its leader on the
  travel package, 7 followers on theirs; Mode 2 PASS - 5 placed and found.
  Not built: the far bands across a save (the state is the session's), a
  leader two ranks above (idea 1), Arrived as a siege's pressure (step 5).
- **Built 2026-11-16** (Nadi: "go 1 2 3 4"): (1) the bands outlive a save -
  co-save record 'BAND' (`BandImage`: the far bands, the gates' clocks, the
  siege pressure, the members by their saved IDs through ResolveRefID; a
  member gone from the game dropped). (2) Idea 1: a Daedra band gets a
  leader, a Dremora two ranks above its men (`DremoraRankAt` by the
  player's level off LL1Dremora100's steps 1, 8, 11, 14, 17, 21, 24;
  `LeaderList` the rank's list, its NOSUMMON twin while the summoners are
  held back), placed after the men and marked; the horde takes him as the
  leader (`HordeCandidate.leads`, the highest rank). When he falls, his
  band breaks up - its men are let go of the horde. (3) A band that reaches
  its city raises the city's daily siege chance by `BandSiegePercent` (5)
  points, fading `BandSiegeFadePerDay` (5) a game day, 90 at most
  (`StepSiegeDays`' `extraPercent`). (4) Mode 2's fallen as fuel needed no
  code: the rise takes anyone the Daedra kill (`MayRise`). Unit flows in
  BandLogicTest, KindLogicTest, SiegeLogicTest. Harness scenarios ready,
  not run (the Linux game was OBNG's and Nadi's): `daedra-save.txt` (the
  band and its leader across a save and a load), `daedra-fuel.txt` (a
  bandit a Churl kills waits to rise).

All of it together: huge (seven steps, each with its own harness
scenarios). The first three give a playable Daedra invasion; the rest
deepens it.

## 5. Scenarios - `[Scenario] Preset=`

All of 28 Days' plus one. A preset sets the switches above and the
population model; `Custom` leaves the INI as written.

| Preset | What |
|---|---|
| `Off` | the plugin sleeps |
| `Hive` | one random city starts infested; the horde spreads from it to the next city every few days |
| `Horde` | one roaming horde moves city to city, leaving "sleeper" walkers behind |
| `PatientZero` | one infected NPC somewhere; the infection spreads by bites until it is noticed - designed as 4.23 A (2026-11-26) |
| `DawnOfTheDead` | every city's population at its maximum from the start |
| `Arcade` | DawnOfTheDead with double populations and extra spawns at 100 % |
| `OblivionCrisis` | **new**: walkers spawn only around the Oblivion gates (the lists `LL1DaedricBeastOblivionGate100` family, 107 spawn points, and the gate cells) and move out from there into the world; cities are hit only by hordes that walked there from a gate. Closing a gate stops its source. |

The scenario's state (populations, the horde's city, the gates' sources) is
the co-save's; a preset change restarts it.

## 6. Harness scenarios

Run on OBVR's harness from the OBVR folder:

```
python3 tools/hand-script-run.py ../OblivionWalkers/harness/<name>.txt --headless \
    --artifact-root ../OblivionWalkers/artifacts/hand-script
```

| Scenario | Measures | Needs |
|---|---|---|
| `spawn-count.txt` | a world spawn point with a count-3 entry spawns three (4.6) - PASS 2026-10-23 15:29, with the caveat in section 2 | the roster line (OBVR, 2026-10-23) |
| `rise-baseline.txt` | the engine's resurrect on a corpse through the console, and `{actor}` (4.1) - PASS 2026-10-23 16:48 | the roster line |
| `rise-walker.txt` | the plugin's rise after N seconds through xOBSE's OnDeath, the frame tick and the engine's Resurrect - PASS 2026-10-23 17:54 (run 1 FAIL: the handler must be registered after the plugins' load) | the plugin |
| `rise-getup.txt` | the get-up animation after the plugin's Resurrect, in pictures, and the engine's dead flag timed - PASS 2026-10-23 18:22 (run 1 looked at a wall) | the plugin |
| `rise-races-playable.txt` | the race filter at its defaults: a Redguard and a Khajiit bandit get up, a Dremora churl stays down - PASS 2026-10-23 18:35 | the plugin |
| `rise-races-humans.txt` | `OnlyHumans=1`: the Redguard gets up, the Khajiit and the Dremora stay down - PASS 2026-10-23 18:44 | the plugin |
| `rise-creature.txt` | the plugin's own creature rise with the defaults (`AsCreature=1`): the walker asked for on the corpse, found, the corpse hidden, the walker dropped, DropSeconds later the items moved and the walker raised - PASS 2026-10-23 20:44 (run 1: xOBSE's answer to PlaceAtMe read as a refusal, the man rose and the walker killed him again) | the plugin, the ESP active |
| `rise-creature-proof.txt` | the corpse swapped for CreatureZombie1 by console lines alone: placed on the corpse, the corpse disabled, the zombie dropped, the items moved, `resurrect 1` - the zombie gets up at the spot (7.7) - PASS 2026-10-23 20:35 (run 1 a guessed reference, run 2 a self-transfer that froze the engine) | nothing of the plugin ([Rise] Enabled=0 for the run) |
| `rise-zombie-race.txt` | the clone's race set to the ESP's Walker race before the raise: a Redguard up with Imperial skin, his own face (4.1 step 3, 7.2's last question) | the plugin, the ESP active - run 1 19:50: the race on the clone, the old skin (Resurrect keeps the 3D); run 2 19:54 PASS: Update3D after the raise, pale Imperial skin in the picture; run 3 19:59 PASS: the plugin's own rebuild 3 s after the raise (`LookAfterSeconds`), pale skin in both pictures |
| `rise-walker-clone.txt` | the same on a clone of the fallen one's base record (`[Rise] CloneBase=1`): the base swap on a corpse (7.2) - PASS 2026-10-23 18:07 (run 1 FAIL: CopyFrom is virtual 45, not 33; run 2 the swap worked, the runner's verdict fell to the scenario's own reject line) | the plugin |
| `walker-speed.txt` | a walker's ground speed and that it never runs (4.4) - PASS 2026-10-24 10:26 (Walk=1) and 10:29 (Walk=0); SpeedMultiplier=2 PASS 21:00, 69 to 106 units/s | the plugin |
| `spawn-replace.txt` | a placed goblin list yields only walkers, more than one per spawn, and a dead walker opens no container (4.6, 4.15) - PASS 2026-10-24 11:14; the control with NoLoot=0 opened it (11:15, FAIL on the reject as meant); with the ten-slot ESP (MinCount 1, MaxCount 3) PASS 20:38: 8 walkers, no goblin, eight set destroyed; MaxCount 10 PASS 20:47: 15 walkers | the plugin, the ESP active |
| `night-pace.txt` | the nights (4.20.5) through `tools/night-harness.sh`: noon, 1:00, noon - the records' pace x2 and back, the counts at 150 % and back, a risen walker's units/s at night and by day - PASS 2026-11-05 14:12 | the plugin, the ESP active |
| `camp-defend.txt` | the survivors' camps (4.20.6) through `tools/camp-harness.sh` (TestCamp=7, six walkers; CAMP_ENDS=1 adds DieOnlyBeheaded=0): the camps set up, camp 07 attacked, its walkers out and led, refugees dead and rising, walkers ended, defended - PASS 2026-11-05 14:56 and 15:00 | the plugin, the ESP active |
| `noise-draws.txt` | the noise (4.20.2) through `tools/noise-harness.sh`: walkers attacking the player at Tamriel -29,5 - blows and spells heard, groups 1000-1300 units off drawn, at the spot and searching - PASS 2026-11-05 14:20 | the plugin, the ESP active |
| `rise-loot.txt` | a walker risen from a corpse opens with the fallen's items after its own death, NoLoot=1 (4.15) - PASS 2026-10-24 20:36 | the plugin, the ESP active |
| `fame.txt` | a walker killed by the player earns fame, one killed without a killer does not (4.8) - PASS 2026-10-24 21:01 | the plugin, the ESP active, FamePerKills=1 by hand |
| `chapel.txt` | a bandit killed in Anvil's Chapel of Dibella stays down (4.7) - PASS 2026-10-24 21:13 | the plugin |
| `rise-swap-look.txt` | the walker takes the corpse's place: it settles unseen, the two change places, it lies, it gets up (4.1) - PASS 2026-10-25 09:24, pictures a second apart | the plugin, the ESP active, timings by hand |
| `rename.txt` | the walkers named Name, the game's zombies renamed with RenameVanilla=1 (4.2) - PASS 2026-10-24 21:31 | the plugin, the ESP active, RenameVanilla by hand |
| `moo-stay-down.txt` | with MOO set to raise every dead zombie, a dead walker stays down (7a, BlockMooResurrect) - PASS 2026-10-25 20:10 (control, BlockMooResurrect=0: up again within 30 s) and 20:12 (=1: dead to the end) | the plugin, the ESP and MOO active |
| `moo-stay-down-moo-look.txt` | as `moo-stay-down`, with a walker in MOO's default look (0x91E, MOO\zombie\skeleton.nif): MOO raises it too, the plugin keeps it down | 2026-10-27 07:59 PASS with BlockMooResurrect=0 (up again at t60, at the player); 08:02 PASS with 1 ("MOO's token and brain taken", dead to the end) |
| `chapel-walker.txt` | a walker placed in a chapel is taken out of the world (4.7) - PASS 2026-10-24 21:21, 21:26 (made-there rule) |
| `chapel-follow.txt` | a walker met outside and moved into a chapel stays (4.7) - PASS 2026-10-24 21:27 | the plugin, the ESP active | the plugin, the ESP active |
| `spawn-extra.txt` | ExtraPercent=50: walkers beside a list's own people (4.13) - PASS 2026-10-24 21:15 | the plugin, the ESP active, ExtraPercent by hand |
| `spawn-replace-person.txt` | five people set to 1 by hand become walkers in a list of people (4.6) - PASS 2026-10-24 20:49 | the plugin, the ESP active, the INI lines set by hand |
| `spawn-replace-outdoors.txt` | the engine's own spawn points at Tamriel -29,5 yield walkers, the deer and the people stay (4.6) - PASS 2026-10-24 11:17 | the plugin, the ESP active |
| `gate-guards.txt` | seven walkers near Anvil's main gate: two guards out with 60 health, sent at the walkers, back in after the last; the walkers' victims raised by the safeguard (4.11b) - 11:12 and 11:17 froze (the horde's self-follow, fixed), 11:29 PASS (`[Safeguard] Radius=300` by hand: horses raised), 11:33 PASS (`HealthFactor=0.2`) | the plugin, the ESP with the guard pool |
| `gate-guards-21.txt` | 105 walkers: the pool of 21 out, two a second, all four banks, 60 of 60 each; 93 walkers killed by them, 6 fell - 12:15 PASS (71.5 % reprojected, headless, some 190 walkers loaded) | the plugin, the ESP with the pool of 21 |
| `gate-guards-twelve.txt` | sixty walkers: the pool of twelve out, two a second, in two rows, 60 of 60 each, back in together - 12:08 PASS (53 % reprojected, headless, some 110 walkers loaded) | the plugin, the ESP with the pool of twelve |
| `gate-guards-dead.txt` | fifteen walkers, every guard killed 4 s after it comes out (`TestKillSeconds=4` by hand): the fallen left to the pool alone (no rise, no safeguard), the waiting sent, then the fallen raised and sent out again - 11:51 PASS, 42 killed, 36 raised | the plugin, the ESP with the guard pool |
| `gate-guards-replace.txt` | thirty walkers, guards of 2 health (`HealthFactor=0.2` by hand): the pool's six out, the fallen replaced - 11:36 PASS for six out and back in; no replacement was needed (one guard fell to another's swing) | the plugin, the ESP with the guard pool |
| `rise-moo-races.txt` | five generic people of five races killed (Argonian, Orc, High Elf, Dark Elf, Nord): each rises as his race's MOO look, the Nord as a vanilla or MOO default one (OblivionWalkers.log); one of each MOO family placed for the pictures - 2026-10-27 07:32 PASS headless: the Argonian rose as 0x927, the Orc 0x935, the High Elf 0x941, the Dark Elf 0x943 (one of 16, 16, 12, 12 candidates), the Nord as vanilla 0x91C (of 47); every swap laid the MOO walker into the corpse's pose (13 and 16 ragdoll bodies) and got up; "64 walker creatures found", "515 entries over 64 walkers (25 of them headless, half as often)"; shots 06 and 10 show MOO's looks, no missing mesh | the plugin, the ESP with the 64 walkers, MOO loaded |
| `walker-variety.txt` | the twenty walkers placed in the prison, ten and ten, their AI off: the parts in the pictures, "20 walker creatures found" and "200 entries over 20 walkers" in OblivionWalkers.log - 2026-10-27 07:13 PASS headless, both log lines there, twenty mixed walkers in shots 08 and 12; 2026-10-27 08:05 PASS again with the final build (64 walkers, "515 entries over 64 walkers (25 of them headless, half as often)"), the twenty in shot 11 | the plugin, the ESP with the twenty walkers |
| `news-courier.txt` | the Count's Arms broadsheet in Anvil carries the outbreak; seven walkers at Anvil's main gate bring its guards out; the Courier's office broadsheet opens on "Walkers at the Gates of Anvil!" (4.9) - 19:59 and 20:03 PASS on the log, the book not opened (the console's activate opens none); 20:07 PASS, the name in the HUD; 20:10 PASS, opened with the hand's A, the text in the picture; 2026-10-27 06:48 PASS with HeadingHoldDays 0.5 (outbreak, heading for Anvil, then the attack; the hold itself is not reached here, the attack outranks it) | the plugin, the ESP with the editions |
| `siege-city.txt` | walkers come out of a city's doors up to the population (4.12) | the plugin |

Each plugin scenario `expect`s the plugin's own `Walkers:` log lines and the
roster line's counts.

## 7. Open questions, in the order they block

1. Count at a world spawn point (`spawn-count.txt`): **answered 2026-10-23**, honoured
   (section 2, with its caveat). 4.6 keeps its count shape; the plugin's injection
   into LL0ZombieVariant at Hame is the clean proof.
2. The base swap on a corpse followed by resurrect: **the engine takes it**
   (`rise-walker-clone.txt`, 2026-10-23), and the race swap on the clone
   **shows** once the 3D is built anew (`rise-zombie-race.txt` run 2, Update3D
   after the raise: Imperial skin on the Redguard, his own face and gear).
   Answered; left: the zombie textures themselves, and whether a rebuild on
   the corpse before the raise keeps the ragdoll pose (then the get-up would
   already show the new skin).
3. A creature record with its own animation folder (4.4). Blocks the walk;
   the fallback is an engine hook.
4. Whether created base forms can be destroyed when their reference is gone.
   Decides whether the cap in 4.1 is temporary.
5. OBVR's hit-place message (4.10) - a change in OBVR too.
   The cut message of 4.17 is the same channel, and needs OBVR's
   dismemberment (OBVR docs/dismemberment-spec.md, not built).
6. The skill-use entry point (4.3) - when its phase comes.
7. Does a zombie creature get up from its ragdoll with Resurrect(1, has3D, 1)
   as a person does? **Yes** (`rise-creature-proof.txt` run 3, 2026-10-23 20:35:
   placed on the corpse, the corpse disabled, the zombie dropped, the items
   moved, raised - low on its hands a second later, upright at 2.5 s, at the
   player at 7 s). Two things learned on the way: the new reference's ID is
   not predictable (the dropped weapon takes the next ones), and RemoveAllItems
   from a container into itself freezes the engine (run 2) - the corpse is
   disabled before anything addresses the nearest actor. The plugin takes this
   path.

## 7a. Open bugs

- **FIXED 2026-12-18 (Nadi: "ja go") - the grab took the player's view as
  his body's heading.** PlayerSeesGrab reads the camera's forward now
  (View.h, the read the cap uses; the 60 degrees stay; the arm's side and
  "behind" for the torso stay by the body, which they are about). RUN IN
  THE GAME (light slots, six walkers placed before the standing body, real
  hits, SlowAggression=0): `harness/grab-sight.txt`, the head ahead - a
  walker on the right holds the arm, hits 73 to 100 degrees off the view
  refused; `harness/grab-sight-head.txt`, the head turned to look behind -
  a walker that "stands behind" the body, so before the eyes, holds him
  (by the heading it was refused), hits 64 to 131 degrees off the view
  refused; both PASS. Not run: the same scenario on the build before, so
  the bug itself is read, not shown; the walkers close in around him, so
  neither run has hits from one side only. What was written when it was
  found: the grab took the player's view as his body's heading. Grab.cpp PlayerSeesGrab (4.27: in first person a walker grabs
  only from where the player looks) reads the player's rotZ; its comment
  says OBVR brings the body round to the gaze. The OBVR session read in its
  code that it does not while standing: a head's yaw never turns the body,
  the eyes can be 180 degrees off the heading. So in VR a walker "in view"
  by the heading can stand behind the eyes, and one before the eyes can be
  refused. Read, not seen in a run. The cap reads the camera instead
  (Cap.cpp ViewForward); the grab could use the same.

- **OPEN 2026-12-09 - a necromancer's frost kills his own walkers.** Seen
  filming the Nexus page (harness/nexus-necro.txt, run 20261209-122109: the
  player, untouchable and seen, set among the twelve walkers of Toadstool
  Hollow): all twelve ended within some ten seconds, "killer FF000FC9" - the
  necromancer himself ("Magic hit: effect FRDG on ..."). Before it the slow
  aggression roused walkers near him ("its time near FF000FC9 ran out") and
  the teams told them to let go of him. Not known: whether his spells were
  aimed at the player and caught the walkers, or at the walkers that had
  turned on him. With the player unseen (chameleon 100, run 20261209-123344)
  nobody fell. Not fixed.
- **OPEN 2026-12-09 - the game ended without a crash report, twice.** Both
  in harness slots, headless, filmed 1280 wide, some 20 s after a fight
  began: the Daedra siege at level 20 (run 20261208-162802) and a camp's
  attack (run 20261209-121844). CrashLogger.log empty, nothing in OBVR.log;
  the same scenarios ran through the next time. Cause unknown.
  **2026-12-14:** again, 2 of 2 times, with the game's sound off
  (Oblivion.ini bSoundEnabled=0; `artifacts/perf-horde/base-nosound-1` and
  `-2`): 14 s after `cow Tamriel -47 -7`, with 54 and 95 walkers at Anvil's
  gate and before any was placed; CrashLogger.log empty, no CRASH line. A
  third run with Wine's trace on (`WINEDEBUG=+seh,+process`, `diag-seh`) ran
  through, so the trace showed nothing. With the sound on the same scenario
  passed 3 of 3 times that day. A fourth with the sound off, light, with
  `+process` alone (`gate-guards-21`, 18:26) ran through as well. And once
  with the sound on (DSOAL): `artifacts/perf-horde/q-avoid-1`, 19:39, on the
  Gold Road 42 s into the run, after the mark `ready` and before a walker
  was placed, some 30 actors in high process - so the sound being off is
  not what it takes (1 of 17 crowd runs that evening). Not explained.
- **FIX BUILT 2026-11-14, ESP not yet deployed - the held dungeons' rumors
  never set a marker** (Nadi, Windows: "das gerücht kam oft aber kein map
  marker"). Cause, read off the ESP and Oblivion.esm: the rumor INFOs lacked
  the flag "Run For Rumors" (DATA flags 0x40; CS wiki Category:Editing
  Dialogue: an INFOGENERAL line's result script runs as a rumor only with
  it). Every vanilla rumor with a script carries it (0x0018B1F5: 01 00 44);
  ours read 01 00 00, so "set WalkersDungeonHeard to 1" never ran - the
  runner's GREETING with the same bytes worked. Fix: the flag, and the
  vanilla rumor's condition GetIsID player on the target (INFOGENERAL is
  also what NPCs say to each other); esp-write.py's read-back checks the
  flag. Not seen in a run: a rumor said by an NPC.
- **OPEN 2026-11-14 - a camp's people not at their camp** (Nadi, Windows:
  a camp on the road to Kvatch, "die 7 leute woanders"). Read off the log
  and the code (2026-11-14): the kit was set up at the save's camp (camp 10
  near Brina Cross Inn, its marker where the log says), the escort's kit
  was freed before - placement ruled out. Most likely, not proven: the
  refugees fought the Anvil siege's hordes nearby and stayed where the
  fight ended - their packages wander about their current place, nothing
  leads them back. The log cannot say where they stood: since 2026-11-14
  "Camps: camp NN slot S (...) at x y z, D from its spot; ... package,
  combat" every 10 s with the player within 4000 units (20 looks a
  session). Next: that line from Nadi's next sighting; then a leash
  (small to medium) if they wander.
  **Leash BUILT 2026-11-15, not run in the game** (Nadi: go before the
  log's proof). The cause in the data, read: both camp-life packages are
  near the CURRENT location (TWander 600 units, aaaSleepCurrent22x8 -
  esp-write.py WANDER_TEMPLATE, SLEEP_TEMPLATE), so one drawn off stays
  where it stopped. A package near the camp would need one per kit, but
  the four kits share their bases (one per outfit) - so `[Survivors]
  LeashUnits=1500` (0 off, LINK "Camps: lead strays home"): once a second a
  living camp's shown, living refugee out of combat more than LeashUnits
  from its spot is put on it as the kit's setting up does (MoveTo the
  camp's marker plus the spot, SetAngle, EvaluatePackage), only while
  neither it nor its spot is within 4000 units of the player
  (`kLeashUnseenUnits`, the corpses' distance) - none moves before his
  eyes; the player indoors: nothing. `LeashDue`, CampLogicTest TestLeash.
  Log: "Camps: camp NN ... led home" (40 a session). Harness camp-leash
  (`CAMP_SCENARIO=leash tools/camp-harness.sh`, `[Survivors] TestLeash=7`,
  run 20261115-195257, Linux): PASS - camp 07 living, slot 0 put 3000 off
  its spot, the player 9329 off it, "led home" the next second, 15 s later
  0 from its spot. Not seen: a stray of a real fight, the headset.
- **BUILT 2026-11-14, seen in the game 2026-11-18 - ended walkers' bodies lay for
  good** (Nadi: "viele walker leichen ... liegen ewig, kostet
  performance"; "go A + B"). `[Corpses]` (CorpseLogic.h): once a second
  over the walkers on the process lists, an ended body made in the game
  (FF... - PlaceAtMe references, which nothing else removes) is disabled
  once the player is `CorpseUnits=4000` away (one risen from someone,
  carrying his things, at `CorpseLootUnits=8000`); every `LogSeconds=60`
  the count of those lying. Placed spawns are left to their cell's reset,
  the pools' walkers to their pools. Not measured: whether dead walkers stay
  on the process lists (the count line will say), the frame cost of the
  bodies. In LINK since 2026-11-15 (version 41, "Ended walkers' bodies"):
  Enabled and the two distances; `LogSeconds` stays INI only (a log's).
  **Seen 2026-11-18** in the logs of ten harness runs of 2026-11-16/17
  (the camps', the sieges', the Legion's; `artifacts/hand-script/*/`,
  none made for it): 203 ended walkers taken out at 4001 units and beyond
  (TakeAwayBeyond 4000), 28 risen ones with their things at 8134 and beyond
  (8000), each Disable handed to xOBSE (1); and dead walkers do stay on the
  process lists - the count line read up to 34 ended of 115. Not measured:
  the frame cost of the bodies.

- **FIX BUILT 2026-11-14, not reproduced at will - the game ended when the
  runner was taken away with his dialogue open** (harness camp-escort
  20261114-071136, CrashLogger 2026-11-14 06:12 UTC: EXCEPTION_ACCESS_VIOLATION
  at 0x0059F64C, eax the runner 25000A78, esi the DialogMenu, ecx 0). Read
  off the EXE: 0x0059F640 takes the DialogMenu's speaker at +0x60, his
  process at +0x58 and calls through its vtable; a disabled actor has no
  process. The log before it: "runner - the news is told", the test's
  "player taken to the camp", "runner - taken away (88090 units from the
  player)" - his line was still being said. The plugin's clocks ran on in
  the dialogue (the game's frame seconds do) while its world stood. Fix:
  a tick counts no seconds while the dialogue menu is among the interface's
  open menus (`TickSeconds`, `MenuStackHolds`, TimingLogicTest) - nobody is
  taken away, moved or reset while the player talks; the same holds for an
  escorted one's reset and a gate guard sent back in. Since the runner was
  built (990d60e), so in the Windows build of 2026-11-13 too. Not
  reproduced at will: the window is the seconds of his one line (two
  scenarios tried - the player moved off by `cow`, which closes the
  dialogue first, and a hundred seconds' wait, by which the dialogue had
  closed itself). After the fix: runner-city and two escort runs through
  without it. Not changed: behind the other menus that hold the world (the
  journal's box) the clocks run on - seen in camp-escort 20261114-072348,
  where the runner's news opened the box and nobody moved for the test's
  twenty seconds; tools/camp-harness.sh turns the held dungeons off for its
  runs since.

- **FIXED 2026-11-14, harness PASS, Windows open - LINK's menu moved four
  settings off their defaults** (Windows session 2026-11-13, OblivionWalkers.log:
  "LINK: ini_grab_chance now 65", "ini_siege_min now 36", "ini_siege_max now
  116", "ini_night_speed now 1.25" in one step). Cause, read off LINK.esp's
  slider scripts: a slider keeps a position, cut off, and writes that
  position's value back when its page is shown. Fix and test: 4.18, "The
  sliders hold whole numbers only". Nadi, 2026-11-14: the sliders would not
  move in VR - OBVR's part, its session is told. Harness 2026-11-14: the
  version's change seen ("the plugin INI's values written into the quest's
  196 of 196 variables (version 39 was 0)"); LINK's page itself not opened -
  tried from the console: `Call` by the script's editor ID (xOBSE: "Unquoted
  argument ... will be treated as string"), `Call (GetFormFromMod ...)`
  ("Expected user function."), `DispatchEvent "LppShowModConfigMenuRequest"`
  (run, no menu; with an eventSender longer than the 96 characters OBVR's
  console lines take). Then through the plugin: `[Debug] TestLinkPage=N`
  (INI only; `LinkPageTest`, LinkLogicTest) shows the plugin's page N
  seconds after a load and leaves it five seconds on, by LINK's own two
  scripts called through xOBSE's script interface (CallFunction; LINK.esp
  000832 LppApiShowModConfigMenu, 012DA0 the Return button's). Harness
  `tools/link-page.sh` (harness/link-page.txt), 20261114-081926 **PASS**
  with the values that went wrong on Windows (grab 66, sieges 40 to 120,
  night pace 1.30 as LINK's 130): the page shown (the picture: LINK's
  "OblivionWalkers" page) and left; the one value the console had set
  between two positions, 4.3 of a slider by 0.5, came back as 4.0 - the
  page does write its positions back - and no other "LINK: ini_... now"
  line. Not covered by it: a slider dragged by hand, and the page in VR.

- **FIX BUILT 2026-11-14, Windows open - the runner did not reach a player
  who stood in a city** (Windows session 2026-11-13: sent the second the
  player stepped out of a house in Anvil, "the land there 141, the player at
  295", then 1331, 1070 and 1440 units from him at the three asks to speak,
  taken away at 1758; the player read the notice on MOO's board meanwhile).
  Fix: he is sent in the open land only - out of doors in Tamriel's own
  worldspace (`MessengerLand`, DungeonQuestLogicTest: indoors, a city's
  worldspace, another land, none known - none). In a city the notices and
  the rumors tell. Not told apart: a city a mod opens into Tamriel. The log
  now names what told: "a paper told the news before he did" or "the news is
  told (his line, or a rumor's)". Harness `tools/dungeon-walkers.sh
  runner-city` (harness/dungeon-runner-city.txt), 20261114-072138 **PASS**:
  in Anvil's streets "held back: the player is not in the open land
  (indoors 0, worldspace 0001C31A)" and no runner; in Tamriel "sent with
  news of kind 2", told to speak at 1061 units, "news - told to the player
  (site 0)", the quest at stage 20, taken away.

- **FIX BUILT 2026-11-14, not seen in the game - an escorted refugee reset
  seventeen times in a row** (Windows session 2026-11-13, camp 37, the first
  escort: slot 7, the last one alive of seven, "held by package FF00E21C
  (type 20): reset" and sixteen more, a new package ID each time, with the
  player 132 up to 4385 units away, then "the escort failed: left behind").
  Read: type 20 is the engine's GREET (4.20.6's note of 2026-11-14, the
  EXE's GetCurrentAIPackage). Derived, not read: with the player thousands
  of units off he greeted no player - xOBSE's procedures have a GREET_DEAD,
  and his six dead lay about him. Not known: whether the reset (a Disable
  and an Enable, which may clear what he has greeted) kept the greetings
  coming, and whether he follows once they are left alone. Fix
  (`EscortResets`, CampLogicTest): no reset for a greeting - it is left to
  end, the follow sent on at every EscortFollowSeconds - and no second reset
  of the same one within 30 s (`kEscortResetGapSeconds`), whatever holds
  him. The log says once per hold "held by package ... (type 20), left to
  end (a greeting)". To look at in the next Windows log: whether one so
  held comes along. Harness 2026-11-14, `CAMP_SCENARIO=escort-dead`
  (harness/camp-escort-dead.txt: [Rise] off, three of the seven killed by
  the console), 20261114-073033: the four alive 187 to 227 units from the
  player twenty seconds after the ask, their packages of type 1 and 5 only
  - no greeting by their dead: the GREET_DEAD guess is not borne out, what
  made the greetings on Windows stays open. `CAMP_SCENARIO=escort`,
  20261114-072722: the camp was attacked, all six alive fighting (type 12,
  left to the fight), brought in by the test's move. Neither run had a
  package of type 18 or 20, so the reset's new rule ran by its unit flows
  only.

- **FIXED 2026-11-14, harness PASS, Windows open - the held dungeons' beds
  did not show** (2026-11-13, harness dungeon-beds 20261113-211250: laid by
  the log, not in the eye pictures, no sleep menu on activation). Cause,
  measured: the kit goes into a place while the player still stands before
  its door, and the beds were laid right after it - into a cell not loaded.
  A bed moved and enabled so lies in the cell at its spot, enabled, and
  never gets its 3D, also once the player is inside (the log's new "beds -
  bed N lies at ... enabled 1, its 3D 0", runs 20261114-073354, -073610,
  -075735; a Disable and an Enable a second apart changed nothing; neither
  did waiting for the loading screen alone). The same two console lines
  with the player inside show the bed at once (harness/bed-probe.txt,
  tools/bed-probe.sh, 20261114-075333, step g: the plugin's own anchor and
  offsets; its steps a to d: moved then enabled, enabled then moved, a
  PlaceAtMe - all show; a bed moved again after it showed keeps its place
  in the picture). Fix: a bed is laid only with the player inside the place
  and no loading screen up (`BedsLieNow`, DungeonQuestLogicTest) - one a
  second from then, on the far spots. Harness dungeon-beds 20261114-080002
  **PASS**: "lies at ... enabled 1, its 3D 1" for the three, the eye picture
  bed0 shows three bedrolls at the foot of the stairs, the console's
  activate opens the sleep menu ("menu SleepWait"). Not looked at: the beds
  of a place the player is in when a save is loaded; whether a bedroll
  stands in someone's way at a spot.

- **FIXED, seen on Windows 2026-11-13 - no refugee ever asked to be led** (Nadi, 2026-11-10:
  found a camp, could start the escort nowhere). Cause, read: the escort's greeting,
  its topic "Safety" and its lines sat in the LINK quest, priority 0; the game says the
  first GREETING info whose conditions hold, taking the quests by priority (CS wiki Quest
  Data Tab; Dialogue Tutorial, "NPCs won't say my stuff"), so every generic greeting went
  first and the topic was never added. The harness had set the ask global directly and
  never spoke. Fix: the escort's dialogue in a quest of its own, WalkersEscortQuest
  (0xA46), start game enabled, priority 50 (the convention's miscellaneous quests; below
  guilds 60, the main quest 85, crime 90); tools/esp-write.py reads it back. Seen on
  Windows 2026-11-13 (OblivionWalkers.log): "camp 37 near Anvil Lighthouse - the escort
  begun, 7 set out for Anvil Dock Gate" and, at the second try with the one left, "the
  escort arrived: You brought 1 of 1 refugees safe to Anvil Dock Gate (+2 fame, 300 gold,
  a thing of theirs)". The same priority 0 holds for the sieges', the night's and the camps'
  rumors (INFOGENERAL) - not measured whether they are ever said.
- **Rise stand watch, 2026-11-10:** every raise (a walker up again, the swap's walker, the
  siege pool's, the safeguard's) is watched; one still within 16 units of its spot 20 s
  after the raise logs "Risen: ... still on its spot" with its health, fatigue, 3D,
  process, package and flags (RiseLogic.h StandWatch, RiseLogicTest).
- **FIX BUILT 2026-11-10, harness and Windows open - the game crashed in a horde follow
  package** (OBNG's reading of two Windows crash logs of 2026-11-10, 20:40 and 21:08:
  EXCEPTION_ACCESS_VIOLATION at 0x0064F67C, call trace 0x0064F650 <- 0x0063A993 <-
  0x006587CE, the current package 37000816 / 37000817, WalkersHordeFollow00/01). Cause,
  read: the plugin wrote the leader's raw reference pointer into the group's follow
  package (src/Horde.cpp AimFollow, as xOBSE's SetPackageTarget does) and never took it
  back - once the leader was gone (cleaned up, unloaded, another load) every follower ran
  a package pointing into freed memory, and 0x0064F650 read the reference's flags there.
  A null target is no way out: 0x0064F840 and 0x0063D0C0 call through the target
  without a check (REA 2026-11-10). Fix: each frame a package whose leader is no longer
  the reference the game keeps under his ID, or is dead, disabled or unloaded, is aimed
  at its group's own marker (persistent, never freed); every load and new game aims all
  sixteen there; an aim at a leader that does not hold is refused and tried again
  (HordeLogic.h FollowTargetHolds, HordeLogicTest "The follow package's target").
  `tools/horde-leader-gone.sh` 2026-11-11 07:58 PASS: groups formed, killall, every dead
  leader's package aimed at its marker, none failed, the walkers up again.
  Not covered: a leader freed within the very frame he is still alive, enabled and
  loaded - the engine frees no such reference as far as read, not measured.
  Separately read by OBNG, cause unknown: the form heap 91 % and 99 % full at the two
  crashes against 33-65 % in every older crash log.
- **OPEN 2026-11-10 (Nadi, Windows, the siege save among others) - risen walkers lie on
  the ground and twitch** ("walker manchmal am boden wiederbelebt ... zucken aber auch
  nicht aufstehen"). Not read: which raise it was (the rise again of DieOnlyBeheaded,
  RaiseAsSelf; the siege pool's console Resurrect; the safeguard), which walkers, what
  their fatigue and process were. The session's log is gone - only the last two were
  kept; since 2026-11-10 the last 20 sessions stay in OblivionWalkers-logs. Next: the
  log of the next sighting, or a harness run on the siege save killing walkers that are
  not beheaded and watching each risen one off its spot.
  **Harness 2026-11-11 07:54 PASS, not reproduced** (`tools/rise-twitch.sh`, the spawn
  replacement off for the run): killed standing, in flight (push 20), lying (push 5),
  unloaded while it got up - all four raised and walked off within 20 s; killed by an
  NPC (Oblivion.esm's 0002C0B9 as the killer) ended and stayed down. One earlier run
  (2026-11-10 23:13, push 30, killer none) logged FF00114F "still on its spot" 20 s after
  its raise - alive, health and fatigue full, high process, the horde's travel package
  (type 6), not in combat; whether it lay or stood is not known (the knocked state is
  logged since). Next: the log of Nadi's next sighting.
  **Cause, derived 2026-11-11, fix built** (Nadi: "die walker wollten wiederbelebt werden
  aber blieben dann am boden liegen und machten sounds und drehten sich"): alive - sounds,
  turning - but the get-up broken off. The CS wiki's Resurrect: "Scripting or AI packages
  may interrupt the animation". The horde handed a just-raised walker its package within
  the second (it counted as fit: alive, high process, 3D, outdoors), the slow aggression
  its StartCombat once near someone. Fix: a walker getting up - the engine's knocked state
  not 0, or raised within 6 s (RiseLogic.h GettingUp, kGetUpGraceMs) - is busy for the
  horde and skipped by the slow aggression. The stand watch now watches the full 20 s and
  logs "not up" when it never moved or is still knocked (a lying body turned by the AI
  moves too). Harness 2026-11-11 09:10 with the fix: all four raised and up after 20 s
  (moved, knocked state 0), the NPC-killed walker ended. The bug was never reproduced in
  the harness before the fix, so this run shows no regression, not that the fix cures
  it - that is Nadi's next Windows run.

- **OPEN 2026-10-28 night (Nadi, Windows, for the next day) - some walkers are peaceful**
  ("zombies waren teilweise friedlich zu mir auch zu guards"): some walkers neither attack
  the player nor guards. Not read yet: which ones (spawned, risen or replaced), their
  faction, aggression and confidence as the engine has them, and whether a load or a
  disposition change (OBVR's slap or middle finger, a yield) made them peaceful. First
  step: the plugin's log at the next sighting plus `getav aggression` / `getfactionrank`
  on one of them in the console; then a harness or unit flow for the rule that decides
  their hostility.
  **Suspect, 2026-11-04** (Nadi: Oblivion Combat Extender puts attacker and player in one
  faction when the player goes down; he removed the mod): OblivionCombatExtender.esp
  carries the factions xLDDFaction, xLDDDuelFaction, xLDDPlayerFaction and a script
  calling xLDDRemoveNPCFromFaction over GetNthFaction (strings read off the ESP) - it
  does change factions. Not measured on a walker. On 2026-11-04 the mod is still in the
  Windows Data folder and in Windows' Plugins.txt (line 55), not on Linux. A faction
  given to a reference stays in the save after the mod is gone, so walkers made peaceful
  in an old save may stay so. Next: Nadi's word on whether it still happens without the
  mod; if it does, the console check above.
  **Cause found, 2026-11-08** (Nadi, Windows run of 2026-11-07: "teilweise passiv", and
  they attacked no townsfolk). Measured:
  - The walkers' faction is right. CreatureZombie1..4, which every walker copies, are in
    UndeadFaction (0009DB1F) and NecromancerDungeon (0004B90C), aggression 100 and
    confidence 100 (read off Oblivion.esm, AIDT and SNAM).
  - NoLevelingXP sets a dead walker's Confidence and Aggression to 0 in OnDeath
    (src/Rise.cpp, kLevelingHoldLines), because Ultimate Leveling is loaded on Windows
    (log line 28).
  - With DieOnlyBeheaded=1 the same walker gets up again. Nothing sets the two values
    back. In the log of 2026-11-07 23:45, 103 walkers killed by the player rose again,
    for example FF00D860 and FF00D86B ("Confidence and Aggression to 0", then "down - it
    gets up again").
  Derived, not measured: a risen walker with Aggression 0 starts no fight, with the
  player or with townsfolk. Not measured: that the values survive the engine's
  Resurrect (`getav aggression` on one such walker settles it).
  Same flaw for Oblivion XP (kObXpHoldLines: its eight attributes, Health among them, set
  to 0). Not loaded on Windows.
  OblivionCombatExtender.esp is still in Windows' Data folder and Plugins.txt (line 55,
  2026-11-08), so the first suspect stays open beside this one.
  **Cause measured 2026-11-08** (harness/leveling-rise-again.txt, Linux, Ultimate
  Leveling loaded, SlowAggression=0): before the kill "base Aggression 100, Confidence 100
  (its record 100, 100)", after it "base Aggression 0, Confidence 0 (its record 0, 0)". The
  hold's SetAV writes the creature RECORD, which every walker of that base shares. So one
  kill made every walker of that look passive, risen or not - worse than first thought.
  **Fix, harness PASS 2026-11-08 10:27:** the plugin reads the walker records at the main
  menu, before any save, and gives each record its held values back every frame
  (Rise.cpp KeepWalkerRecords, LevelingLogic.h RecordValueBack: the last value above 0
  it saw, else the one at the start; a value changed but not to 0, like the night's speed,
  is left). Ultimate Leveling has counted the kill by then: "XP 0 before, 0 after". Log:
  "Leveling: walker record 26000801 Aggression 0 - back to 100", the same for Confidence;
  the walker got up and held and bit the player again. A first per-reference fix (SetAV
  back on the live walker, 1c945f0) never fired, because the record itself read 0; it is
  gone. Not measured: whether a save stores the zeroed record (Nadi's Windows save of
  2026-11-07 may hold zeroed walker records; the fix writes them back either way).

- **Fix BUILT 2026-11-08 - a quest's creature became a walker** (Nadi, Windows: Revenge
  Served Cold, "alle goblins durch walker ersetzt"). Measured in Oblivion.esm: SQ03 needs
  only SQ03JadeNecklace in the player's inventory (SQ03JadeNecklaceScript, OnAdd player
  sets stage 10 or 30). The necklace (CLOT, quest item flag 0x400) is carried by
  SQ03CreatureGoblin2..4, the entries of SQ03LL1GoblinBossLvl100, which SQ3BossRef places
  in Exhausted Mine. Those goblins have no script, so the Goblins category turned them
  into walkers and the necklace was gone. In Oblivion.esm 25 creatures without a script of
  their own carry an item with the quest item flag (SQ01's ogre, SQ03's goblins, SQ09's
  slaughterfish, MG07's skeleton, MS06's captain, MS16's ogre, SE03's grummite shamans, the
  unicorn). Rule now (ReplaceLogic.h CreatureFacts.questItem, Replace.cpp
  CarriesQuestItem): a creature whose inventory holds an item with the quest item flag
  stays itself, whatever its category; only a [ReplaceExceptions] line of 1 makes it a
  walker. Its INI note reads "carries a quest item". Unit flows in ReplaceLogicTest and
  CategoryLogicTest.
  Not covered: SQ06's bears carry SQ06BearFang, a scripted MISC without the quest item
  flag, so they still become walkers; a quest that counts kills of a base. A creature
  already spawned as a walker in a cell stays one until the cell resets. Not run in the
  game yet.
- **OPEN - Quest audit, measured 2026-11-08** (Nadi: "ja mach mal A erstmal alles
  messen"). `tools/quest-audit.py <Data> <Plugins.txt>` reads the load order (39
  plugins, Linux) and writes `artifacts/quest-audit/summary.md`. "Named by a quest" =
  in the quest's script, stage results, targets, conditions, or its dialogue. "Replaced" =
  every leveled-list base the two keep rules (scripted, quest item) leave - an upper
  bound: the categories are not applied. Of 4197 leveled-list bases 299 are kept.
  - Gap 1, a needed item without the flag: only SQ06 (SQ06BearFang on its six bear
    bases) has an item of its own. 35 more quests name ordinary items (torches,
    clothes, ingredients such as MinotaurHorn, DaedraHeart) that replaced bases carry;
    those come from elsewhere too - not a block, but fewer of them in the world.
  - Gap 2, a placed leveled list named by a quest: 14 quests; 10 with replaced bases
    in the list - Dark07Medicine, FGC03Thieves, MG01Destruct, MG14Plot, MS16A, MS18,
    MS49, SE03A, SQ06, TG09Arrow. Safe already (all kept): SQ03, SQ09, ND10. Plus 18
    object scripts (FanacasBossREF, MG08, MG10 summons, MOO's placers) and 79
    persistent placed lists named by nothing.
  - Gap 3, a replaced base or list named by a quest (GetDeadCount and the like): 3
    quests - MG01Destruct (its zombie bases), NPCAdventurer (conditions), SE14 (its
    attack lists). 110 more names are mod scripts (MOO, Basic Primary Needs) that read
    the lists - not quests.
  - Not measured: whether a quest really breaks when its named one is a walker. A kill
    by reference (GetDead) likely still counts - but a walker that rises again, an
    item the quest needs, or a line to speak are lost. Not seen: names built at run
    time, leveled item lists in inventories.
  - Measured in memory 2026-11-08 (`harness/quest-probe.txt`, Linux, [Debug]
    QuestProbe=1, Replace.cpp ProbeQuests): at the main menu, before any load, the
    quests' scripts (TESQuest +0x1C), their stage result scripts and their targets
    (+0x48, target +0x0C) are in memory with every name resolved - placed references
    with their base (SQ06's 18BA01 base 18AE3C LVLC, MS18's nine wave refs, SE03A's
    three knights, TG09Arrow's target 9836C base 3EE6B). A stage item holds its result
    script inline at +0x0C (the Script vtable 00A49DA4 there, in every item of seven
    quests); a Script's names at +0x40 {var, next}, a name's form at +0x08. Dialogue
    result scripts are read from the file on demand (xOBSE GameForms.h TESTopicInfo
    unk34) - not in memory; only NPCAdventurer would need them.
  - What a keep rule would keep (the audit, quest scripts, stage results, targets):
    20 lists named directly, 43 with the lists nested in them. Among them generic
    lists used across the world: LL1MythicEnemy100 (FGC03's respawn), LL1ConjurerDaeda75
    (TG09's target) directly; LL1BanditMelee100, LL1Minotaur100, LL0WraithFaded100 and
    Shivering Isles creature lists only nested.
  - **BUILT 2026-11-08 - option 1** (Nadi: "1) default an"): `[Replace] KeepQuestLists=1`
    (LINK version 26, last setting, header "Spawns - quests", redoes the spawns when
    switched). At the first pass (the main menu) Replace.cpp CollectQuestNames reads every
    quest's script, stage result scripts and targets: a leveled list named - itself or
    through a placed reference - is a quest's, and every entry in it stays its own
    (ReplaceInList, even against an exception of 1); a creature or person named is
    CreatureKind::QuestNamed, kept like a quest item carrier (an exception of 1 still makes
    it a walker). Lists nested in a quest's list are not kept (option 2 would). No extra
    walker entries (ExtraPercent) in a quest's list. Log: "Quests: ... leveled lists a quest
    needs", "Spawns: KeepQuestLists=1 - N of the lists are a quest's; E entries ... stay
    their own". Unit flows in CategoryLogicTest TestQuestNames, ReplaceLogicTest, LinkLogicTest.
    Harness `harness/quest-keep.txt`. Not covered: dialogue result scripts (NPCAdventurer),
    lists nested in a quest's list (Dark07's bandits, SE14's, the minotaur ones), spawns
    already made walkers in a save until their cell resets.
    Harness PASS 2026-11-08 (Linux): 605 quests, 20 lists a quest needs (the audit's
    20), MG01's seven zombies the only leveled-list bases kept by name; 52 entries kept
    at the main menu, 22 at the pass after the load (not explained). Not played
    through: a quest with its foes; the Windows run; the headset.
  - The nested lists checked 2026-11-08 (Nadi: "schau mal die quest lücken nach"; the
    audit plus the quests' script sources, SCTX in Oblivion.esm). Lists nested in a
    quest's list, walkers possible there: FGC03Thieves' LL1MythicEnemy100 (imps,
    minotaurs), TG09Arrow's LL1ConjurerDaeda75 (scamps), SE14's two attack lists (all
    their creatures and the bandits are nested). Dark07Medicine and MG14Plot have none
    that turn (an earlier guess named Dark07 - wrong). Read in the scripts: FGC03 enables
    FGC03EnemyRespawn at stage 100, after the quest is done; TG09 names its list's spot
    only as a target; SE14's attacks are the post-quest settlement raids (SE14Script:
    "this script will handle the post-quest activities"), counted by
    SE14AttackCountScript off the lists' template 0004682E, reset after 3 game days
    when not quelled. So none blocks a quest - derived from the scripts, not played.
    Open: whether a walker spawned from SE14's list gets the template's script (then
    its death counts). Not built further.

- **FIXED 2026-10-27 - Ten walkers at once are one look** (Nadi, Windows, 2026-10-27: "wenn 10
  walker auf einmal spawnen dann ist es immer der selbe typ aus unserem
  pool, aber es sollten 10 unterschiedliche sein"). Seen in his log too:
  MemorialCave's dead FF001548..FF001550 all base 2500093B. Cause, read in
  the ESP and the plugin: WalkersZombieVariant holds each walker with a
  count (1..10, `SpreadCount`), so one draw picks one walker and the engine
  makes count copies of it. Measured (`spawn-mixed.txt`, 2026-10-27 14:41
  control, 14:44 with `esp-write.py --test-nested-variant`, Linux): four
  placements of the list gave one base each (3, 8, 3, 2) - and with the
  count moved onto an entry pointing at a second list of every walker once,
  still one base each (2, 9, 9, 3): the engine draws a nested list once and
  copies it count times - with the list's flags 0. Read with REA after it
  (Nadi: "go A", the engine side): creatures from a leveled list go through
  TESLeveledList's CalcItemForContainer (0x0046CDE0; the summon effect
  0x006A5C60 casts to TESLevCreature and calls it), which draws a list with
  LVLF bit 2 once for each of the count. The probe with that flag on the
  nested list (15:37): 4, 4, 6, 3 walkers, every one a different look. Built
  so (the any-walker list, 4.1 "The spawns"); no engine hook needed.

- **Crash on loading a save inside a dungeon** (Nadi, Windows, 2026-10-27
  13:54, CrashLogger.2026-10-27-12-54-52.log): access violation in
  NiGeometry::Render+0xA (0x00722A1A, caller 0x00719BAE), ecx a
  Lighting30ShaderProperty where a geometry is expected; on the stack two
  walkers FF0013A9 and FF0013AA (base 25000802, cell "Temp Pathgrid"), the
  horde's follow package 25000818, a SaveGameFile. Read in that session's
  OblivionWalkers.log.prev: the plugin never named either walker (no death,
  swap, horde follow, MOO strip or loot block); 818 went to FF0012EA/EC/EE
  only - derived: the two carried it from an earlier save. The performance
  session reads the engine side. Not read: whether the plugin's frame tick
  runs during a load and hands console lines (the MOO strip's second
  RemoveItem, the horde's MoveTo) to references being torn down.

- **Built 2026-11-04, off by default: `[Rise] NoRiseInCities`** (Nadi: "bau die
  stadt regel, default off") - nobody killed in a city's streets (the
  worldspaces Oblivion.esm puts under Tamriel for the eight cities,
  IsCityWorldspace; not the houses) rises; the safeguard takes them as any
  victim of the walkers. harness/rise-no-city.txt 21:24 PASS: a bandit killed
  in Bravil's streets "stays down (in a city ...)", no rise. The earlier entry:
- **Walkers can still be made in a city** (2026-10-26): the rise has no
  city rule - a person it takes who dies in a city gets up there as a
  walker (derived from the code; no run). **Decided: no city rule** (Nadi,
  2026-10-26: "keine stadt regel") - not a bug, as meant; a walker that
  follows the player in may stay.

- **Dense dungeons cost frames** (Nadi's Windows headset run, 2026-10-26
  12:48-12:55): in Fort Urasek's Company Billets (FortUrasek02, 000CA58F)
  83 walkers stood on the process lists, 42 in high process; after the
  load into it 18 walkers were in view and the frames ran 22-23 ms for
  13 s (SteamVR half rate - 931 of the session's 974 half-rate frames,
  from the performance session's reading of OBVR.log), up to the crash
  (left aside, Nadi). The cell has some twelve creature spawn points, each
  1 to MaxCount (10) walkers. Linux harness, headless
  (`perf-fort-urasek.txt`): MaxCount=10 - 47 walkers, 3.7 % reprojected;
  MaxCount=3 - 19 walkers, 1.4 % - one run each; those runs measure the
  walkers' AI, not their drawing (11 and 0 walkers came near the player,
  no capture ran). Whether the Windows frames are CPU or GPU is not
  measured; the CPU side wants walkers placed around the player with
  OBVR's performance capture on, the Pimax's GPU side a Windows run.
  The CPU side, measured 14:15 (`perf-walkers-in-view.txt`, Linux, 75 Hz,
  dual pass): eighteen walkers standing in view cost 3.3 ms of CPU a scene
  pass (0.89 -> 4.17 ms mean), some 0.18 ms a walker and pass; frames over
  20 ms went from 0.2 % to 21.7 %. Derived: on the same CPU at 90 Hz
  (11.1 ms) that alone explains Nadi's half rate with 18 in view - the
  number of walkers in view is the cost, so the number made per spawn
  (MaxCount) is the mod's lever. Actor shadows on top (15:02 and 15:06,
  iActorShadowCountInt 0 against 10, the walkers standing): 3.73 against
  5.15 ms a scene pass, frames over 20 ms 20.8 % against 75.4 % - ten
  shadow-casting walkers cost 2.8 ms a stereo frame, and Nadi's Windows INI
  has iActorShadowCountInt=10, iActorShadowCountExt=10 (Linux 5 and 3).
  Built in OBVR on Nadi's call (f53cf6d, `[Render] ShareActorShadows`,
  default off until the headset): the second eye keeps the first eye's
  shadow maps - with ten casters scene_pass 3.85 against 3.35 ms, frames
  over 20 ms 6.7 % against 1.1 % (`perf-walkers-shadows-shared.txt`, the
  eyes' dumps alike in `-eyes.txt`). Options for Nadi: (A) keep
  MaxCount 10 (his default since 2026-10-24); (B) a lower default, say 4;
  (C) a cap per cell. **Decided A** (Nadi, 2026-10-26: "maxcount bleibt
  10").

- **Walk-only reaches only 16 walkers of each kind** (found 2026-10-26
  reading the code for the pool of 21): `Rise.cpp` StepWalkers collects at
  most 16 references per walker base each frame (`refs[16]`), so with more
  than 64 walkers loaded (four bases) the rest keep running when their AI
  asks for it - `[Zombies] Walk=1` does not hold for them; AvoidChapels
  missed them the same way. **FIXED 2026-10-26** (Nadi: "ja"): one walk of
  the process lists a frame for every walker kind (`Rise.cpp`
  CollectAllWalkers, `RiseLogic.h` KeepWalkers - sorted, each once, up to
  256), used by StepWalkers and the horde; a summary line every 2 s.
  `gate-guards-21.txt` 12:23: "111 walkers on the process lists, 111 of
  them in high process kept walking", up to 2056 runs turned to walks in
  2 s (the AI asks again every frame). The cost of the walk itself is not
  measured apart (the run reprojected 69 %, headless, 111 walkers and 21
  guards).

- **A victim stays down while walkers camp at the body** (2026-10-26,
  `gate-guards.txt` 11:54): the safeguard noted Maeva the Buxom, killed by
  a walker at Whitmond, and a walker stood 51 to 95 units off her body for
  the 90 s to the end of the run - the rule (no walker within Radius) keeps
  her down as long as they stay. Options for Nadi: (A) keep waiting, as
  now; (B) after a limit (say 120 s) raise her at the nearest city gate's
  spot, where the guards are - "irgendwo sicher" - her AI walks her home;
  (C) after the limit raise her where she lies, among them. **Decided A**
  (Nadi, 2026-10-26: "A"): the safeguard waits until no walker is within
  Radius, however long - not a bug, the rule as meant.
  Seen again in Nadi's Windows run of 2026-10-26 22:28: a MOO Black Guar
  (FF000EEB, base MOO 09976A) killed three walkers and was killed; a walker
  stood 61 to 368 units off it for 446 s, then the Guar left the list
  without a line - alive again or gone from the game, which is unknown.
  Since 2026-10-27 the step hands every one leaving the list unraised to
  the log ("Safeguard: X off the list after N s dead - alive again by other
  means / gone from the game"), `SafeguardLogicTest`.

- **RESOLVED 2026-10-25 09:24 (1883c49) - "Zombies ersetzen nicht die leiche
  am boden sondern schweben fallend auf den boden ganz runter und stehen dann
  erst auf"** (Nadi, Windows, 2026-10-24 evening; relayed by the OBVR
  session with Nadi's OBVR log D:/Modding/OBVR/artifacts/scratch/
  OBVR-win-20261024-2229.log): the swap showed the walker standing on the
  corpse and killed it there, so its fall was seen, the corpse already gone.
  Now it drops unseen and the two change places once it lies (section 4.1,
  the swap's look; `rise-swap-look.txt` PASS), and since 2026-10-25 it is
  laid into the corpse's place or pose first (MatchCorpse).
- **"Zombies respawnen unendlich"** (the same session) - the walkers getting
  up again and again: MOO's zombie resurrect, the entry below.

- **Walkers get up again and again with MOO** (Nadi, Windows, 2026-10-25):
  not the plugin - its death watch keeps a dead walker down ("stays down (not
  a person)"). Maskar's Oblivion Overhaul, read in its ESP's script sources:
  MOOInitNpcTokenForCreatureFunctionScript gives every creature whose model
  path holds `\Zombie\` a brain (MOOZombieBrain, MOO's 0F8B6D) at
  `ini_zombie_resurrect` percent (70), and MOOTokenZombieScript (token
  MOOTokenZombie, 042C18) raises a dead zombie that still carries it
  (`me.Resurrect 1`). The walkers are copies of CreatureZombie1..4 with their
  models, and NoLoot keeps the brain out of reach. For now (Nadi): MOO's
  `set MOO.ini_zombie_resurrect to 0` in both installs (done 2026-10-25),
  noted in the README. The fix at the plugin is a head script of the
  walkers' own, later (Nadi) - or taking MOO's brain and token off a dead
  walker (small). Not seen in a log: the Windows log was not read (both NTFS
  volumes were dirty after the crash of 2026-10-24 21:40).
  **FIXED 2026-10-25** (Nadi: "go" for taking them off, MooLogic.h,
  `[Zombies] BlockMooResurrect=1`): read in MOO's ESP - its OnDeath handler
  (SetEventHandler "OnDeath" MOOOnDeathByCreatureFunctionScript) gives a
  dead "\Zombie\Skeleton.nif" the token MOOTokenZombie (CLOT, local
  042C18), whose script raises it 10.8 to 54 s later (GetTimeDead past
  0.003 * TimeScale * Rand(1, 5) hours) if it carries MOOZombieBrain (INGR,
  local 0F8B6D) or at ini_zombie_resurrect percent. The plugin finds MOO by
  name, checks the two forms' types (Clothing 0x16, Ingredient 0x19) and
  removes both from a dead walker at the next tick and 2 s on (the
  console's RemoveItem). `moo-stay-down.txt` 2026-10-25, MOO set to raise
  every zombie without a brain: with BlockMooResurrect=0 the walker stood
  again between 15 and 30 s after the kill and walked to the player
  (20:10); with 1 it lay dead to the end, 70 s (20:12). MOO's INI in both
  installs is back to MOO's own ini_zombie_resurrect 70 (Nadi, 2026-10-25:
  "2. ja mach"), so MOO's own zombies get up again as MOO means them to.

- **RESOLVED 2026-10-24 07:12** - the walker a few metres from the corpse, the man up again, old walkers raised: three causes, all measured (`rise-creature.txt` runs 3 to 5): the finder's radius missed the placed walker and matched old ones (now identity: the references before the PlaceAtMe against those after); a kill handed to the walker before its model existed left a "dead" body sliding at 400 units/s (the kill now waits for the model and lands in its first frame); and the two seconds of walking before the old finder gave up were the "few metres". The walker now drops within 40 units of the spot. The original entry, for the record:
- **The walker appears a few metres from the corpse in Nadi's game, not on it**
  (2026-10-23 21:23, his log): "walker 10000801 asked for at 3268 9112 40" and
  "no walker appeared within 2 s - he gets up as himself" - the walker existed
  (the player killed it later) but stood outside the finder's 150 units; the
  second rise found walker FF000F33 within the radius, killed it at once and
  raised it at 3983 8745 97, 550 units from the corpse - so the engine moves a
  placed creature to a spot of its own in that exterior (the hall's flat floor
  kept it on the corpse). Seen by Nadi as: zombie a few metres off, the man up
  again, later a second zombie and the first one up again. Fix planned
  (cheap): find the new walker by identity (the walker references before the
  PlaceAtMe against those after, no radius), `PlaceAtMe <base> 1 0 0` with an
  explicit distance of 0, and `MoveTo` the dead walker onto the corpse once
  its model stands, before the corpse is hidden; plus OblivionWalkers.log.prev
  so a player's log survives the next start.

- **Narrowed 2026-10-24 08:46** (seven outdoor runs): the disabled corpse is
  always and only the bandit the harness placed with the console's
  `player.placeatme` - in every outdoor run, with and without Ragdolls, MOO and
  both Enhanced Grabbing plugins, at the player's feet and 400 units off; an
  area bandit of the very same base (00069AD1) rose fine, and all 17 people of
  the area that died in those runs became walkers. In the hall the placed one
  rose. So a console-placed actor dying outdoors gets disabled by the engine or
  a remaining plugin some 20 s later - a harness artifact, not what a player's
  kills meet (Nadi's own kills rose). Who exactly I could not verify; the plugin
  leaves it alone.
- **Corpses disabled by something else before their rise** (2026-10-24,
  `rise-creature-outdoors.txt` runs 2 and 4, outdoors at Tamriel -29,5): a
  waiting corpse goes "absent (no 3D)" with its form flags 00000108 ->
  0000090A (0x800, disabled) some 20 s after the death, just before it is
  due; it never rises. The plugin disables a corpse only inside a swap, and
  none ran for these. Who does it I could not verify; the suspects are the
  mods installed 2026-10-23 21:20 (Ragdolls for Oblivion, Maskar's Oblivion
  Overhaul and others). Cheapest step that settles it: one run with those
  mods off. A design choice follows either way - rise from a disabled
  corpse too (place the walker at its last position) or leave it down.
  Status 2026-10-25 evening (looked at again on Nadi's "go"): that run was
  already made - the narrowing above (2026-10-24 08:46, seven outdoor runs,
  `rise-creature-outdoors-nomods.txt` among them): with and without
  Ragdolls, MOO and both Enhanced Grabbing plugins only the bandit the
  console placed goes disabled; the area's people and Nadi's own kills
  rose. Left open: who disables a console-placed corpse outdoors - the
  engine or one of the OBSE DLL plugins, which the ESP-off runs kept
  (EngineBugFixes, AveSithisEngineFixes, BA_EngineFixes, GPEngineFixes,
  Modern Engine Fixes, FriendlyCreatures and others; none of their INIs
  names corpses or dead bodies). Whether it reaches actors other mods place
  with PlaceAtMe (MOO's spawns are such) is not known. The decisive step: a
  probe on the engine's reference disable that logs, for a waiting corpse,
  the return address - inside Oblivion.exe or inside which DLL - small to
  medium (the plugin hooks no engine code yet). Not read yet: the disable
  routine's address - xOBSE's GameObjects.cpp names 0x004FBB30 (deepwiki),
  but the bytes there read as a list insert (REA), so that is unverified.
- **FIXED 2026-11-20 (9bb9acf), harness PASS - the held dungeons' first
  roll after a start used the menu's pool.** Found by 4.23 B's read 1 (the details there): the pool's
  quest check runs at the main menu, where references have their plugins'
  state, not the save's; the sites roll before the 5 s refresh brings the
  places back (whocomes run 2026-11-20 11:54: rolled with 37 of 91 in the
  pool, then all 91 back; a peer's run 15:13: rolled with 33, then 77).
  So the first roll picks from a third of the places, and can pick a
  place a running quest needs in the save. And the first step after a
  load gave a site up by that old pool: a refuge restored from the
  co-save in a place a quest had used before the load was lost at once.
  Fix: after a load or a new game the held dungeons neither roll nor
  give a place up for a quest until a look at the quests' references at
  least 8 s after it (DungeonLogic.h DungeonPoolSettled - later than one
  quest script pass, so Infinitum's start has disabled its targets);
  the log says "the pool settled N s after the load". Runs 2026-11-20:
  dungeon-settle (new: a refuge saved, VampTown71 enabled, the save
  loaded) - before the fix the refuge given up right after the load
  (red, 15:47), with it not (green, 15:50); whocomes apocalypse - the
  places rolled from 91 of 91 after the settle (red 11:54: from 37);
  dungeon-questrefs with Fort Horunn and dungeon-sites PASS (dungeon-
  sites' checker matched the occupants' co-save line as the sites' -
  fixed).

## 7b. Open decisions (2026-11-14)

Every decision still Nadi's, as a question, with its options, their cost,
the recommendation and what building each answer takes - so the build can
start on the answer. Nothing below is built. Building waits for the
answer; whatever needs the game waits for a free addressed to Walkers.

### D1. Dungeon sieges: too easy?

**Decided (Nadi, 2026-11-14): A** - left as it is; the refugees may hold a
siege alone. The plan for B below stays for later.

Measured: the refugees win without the player. Fort Ash, 8 people against
10 walkers (2026-11-13 15:46): all ended in under 110 s, no person died.
5 people against 12 walkers (`fight 5 12`, 2026-11-14 09:30): all ended, no
person died. The walkers stand at `[Zombies] HealthPercent=15` (Plugin.cpp
default), so they fall to one or two blows - derived, the blows per walker
not counted. Defaults now: `AttackWalkersMin=8`, `AttackWalkersMax=16`,
`WalkersAtOnce=6`, `WalkersOutsidePercent=50`, people 3-6.

Question: should a siege be one the refugees lose without the player, and
by which lever?

| option | what | cost |
|---|---|---|
| A | leave it: the refugees hold, the player's part is the reward | none |
| B | **the siege walkers' own health**: `[Dungeons] WalkerHealthPercent=50` (LINK), set on each pool walker when it is put into the place | small - one key, one call per walker placed |
| C | more walkers: AttackWalkers 12-24 (WalkersAtOnce stays 6, so no more actors at once) | cheap - defaults and a LINK version; the fight lasts longer, its outcome likely the same |
| D | the refugees' kills not final in a siege: a walker felled by a refugee rises again, only the player ends one | small in code; against the camps' rule (a walker felled by a refugee ends, 'WGCT') and a siege could then only end with the player there |

Recommended: **B**, with A as the fallback. It changes the cause (walkers
that fall at the first blow), not the length of the fight, and costs no
frame time: no more actors, one call per walker placed, the direct call of
ConsoleLogic.h. Not known yet: the value at which the refugees start to
lose. The cheapest step that settles it: one `fight 5 12` run each at 30, 50
and 70.

Building B:
- `DungeonSiteLogic.h`: `walkerHealthPercent` in the settings (1-100, 0 =
  the record's as now); a pure `PoolWalkerHealth(recordHealth, percent)`.
  Its flows go in `tests/DungeonSiteLogicTest.cpp`: 0 leaves the record's
  value, 1-100 scale it, the result is at least 1, and a value above 100 is
  clamped.
- `Plugin.cpp` reads `[Dungeons] WalkerHealthPercent`. `LinkLogic.h` gets a
  new slot, which bumps the LINK version, so `esp-write.py` writes the ESP
  anew. `OblivionWalkers.ini` gets the key with its comment.
- `Dungeons.cpp`: where a pool walker is placed (the slot raised or
  enabled), set its health by `DirectModAV(ref, kAvHealth, delta)` (Engine.h).
  `kAvHealth = 8`, xOBSE's kActorVal_Health, is derived from the order of
  the enum (Aggression 33 is measured). Read it off xOBSE before building.
- Harness: `tools/dungeon-walkers.sh fight 5 12` at three values, with the
  people's deaths and the time to "defended" taken from the log.

### D2. The quest box in the middle of a fight

**Decided (Nadi, 2026-11-14): A** - left as it is: the box opens when the
stage is told, in a fight too. The plan for B below stays for later.

Measured: the place's quest is told by `SetStage` (Dungeons.cpp `Tell`) on
entering a besieged place or hearing of it (stage 20), and when it is
defended or taken (stage 50). Each stage opens the game's quest box. Stage
20 costs one frame of 43-44 ms: the engine makes textures and reads files
for the box (the sampler, 2026-11-14). Stage 50 costs 6-7 ms. On entering, stage 20 falls into the fight's
first seconds.

Question: may the box open in a fight?

| option | what | cost |
|---|---|---|
| A | leave it | none; the box and its 43 ms frame come as the fight begins |
| B | **hold the stage while the player fights**: told once he has been out of combat for `JournalCalmSeconds=3` (INI), or when he leaves the place | small - a pure gate, one combat read a second while a stage waits |
| C | tell stage 20 before the fight: at the sight of the walkers before the door or on hearing only | small; the box comes as he arrives, often still before the walkers roused (5-9 s in fight-door) - not certain |
| D | write the entry without the box | unknown - the engine's quest-added display not read; medium to large, unverified |

Recommended: **B**. It keeps every stage. The 43 ms frame is still there,
but outside combat, where it does least harm. A pure gate is easy to test,
and the one engine read it needs (`ActorInCombat`, Horde.h) already exists.
Not measured: that `ActorInCombat` answers for the player as for an NPC.
The harness run below settles it.

Building B:
- `DungeonQuestLogic.h`: a pure `JournalWaits(bool inCombat, UInt32
  calmMs, UInt32 calmNeededMs, bool leaving)`. A stage due goes into
  `DungeonSite::journalDue` instead of being told at once. Its flows: told
  at once out of combat, held in combat, told after the calm period, told on
  leaving even in combat, and a newer stage replacing a held one (the
  highest kept; stage 50 replacing stage 20 tells only 50).
- `Dungeons.cpp`: `Tell` sets the due stage; the second step tells it when
  `JournalWaits` allows. `Plugin.cpp` and the INI get `[Dungeons]
  JournalCalmSeconds=3` (INI only, no LINK slot).
- The co-save: the held stage takes a byte of the site image that is now
  unused, if one is left; otherwise it is not kept over a save (a load
  tells it again from the state, `JournalNear`). Which of the two applies:
  read the image layout before building.
- Harness: in `fight-door`, the log has to show stage 20 only after
  "combat ended" (to be added) and never between the first rouse and the
  last kill.

### D3. When does Daedra step 1 come?

**Decided (Nadi, 2026-11-14): B** - right after 0.2.0. The two smaller
points below are still open.

Step 1 of 4.22 (the `KindLogic.h` unit, `[Daedra] Kind`, Kind 1 through
the spawn replacement and the game's Daedra lists, the summoners held back),
medium. Every "is a walker" test gets a second answer: 16 matches in
Rise.cpp (the definitions among them), 1 in Grab.cpp (grep 2026-11-14,
`IsWalkerRef`/`IsWalkerBase`);
Horde, Siege, Camps and Dungeons decide by their own pools.

Question: before 0.2.0, after it, or later?

| option | what | cost |
|---|---|---|
| A | now, before 0.2.0 | medium; 0.2.0 waits, and the release carries a change to the core of every walker rule, unseen on Windows |
| B | **right after 0.2.0** | medium; the release ships what has been tested, Kind=0 remains as it is |
| C | after the headset round of the dungeons | medium, later |

Recommended: **B**. 0.2.0 already holds 158 commits since v0.1.0. Step 1
touches every walker rule. Shipping the two together puts a new risk on top
of what has been tested.

Two smaller points of 4.22:
- The fallback (c) for Origin=1 with no gate open: **kept** (Nadi,
  2026-11-14), named `[Daedra] EverywhereUntilGatesOpen=0` (LINK): 1 -
  as long as no gate is open, the invaders come everywhere as with
  Origin=0; the first gate open, only out of gates. Built with step 3
  (Origin=1), its flows in that step's tests.
- A second Nexus page for the Daedra variant (same DLL, other INI defaults):
  undecided (Nadi, 2026-11-14: maybe). Decided once the Daedra are
  playable (after step 3), when there is something to show.

Building step 1, as 4.22 lays it out. First the unit:
- `KindLogic.h`: `enum class Kind { Walker, Daedra }`, with
  `RulesOf(kind)` returning which rules apply: rise, the head rule, the
  grab, slow aggression, the disguise and walk-only.
- Its flows go in `tests/KindLogicTest.cpp`, one per row of 4.22's table
  and Kind 0/1/2.

Then the call sites take the kind:
- Each `IsWalkerRef` site asks `RulesOf(KindOf(ref))`.
- Replace gets the Daedra lists through CategoryLogic.h's existing
  categories.
- `[Daedra] Kind` goes into the INI and LINK, which bumps the LINK
  version and needs a new ESP.

Harness: a forced Kind=1 spawn at Tamriel -29,5. Dremora and beasts have to
come, they must not rise, and they have to die as the game's do.

### D4. Release 0.2.0 - when?

**Decided (Nadi, 2026-11-14): B** - after Nadi's Windows test of LINK, the
runner, the beds, the escort and the walkers before the door. The comment
in xOBSE issue 263 comes only once 0.2.0 is published (Nadi, 2026-11-14),
with the release link.

Since v0.1.0 (2026-11-03), 158 commits. Draft changelog:
- **New:**
  - nights are worse (4.20.5)
  - noise draws walkers (4.20.2)
  - survivors' camps with escort and rewards (4.20.6)
  - walker blood as a disguise (4.20.1)
  - city sieges (4.12)
  - hordes wait out of sight at the gates (4.11c)
  - slow aggression (4.21)
  - refugees hold dungeons: sieges, places to clear, walker dungeons,
    journal quests, runner, notices, beds, walkers before the door (4.20.7)
  - others' kills end walkers (4.17a)
  - the grab's shock sounds
  - quests keep their foes (KeepQuestLists)
  - a victim is raised at home (Safeguard)
- **Fixed:**
  - passive walkers after Ultimate Leveling's hold
  - risen walkers twitching on the ground
  - LINK's sliders moving values
  - the crash with a dialogue open
- **Performance:** Walkers' own cost per frame, measured and cut. Engine
  calls replace console lines. Records are looked up once.

Question: when, and is a comment in xOBSE issue 263 after it allowed?

| option | what | cost |
|---|---|---|
| A | now, on harness coverage alone | small (pack, notes, upload); risk: the points open on Windows (LINK, runner, beds, escort, walkers before the door) ship unseen |
| B | **after Nadi's Windows test of those points** | small, plus his test time |
| C | after the headset round | small; later |

Recommended: **B**. The open points are what players meet first: LINK, the
dungeons and the escort, and none of them has run on Windows.

Building B:
- `docs/nexus.md`: version 0.2.0, the changelog above, the file names.
- `README.md`: the new features, in the plain tone of public texts.
- `tools/package-release.sh 0.2.0`: the zips into dist/, from the MSVC
  build.
- Then, each only on Nadi's OK: the tag v0.2.0 and the GitHub release, the
  Nexus upload (Nadi), and the comment in xOBSE issue 263 telling llde the
  range is in a release (draft below).
- Comment draft: "OblivionWalkers 0.2.0 is out and uses the registered
  range 0x2B00-0x2B0F: <release link>. Thanks again."

### D5. A living thing the player cannot reach keeps a place from being cleared

**Decided (Nadi, 2026-11-14): B - built the same day, not yet deployed or
run in the game.** The flags constants moved into `CreatureFlags.h` with
`SwimsOnly`, now shared by ReplaceLogic.h, SoundLogic.h and
DungeonSiteLogic.h. `BlocksClearing` is in DungeonSiteLogic.h, and its
seven flows are in `TestBlocksClearing`. `StepClearing` skips a creature
that only swims. A cell held for 60 s, and every 60 s after, logs "still
kept from being cleared after N s by <ref> (base, a creature or a person,
flags), U units from the player". All 34 unit test programs pass, and the
DLL compiles. It was not deployed: OBNG's Anvil series takes the DLL out
for each run, so the deploy waits for its free. The harness run is still
open.

Measured: `StepClearing` (Dungeons.cpp) notes a cell only when no living
actor is left in it except the player, his followers and Walkers' own. A
slaughterfish or a rat the player cannot reach keeps the cell uncleared.
The log does not name it. The spec names this as a risk; whether a run
showed it is not recorded.

Question: which actors stop counting?

| option | what | cost |
|---|---|---|
| A | name the blocker in the log only, decide later | cheap |
| B | **A, and creatures that only swim (TESCreature flags +0x28: swims 0x10 without walks 0x40) do not count** | cheap - a pure test on the flags read in section 2 |
| C | B, and a cell counts as cleared once its last living thing has been out of the player's reach for 60 s | small to medium; "out of reach" needs a path query or a guess by height, unverified |

Recommended: **B**. It cures the one case that is known and names any other
in the log, without guessing at reach.

Building B:
- `DungeonSiteLogic.h`: a pure `BlocksClearing(isCreature, flags)`. Its
  flows go in the test: a person blocks; a walking creature blocks; a
  swim-only creature does not block; a creature that swims and walks
  blocks.
- `Dungeons.cpp` `StepClearing` reads the base's flags. Once a minute it
  logs the blocker: its form ID, its base and the distance to the player.
- Harness: `tools/dungeon-walkers.sh clear` at a place with water. Which
  candidate has a slaughterfish is not yet known: find one with
  `tools/dungeon-candidates.py`.

## 8. Phases

1. **Engine proofs** (this week): `spawn-count`, `rise-baseline` (both PASS
   2026-10-23); the plugin skeleton with INI, log, co-save and the rise on a
   clone (`rise-walker`, `rise-walker-clone`, PASS 2026-10-23); the ESP with
   the Walker race, the four Walker creatures and their list
   (`tools/esp-write.py`); the creature rise (`rise-creature`, PASS 2026-10-23
   20:44) - done.
2. **Core**: 4.6 replacement, 4.4 walk, 4.5 health, 4.2 name, 4.15 loot, 4.1
   rise. Harness green for each.
3. **World**: 4.7 chapels, 4.8 fame, 4.13 extra spawns, 5 scenarios with
   OblivionCrisis, 4.9 Courier (built 2026-10-26).
4. **Feel**: 4.11 horde, 4.12 siege (outside the walls, Nadi 2026-10-26),
   4.10 headshots with OBVR, 4.16 tempo, 4.3 no skill gain.
5. Later list.
6. **Last** (Nadi, 2026-10-26): 4.14 infection.

4.17 waits for OBVR's decapitation (Nadi, 2026-10-26: "4.17 erst wenn obvr
decapitation kann") - not even the power-attack rule before it.

### 8a. Ports to other games (Nadi, 2026-11-15; planned, not started; Fallout 4 planned 2026-12-10, 8a.1)

The walkers' part of the mod (the zombies - not the Daedra of 4.22) is to
be ported to other Bethesda games some day, in this order:

1. **Fallout 4 - next.**
2. **Fallout: New Vegas**, played as **Tale of Two Wastelands** (TTW: Fallout
   3 and New Vegas in New Vegas's engine) - one port for both.
3. **Fallout 3** on its own - at the very end, maybe.

Nothing is decided about how: which plugin loader each game has (F4SE,
xNVSE), which of the process-free logic units (`*Logic.h`) carry over as they
are and which engine reads must be found again per game, and what replaces
LINK there - each to be read off the game before its port is planned, with
its cost.

#### 8a.1 Fallout 4 - what goes over (decided with Nadi 2026-12-10, the ghouls widened the same day; plan, nothing built, nothing read off Fallout 4 yet)

Nadi, 2026-12-09: "Diese oblivion mod nach fallout 4 porten statt den
zombies dann halt die feral ghouls. Keine daedra oder necromancer. Dafür
vll raider statt daedra." 2026-12-10, on the three questions asked:
"1 beides 2 beides 3 raider ersetzen daedra" - flat **and** VR, old-gen
**and** next-gen, and the raiders take the Daedra's place (4.22), not a
foe beside them.

**Decided:**

- The walkers become **the game's ghouls** - whatever Fallout 4 and its
  DLCs have as hostile ghouls, not one race alone (Nadi, 2026-12-10:
  "es müssen nicht feral ghouls sein sondern was das game halt als
  ghouls hat"): the feral ghouls in all their variants (glowing,
  charred, withered, rotting, legendary and the like, Far Harbor's and
  Nuka-World's included), to be listed off Fallout4.esm and the DLC
  masters by race and keyword, as `CategoryLogic.h` lists Oblivion's
  undead. **Which ghouls count is a setting** (Nadi, 2026-12-10: "welche
  ghouls kann man einstellen, erstmal nur die standard ones"): one switch
  per kind, as `[ReplaceCategories]` in Oblivion, in the INI and MCM; by
  default only the standard ones - the base game's ordinary feral ghouls -
  are on, the special kinds (glowing, legendary, the DLCs' ghouls) off
  until the player turns them on. The game's sane ghouls (Hancock, Daisy, the ghoul settlers)
  are people, not walkers: they stay as they are and, dead, rise like
  any other person. The Daedra (4.22, 4.22a) become
  **raiders**, with the Daedra's role: bands out of places of their own,
  marching on the towns, sieges, camp attacks. The necromancers (4.23) do
  not go over, nor anything only the Daedra have that raiders do not
  (5b's banishing and loot pile: a raider leaves a body with its gear).
- Three executables, one source: Fallout4.exe old-gen (1.10.163),
  Fallout4.exe next-gen (1.10.984 and the later 1.11 updates),
  Fallout4VR.exe (1.2.72). F4SE for the first two, F4SEVR for the third.
  One DLL per executable or one DLL that tells them apart at load -
  to be decided with the library (step 0).

**What carries over, as it is in the repository today** (counted
2026-12-09): the `src/*Logic.h` units, 16436 lines, pure functions
without engine reads, with their tests - the rise's timing, hordes,
bands, sieges, camps, dungeons, grab, noise, night, disguise, infection,
INI and LINK tables. Some name Oblivion's forms and categories and need
their Fallout counterparts. The engine side, 18793 lines in 24 `src/*.cpp`
(49 files in `src/` hold fixed Oblivion.exe addresses), is written anew:
64-bit, another engine, other offsets. `tools/esp-write.py` writes
Oblivion's record format; Fallout 4's (form version 131, LVLN instead of
LVLC, keywords) needs a writer of its own.

**Oblivion -> Fallout 4, feature by feature** (unverified until read off
Fallout4.esm and the EXE; each line is a question for step 0 or the
feature's own step):

| Oblivion | Fallout 4 | note |
|---|---|---|
| xOBSE, opcode base, co-save | F4SE / F4SEVR, its serialization interface | the co-save's records ('BAND', 'PLAC', 'PILE' ...) carry over as formats |
| fixed EXE addresses | CommonLibF4 with the Address Library (old-gen, next-gen) and the VR address library | whether one CommonLibF4 fork builds all three targets: to be checked, step 0 |
| LINK (4.18) | MCM (Mod Configuration Menu) in flat and VR; the INI as now | Nadi, 2026-12-10: MCM is there in VR too ("mcm gibts da auch") - its VR build to be named in step 0 |
| the game's zombies (4.24 Mode 1) | the game's hostile ghouls, every variant (their races and leveled lists, the DLCs' included) | Mode 1: they get the walker rules |
| spawn replacement (4.6, 4.6a) | the leveled NPC lists (LVLN): raiders, gunners, super mutants, animals as categories | `tools/esm-spawns.py` again over Fallout4.esm and the DLCs |
| the dead rise (4.1) | a dead person gets up as a ghoul | the hard part, as in Oblivion: a race swap on a corpse (the ghouls have a body, skeleton and animations of their own). A person becomes a standard ghoul (Nadi, 2026-12-10: "Standard ghoul"); a switch, default off, makes it a pick among the ghoul kinds switched on, by level as the game's lists do. Fallback: a ghoul placed at the corpse, the corpse gone. The game's own lying ghouls that get up (ambush) may give the get-up for free - to be read |
| headshots only, a lost head (4.10, 4.17) | Fallout's body parts and dismemberment (BGSBodyPartData) | probably simpler than Oblivion and in flat without OBVR - to be read |
| walk, slow aggression, nights, noise (4.4, 4.21, 4.20.2, 4.20.5) | the same, on Fallout's actor process | ghouls run by nature; they walk by default, `Walk=1` (Nadi, 2026-12-10: "ja default an") |
| infection (4.14) | a bite that ends in ghoulification, radiation as its sign | later, not a priority (Nadi, 2026-12-10); design open |
| grab (4.19, 4.25-4.31) | flat: the game's own; VR: the hands through FRIK, as OBVR in Oblivion | the VR side is the costliest single item |
| walkers by name (4.2) | the ghouls renamed "Walker", `RenameToWalker=1` default on (Nadi, 2026-12-10: "renamed die mod ghoul zu walker default an") | |
| walker blood disguise (4.20.1) | the same | |
| hordes, gates, sieges (4.11-4.12) | settlements, Diamond City, Goodneighbor, Bunker Hill, Covenant | no walled cities with gates; the "gate" is a town's entrance or a settlement's edge. The game's own settlement attacks are a second model to follow or to stay clear of |
| gate guards (4.11b) | the town's guards (Diamond City Security, the Neighborhood Watch), the settlers | |
| avoid chapels (4.7) | - | no counterpart named yet; won't port unless one is found |
| survivors' camps, refugees in dungeons (4.20.6, 4.20.7) | settlements, and refugees holding a vault, a factory or a subway station | |
| Black Horse Courier (4.9) | Diamond City Radio's news, or "Publick Occurrences" | radio wants voiced lines - text first |
| Daedra out of Oblivion gates (4.22) | raiders out of raider hideouts | below |
| Daedra Mode 2 (allies of the walkers) | - | raiders and ghouls allied makes no sense; Mode 2 does not go over, `[Raiders] Mode` 0 off / 1 at war with the ghouls |
| a band's Dremora leader two ranks above (4.22) | a raider boss (the lists' boss entries) | his fall breaks up the band, as now |
| the harness (OBVR's) | none yet | a test path for Fallout 4 is part of step 0 |

**Raiders in the Daedra's place.** Where the Daedra open gates, the
raiders have hideouts: the game's raider locations (Corvega, the
Lexington and Concord gangs and the like - to be listed off the map
markers and encounter zones, as `tools/oblivion-gates.py` did for the
gates). "Open" becomes "held": a hideout the player has not cleared
sends bands (`BandLogic.h` unchanged: a band per held place, then every
`BandEveryHours`, far bands as numbers, near ones placed), a cleared one
ends its bands as a closed gate does. Bands march on the nearest town or
settlement and raise its siege chance (4.22 step 3). The game's own
raiders stay as they are; only the plugin's raiders are bands.
`EverywhereUntilGatesOpen` has no counterpart (raiders are there from
the start) and goes.

**Step 0, the public part - read 2026-12-10** (web pages only, nothing
read off the game; Nadi: "nur analyse", then "alles in die specs"). No
page showed a commit or release date; the counts are the pages' commit
counts that day.

- **No one DLL for all three.** The forks of CommonLibF4:
  - LucaDotGit/CommonLibF4 (21 commits; CMake, vcpkg, MSVC or clang-cl,
    C++23): "Old-Gen (OG; v1.10.163.0), Next-Gen (NG; v1.10.984.0) and
    Anniversary Edition (AE; v1.11.240.0+)" from one build; no VR ("For
    more information about VR development, see alandtse's build").
  - alandtse/CommonLibF4 (784 commits; CMake, vcpkg, xmake.lua present):
    flat and VR builds, one DLL for several versions as its aim, but "NG
    support is early stages".
  - Dear-Modding-FO4/commonlibf4 (1602 commits, from libxse; xmake 3,
    C++23): one DLL for OG, NG and AE according to a pull request of
    another project (Jolley71717/F4Multiplayer #228: "COMMONLIB_RUNTIMECOUNT=3",
    the runtime chosen at load); its README names no versions and no VR.
  - G-A-R-D-E-N/CommonLibF4VR (852 commits): VR first; "Multi-targetting
    while VR speciffic fixes is hard and not worth it at this point".
  - **Derived:** two DLLs from one source - one for flat (OG, NG, AE) on an
    all-versions fork, one for VR on a VR fork - sharing every
    `*Logic.h`; the engine side split where the two libraries differ.
    Which flat fork: to be chosen by building a probe plugin on each.
- **Addresses:** the Address Library for F4SE Plugins (Nexus 47327) for
  flat, next-gen included (its exact AE files to be checked against the
  game's version); the VR Address Library (alandtse/fallout_vr_address_library,
  CSVs mapping flat to VR addresses; its Nexus page marked alpha) for VR.
- **MCM in VR:** not confirmed on the web. MCM's page (Nexus 21497) has
  no VR download; a comment there points to an unofficial "MCM_VR" zip on
  Discord, a forum thread reports the menu not showing in VR. Nadi says
  MCM is there in VR - the build Nadi uses is to be named.
- **FRIK (rollingrock/Fallout-4-VR-Body), VR only:** a public C ABI for
  other F4SE plugins (`FRIKAPI_V2_GetApi`, header `src/api/FRIKApiV2.h`,
  no linking): `setHandWorldTransform` takes over a hand's place (FRIK's
  arm solve then, released by clearing it), `setHandPose` /
  `setHandPoseCustom` the fingers, `getArmChain`, bone and tracked-hand
  transforms, `registerFrameCallback` at named points of FRIK's frame,
  `setWeaponNodeParentHand`. No call that fixes a hand to another
  object: the grab's hand is set every frame by the plugin, as with
  OBVR today (4.26). The header itself not read.
- **Not done, needs the game** (no Fallout 4 in the cloud container, no
  computer attached): the ghouls' races, kinds and lists in Fallout4.esm
  and the DLC masters; how a death is heard and a corpse raised; the
  record format for the ESP; the test path.

Sources: github.com/LucaDotGit/CommonLibF4, github.com/alandtse/CommonLibF4,
github.com/Dear-Modding-FO4/commonlibf4, github.com/G-A-R-D-E-N/CommonLibF4VR,
github.com/Jolley71717/F4Multiplayer/pull/228,
github.com/alandtse/fallout_vr_address_library,
github.com/rollingrock/Fallout-4-VR-Body (docs/frik-api-v2.md),
nexusmods.com/fallout4/mods/21497, nexusmods.com/fallout4/mods/47327,
forums.nexusmods.com/topic/13469122-fallout-4-add-ond-menu.

**Steps:**

0. Read Fallout 4: the library for all three targets, F4SE's interfaces
   (tasks, events, serialization), how a death is heard, how a corpse is
   brought back (the engine's resurrect), the leveled lists in memory,
   the ghouls' races and lists (every variant, DLCs included), the record format for the ESP. A test path in place of
   OBVR's harness. Nothing is built before this is read.
1. The ghouls: Mode 1 (the game's ghouls with the walker rules: walk,
   health, no loot, headshots) and the spawn replacement.
2. The rise (4.1) and the end by the head (4.17).
3. Hordes, towns, sieges, guards.
4. The raiders: hideouts, bands, leader, sieges.
5. Camps, refugees, news, disguise, noise, nights. The infection later still, not a priority.
6. VR: the grab through FRIK, the headshots by the hit's place.
7. MCM.

Flat and VR, old-gen and next-gen from step 0 on: each step is done when
it runs on all three (VR's own parts in 6).

**Answered by Nadi, 2026-12-10** ("1 ja default an. 2 joa kommt später,
erstmal nicht das Feature mit prio 3 jo aber mcm gibts da auch 4
walkers"): the ghouls walk by default; the infection comes later, not
a priority; MCM in VR too; the mod keeps the name **Walkers**.

Nadi, 2026-12-10, after: "Standard ghoul. Dein Vorschlag default off.
Außerdem renamed die mod ghoul zu walker default an" - a risen person is
a standard ghoul, the pick by level a switch defaulting off; the ghouls
are named "Walker" by default.

**Open, for Nadi:** what the infection does to the player (when it
comes).

## 9. Sources

- Zombie Walkers: Nexus 20485 (description and 1700 of the 2480 comments,
  read 2026-10-23), the author's blog (features, 2016 horde and spawner
  posts, 2017 resurrection and replacement posts).
- 28 Days and a Bit 4: Nexus 33037 (description and all 1373 comments, read
  2026-10-23).
- CS wiki: Leveled Creature, PlaceAtMe, Resurrect, Movement Game Settings,
  Event Handler Functions. UESP: Zombie, Respawning.
- xOBSE (llde/xOBSE) through deepwiki and GameForms.h.
- Oblivion.exe through REA/Ghidra, 2026-10-23: CalcElement 0x0046CC70,
  CalcItemForContainer 0x0046CDE0, ResurrectActor 0x00B0DEA0 / 0x00510150 /
  vtable+0x20C.
- `tools/esm-spawns.py` over Oblivion.esm: `artifacts/esm/`.


### Performance (Nadi, 2026-11-13: "baust du walkers extrem performant")

**Not built 2026-11-15 - a cap on the walkers' sounds.** OBNG's knowledge
(`../OBNG/knowledge/voice-lines.md`, 2026-11-14) answers it: the wait was
Wine's DirectSound under Proton (its mixer's lock), Linux only; under the
Walkers build with the corpses taken away it fell to 2.5 % of the samples,
and DSOAL took it to 0.0 % without changing the mean. On Windows the
buffers' making is 0.12 ms a frame; the sound update's cost is the
listener's commit (0.96 ms), which a cap on started sounds does not touch.
Walkers' own sounds are few (the get-up groan, the grab's sting); the
crowd's are the engine's. A cap would buy nothing measured.

Measured with `[Debug] StepTiming=1` (TimingLogic.h: each step of the tick
timed by the QueryPerformanceCounter, every console line by its verb) and
`tools/walkers-timing.sh` (60 walkers placed about the player, the spawn
replacement off - the same load every run; Linux, headless). Means a
frame, the most of a 10 s period in brackets:

| change | before | after |
|---|---|---|
| the high process list only each frame, all four once a second (a9607b8) | collecting 87-137 us | 8-10 us |
| actors off the list, bases by binary search, records looked up once (298539c, d046f84) | - | (load changed, see below) |
| the log file kept open, the per-walker walk lines bounded (3d73866) | walkers 50-85 us (5.6 ms), horde 30-70 us (5.8 ms), frame most 5-6.7 ms | walkers 17-21 us (0.26 ms), horde 5-8 us (0.5 ms), frame most 1.8 ms |
| the grab's lunge by the engine's SetPos/SetAngle calls, not console lines (d2070a2) | grab 104 us, console 96 us (57 MoveTo + 53 SetAngle in 10 s), tick 148 us | grab 35 us, console 10-16 us (1-2 MoveTo), tick 95 us |
| the grab's shock sound (PlaySound) and the bites' and struggle's ModAV2 by the engine's calls (9c53e2b) | console 10-16 us, PlaySound 0.9-3 ms a grab | grab 27-30 us, console 2-3 us (2-4 lines in 10 s); "shock sound 1 (... made 1)", the bites "-10", "-10", "-49" as before |

The first runs at the farm's hordes (61 walkers once, 10 the next) were
not comparable - the fixed 60 since 2026-11-13 14:0x. Spikes of 1-4 ms in
steps that do almost nothing (the dungeons' once a second) look like the
thread being preempted under Wine - not shown, not chased. Left: the horde
markers' MoveTo (they change cell - SetPos would not) ~300-400 us each a
few times a minute, the horde's AddScriptPackage, the slow aggression's
ModAV and StartCombat (a walker roused). 2026-11-14: MoveTo and ModAV by
the engine's own calls (ConsoleLogic.h, Engine.h DirectMoveTo/DirectModAV):
MoveTo 3 us a line where the console's was ~206 us, 126 to 280 us a line
for those into another cell (the move itself); ModAV 2 us (console ~80).
StartCombat (80 to 135 us a line) and AddScriptPackage (~29 us) stay
console lines - their handlers do much more than one call. Not heard in the harness: whether
the shock sound sounds - the log only says the engine made it.

#### A horde's frame with OBVR, OBNG and Walkers together (Nadi, 2026-12-14: "lass nun bessere fps/hz hinbekommen zwischen walkers und obng")

How it is measured: `tools/perf-horde.sh <name>` runs a scenario in a
harness slot (headless, the stand-in Dream Air at 90 Hz, the single pass at
4036x3376 an eye) with Nadi's Windows OBNG.ini - the routes as played - as
OBNG-test.ini, and OBVR's capture and sampler over it. Two scenarios:
`harness/perf-gate.txt` (OBNG's horde at Anvil's gate: 105 walkers placed
beside the replacement's and a siege's own, some 200, the guards fighting)
and `harness/perf-crowd.txt` (the Gold Road, replacement and sieges off, 25,
50, 100 and 200 walkers placed in steps, attacking the untouchable player).
The runs lie under `artifacts/perf-horde/<name>/`. All one run each, Linux,
RTX 4090, OBNG.dll 40845074 (0.1.0), OBVR.dll ffd8d77b.

**1. Under Proton the sound is half the frame.** The horde at the gate,
17:32 (`base-1`, 192 to 204 walkers): 1 357 frames in 100 s (13.6 a
second), median 33.9 ms, 18.2 % of the frames over 60 ms (244 ms on the
mean, 60 % of the time); 64 % of the main thread's samples wait in ntdll
under the WAV reader 0x006AABD0 and the sound update 0x006AE860 - Wine's
DirectSound, as OBNG measured on 2026-11-14 (`../OBNG/knowledge/voice-lines.md`).
With DSOAL r648 beside the slot's Oblivion.exe, 17:45 (`dsoal-1`, 208
walkers; `DSOAL=<folder>`, the files OBNG kept from 2026-11-14): 2 778
frames (27.8 a second), median 33.4 ms, 2.2 % over 60 ms (82 ms on the
mean). Not heard: the runs are headless. Not installed in any game: Nadi's
decision. With the sound off (`SOUND=0`, Oblivion.ini's bSoundEnabled=0)
the game ended without a crash report 14 s after arriving at the gate in 2
of 2 runs (`base-nosound-1`, `-2`), and ran through with Wine's exception
trace on (`diag-seh`: 25.8 frames a second) - see 7a.

**2. Without the sound's wait the frame is flat, and it is the count.**
`dsoal-1`: 29.4 ms of work a frame, the rest the wait for the headset's
beat (every third beat, 33.3 ms). Havok's collision some 20 % of the
samples, OBNG.dll (its skeleton update) 7.5 %, D3D9 4.1 %, OBVR.dll 3.0 %
(PersonGrowAt, FieldLaneOf, SegmentEntersCapsule, ShapeGapAt with the hands
at rest - told to the OBVR session), the detection's walk of the spectator
events (0x006411E0 -> 0x00640900 -> 0x0067CF50 -> 0x0067CC60) 4.2 % and a
quarter of the frames over 60 ms. By the count, `crowd-1` at 17:49 (DSOAL):

| walkers attacking | frame, mean / median | of the headset's 90 |
|---:|---|---|
| 0 | 11.1 / 11.1 ms | 90 |
| 25 | 11.2 / 11.1 ms | 90 |
| 50 | 18.4 / 22.1 ms | 45, 65 % of the frames |
| 100 | 27.0 / 22.4 ms | 45, dips to 30 |
| 190 | 48.4 / 44.7 ms | 22 |

Some 0.13 ms of work a walker up to 25, 0.2 and more past 50. In that run
332 walkers went down with no killer and got up again (the heap they are
placed in; not looked into).

**3. The game's own complex scene - `[Crowd]`, BUILT 2026-12-14, OFF by
default since the measurement below** (`CrowdLogic.h`, `Crowd.cpp`,
`tests/CrowdLogicTest.cpp`; INI only, not in LINK - an experiment that
starts off, like `[Daedra] MarchWeather`).
Oblivion has a switch for its battles: the script command SetSceneIsComplex
(0x0050E9D0) sets the byte 0x00B333B8 (`Main::bSceneIsComplex` in
tes4decomp) and the avoid boxes' byte 0x00BA7A04; the frame 0x0040D800
clears both at 0x0040DBB9 to 0x0040DBCB before the scripts run, so a script
says it every frame. 41 places of the EXE read the byte (found by their
address bytes in Steam's Oblivion.exe, sha1 42b5268a3dc9; named from
tes4decomp, each read there) and do less while it is set. The plugin says
it for the game with `ComplexScene=1`: from `ComplexFrom` (40) actors in high process - the count
the process manager writes to 0x00B3BD00+0xA8 every frame, the fallen and
the game's own people included - until a fifth fewer. Its hook is the call
at 0x0040DBD1 (to Script::ClearCachedValues 0x004F5DB0, right behind the
clears), the second place Walkers changes in the EXE; it goes in at the
first crowd, after the clears and the call have been read as 1.2.416's -
with `ComplexScene=0` nothing of the EXE is touched.

Each kind of cut has a switch. The places of a cut that is off are made to
read a byte of the plugin's that is never set (their four address bytes
rewritten, each checked against its instruction first), so they never see
a complex scene - a script's own SetSceneIsComplex included (Bruma's
battle then keeps what is switched off here). One that does not read as
1.2.416's: nothing is written and the scene is never called complex.

| `[Crowd]` | what the game leaves out in a complex scene | places | default |
|---|---|---:|---|
| `ComplexScene` | the whole of it | - | 0 |
| `Ai` | the dispositions and spectator events in an actor's detection and in "should I attack" (the two walks measured under 2), the boot weight | 7 | 1 |
| `Combat` | the movement restrictions' checks when a fighter stops, stands off or dodges | 3 | 1 |
| `Sounds` | steps, hits, equip and collision sounds from half as far, ambient sounds from a quarter, a creature's death sound only near, 7 of 8 combat shouts | 9 | 1 |
| `Animation` | the blend into a new animation group | 1 | 1 |
| `Faces` | faces' expressions and speech beyond a quarter of their distance | 1 | 1 |
| `Shadows` | every actor's shadow (the shadow pass off, its maps released) | 1 | 1 |
| `Distances` | the player's fade distances (the three "Complex" settings instead) | 1 | 1 |
| `Water` | the water's reflection of the world | 1 | 1 |
| `Effects` | blood where neither side is the player, spell hit effects, a casting art's light | 4 | 1 |
| `FarActors` | the update of the low and middle low process lists | 2 | 1 |
| `Avoidance` | the avoid boxes (the hook writes 0x00BA7A04 as the command does): fighters do not step around each other. Not measured: both runs with it alone ended early (below) | - | 0 |
| (no switch) | the fallen kept in the world: with the byte set the game takes dead actors out every 2.5 s from 3 dead among 25 actors (DisableExcessDeadActors 0x00677500) | 1 | never |
| (no switch) | the frame's third physics step (bhkWorld::SetDeltaTime at 0x0040D8B9): with two at most the world runs slow under 30 frames a second, where a horde's frame is (derived from `../OBNG/knowledge/frame-clock.md`; the OBNG session's point) | 1 | never |
| (no switch, was `Physics` until the measurement) | a character controller's several steps (one instead, Actor::Update at 0x00605734), the projectiles' full simulation, the spells' tracking limit: with it the horde stands in one heap - 112 ms a frame at 200 walkers | 7 | never |

The fallen are why the switches exist: the game's whole switch, tried first
(the byte set and every place reading it), took the walkers that were down
out of the world before they got up - 92 placed walkers were 65 ten seconds
later (`crowd-cx-keep`, `crowd-cx-full`). The OBNG session checked the 39
places against every address its sources name: none is covered by a hook of
OBNG's (the nearest: its probe's entry detour at 0x004073D0 ends a byte
before the shadows' instruction, CellEvictionSpread's call patch at
0x0040D8D8 ends a byte before the distances').

Seen in the game, light slot runs beside other load (function only):
`harness/crowd-complex.txt` 18:17 and 18:30 PASS - 60 walkers placed, the hook in
("it went to 004F5DB0, the engine's own"), 21 places written (22 since the step count has its place), complex in
every frame; again at 20:07 with the defaults of after the measurement and
`ComplexScene=1` (ten cuts made, 9 places written, 61 to 64 walkers on the
lists); 35 walkers went down and 32 were up again by the end, 58 to 60
on the lists throughout. `harness/gate-guards-21.txt` 18:20 PASS with the
scene complex - Anvil's guards came out and fought (52 sent, 174 walkers
killed by someone).

**4. What the cuts gain, MEASURED 2026-12-14 18:53 to 20:05: next to
nothing; one of them costs.** 17 exclusive runs of `harness/perf-crowd.txt`
on the quiet machine (no other game, load under 1.5), 15 of them to the
end, DSOAL, Walkers at 4810a53 with `ComplexFrom=1`, one run a row unless
more are named; frame
means in ms between the `-on` and `-end` marks, the frame being a whole
number of the headset's 11.1 ms beats. "Deaths" are the Death lines of the
whole run - the spot is not empty: 24 to 30 actors stand there before a
walker is placed, and some of them fight the walkers with frost spells.

| run (`artifacts/perf-horde/q-*`) | cuts | 50 | 100 | 200 walkers | deaths |
|---|---|---:|---:|---:|---:|
| `off-1`, `-2`, `-3` | none (`ComplexScene=0`) | 22.1 / 22.2 / 22.3 | 23.3 / 27.4 / 41.5 | 33.8 / 43.8 / 58.1 | 62 / 69 / 141 |
| `ai-1` | Ai | 21.6 | 22.3 | 33.6 | 20 |
| `combat-1` | Combat | 17.2 | 29.8 | 35.9 | 50 |
| `physics-1` | Physics | 18.4 | 37.5 | 112.0 | 223 |
| `default-1`, `-2` | Ai, Combat, Physics, Avoidance (the first defaults) | 22.3 / 17.8 | 45.3 / 34.4 | 90.1 / 64.4 | 291 / 273 |
| `sounds-1` | those and Sounds | 22.2 | 28.6 | 71.2 | 214 |
| `shadows-1` | those and Shadows | 19.9 | 28.3 | 95.2 | 234 |
| `all-1` | every switch | 12.0 | 22.4 | 51.6 | 185 |
| `visible-1` | Ai and the eight seen and heard | 12.0 | 22.3 | 35.0 | 18 |
| `ai-shadows-1` | Ai, Shadows | 15.6 | 25.9 | 39.6 | 199 |
| `ai-dist-1` | Ai, Distances | 22.3 | 36.5 | 45.3 | 97 |
| `ai-rest-1` | Ai, Sounds, Animation, Faces, Water, Effects, FarActors | 16.0 | 22.3 | 33.7 | 16 |

What it says (M the numbers, D the reading):
- **Physics costs.** Every run with it is the slowest of its count at 200
  (51.6 to 112 ms against 33.6 to 58.1 without). In `physics-1` against
  `combat-1` the main thread's samples of the 200-walker phase put +41 ms a
  frame into 0x007D5F80 - the linear Remove of a light's geometry list under
  ShadowSceneNode::RemoveLightsFromGeom 0x007C5750
  (`../OBNG/knowledge/shadow-light-list-remove.md`: quadratic in the
  geometries one light reaches) - and +19 ms into capsule against capsule
  contacts and Havok's solver (0x008D0290, 0x008FA180, 0x00921A40,
  0x0094FEF0): the walkers stand in one heap (D; their spacing was not
  read). The cut has no switch any more and is never made.
- **No other cut moves a 100- or 200-walker frame beyond the spread**, and
  the spread with the feature off is wide (33.8 to 58.1 ms at 200). It
  follows the spot's own fight, not the cuts: in `off-3` against `off-1`
  the same Remove is +12.6 ms a frame (0.02 ms in `off-1`, 3.97 in `off-2`,
  0.00 in `ai-1`, `visible-1` and `all-1`), with 141 deaths against 62 - a
  spell's light among the walkers (D: the Effects cut, which leaves out a
  casting art's light, has it at 0.00 even in the heap of `all-1`).
- **The seen and heard cuts together save about a millisecond of the scene
  pass** (4.2 to 4.3 ms against 5.2 to 6.1 at 50 walkers), spread over
  drawing (Do_RenderShape 0x007693E0, the shader constants, GetRenderPasses
  0x008637D0). It shows only where the frame stands at the edge of a beat:
  50 walkers hold 90 frames a second in `all-1` and `visible-1` (12.0 ms)
  and not without (22 ms, three of three off runs); Shadows alone and the
  rest without Shadows and Distances each get part of the way (15.6, 16.0),
  Distances alone nothing.
- Not measured: Avoidance alone. `avoid-1` ended without a crash report
  42 s in (the silent end of 7a, now with the sound on), `avoid-2` crashed
  when the last 100 walkers were placed - a call through null behind
  0x0077AD1C (`mov eax,[esi]; mov edx,[eax+4]; mov ecx,esi; call edx`, the
  return address 0x0077AD25 on top of the stack): the renderer preparing a
  drawn body part's texture whose pointer was no object (0x1604F86F, odd).
  The OBNG session read it (`../OBNG/knowledge/complex-scene-switch.md`):
  nothing is patched there, and the game's own way makes the same call; the
  texture sat in a skinned shape's Lighting30ShaderProperty. Who put it
  there is not known. Walkers writes no texture and no shader property and
  has no thread of its own; the last thing it did before the crash was a
  rise - the person-looking walker FF001244 (base 2B000945) placed on the
  corpse FF000F8D of the spot's camp and killed there (Swap lines), 100
  walkers placed right after. The OBNG session's first suspect, unverified:
  an NPC's body textures come through 0x0052D2C0, which Blockhead hooks and
  which OBNG's `[Route] BodyTexturePremake=1` also calls on the loader's
  thread - and a walker killed the moment its model stands is a timing
  OBNG never flew. If it comes again: the same scenario with
  BodyTexturePremake=0 (then BodyTexturePreload=0) in OBNG-test.ini, and
  OBNG.log's last lines to OBNG. Neither end is tied to the avoid boxes by
  anything shown; the first defaults had them off in five runs that ended.
- Not measured either: the gate with the feature on (`g-off-1`, the feature
  off, 2 194 frames in 100 s against `dsoal-1`'s 2 494 between the same
  marks with the deployed build of 2026-12-08; the difference is +3 ms of
  the fallen's contacts and the solver, 170 deaths against 141, none of it
  in Walkers' module - D: the battle's spread, one run each).

So `[Crowd]` starts off: for a millisecond at one count it takes the
actors' shadows, half the sounds' reach and the fade distances. **The
levers this measurement points at instead** (none built): the lights'
geometry list in OBNG (designed there on 2026-10-27, costed small, up to
12.6 ms a frame here whenever spells fly in a horde); the fallen's contacts
with each other (Havok's capsule pairs and solver grow with the bodies
lying in a heap); and the count of walkers alive at once (section 2's
table). Sharper measuring needs a spot with nobody else on it.

**5. The most walkers around the player - `[Walkers] MostAtOnce=100`, BUILT
2026-12-18, ON by default** (Nadi, 2026-12-18: "bau die obergrenze default
erstmal 100"; `CapLogic.h`, `Cap.cpp`, `tests/CapLogicTest.cpp`; LINK
"Most walkers around you", 0 to 250, LINK version 55; 0: no limit).

- Counted, every tenth of a second: the living, enabled walkers on the high
  process list - the ones the game simulates in full around the player.
- Above the cap the farthest are taken out of the world (the console's
  Disable, at most three a look) and remembered; with room again one comes
  back (Enable) where it stood, at most one every half second, the farthest
  first, and the next only once the last is seen on the high list or three
  seconds have passed.
- Only walkers made in the game are taken out (reference IDs FF......: the
  risen, the leveled lists' spawns, placed ones) that have no owner: not
  the rise's walker in a swap, one getting up, a camp's attackers, a held
  dungeon's walkers, a war band's members, one holding somebody. The
  sieges', camps' and dungeons' pools are the ESP's references and are
  never touched - their owners enable and count their own. All of them
  count against the cap, so the free ones give way to them.
- While the cap is full nobody new rises: the waiting list's clocks stand.
- The remembered ones go to the co-save ('WCAP', up to 512; a full list
  forgets its oldest) and are read back at a load.

RUN IN THE GAME 2026-12-18 13:17 (`harness/cap-crowd.txt`, light slot,
MostAtOnce=30, 60 walkers placed): the 30 farthest out within about a
second, 30 around the player held for 25 s; after a killall all 30 back
within about 20 s, never more than 30 around him; no crash. 60 of 60 unit
tests.

MEASURED 2026-12-18 14:55 and 14:59 (`perf-crowd`, exclusive slot runs,
DSOAL, 90 Hz, DLL 2f6f7edb; `cap-0-1` with MostAtOnce=0, `cap-100-1` with
100), frame mean ms at 50 / 100 / 200 placed: 22.2 / 44.4 / 99.3 without,
22.4 / 23.5 / 44.5 with. **This does not show the cap: it never took
anybody out in `cap-100-1`** (no "Cap:" line but the setting's). The
scenario's walkers fall in the heap before the player (the stand-in hands
cut heads: 40 "head is cut off" lines), so no more than 76 living ones were
in high process with 200 placed. The two runs differ by run spread and by
the bodies lying at the end: 176 ended walkers without, 104 with. What the
reading then - the frame goes with the bodies lying in the heap - was
refuted the same day (6 below). The cap's own gain is still unmeasured.

**6. The most bodies lying - `[Corpses] MostLying=0`, BUILT 2026-12-18, OFF
by default since the measurement below (it was 30 for an hour; Nadi on the
recommendation to turn it off: "go"; LINK version 57)** (Nadi, 2026-12-18, asked whether ended walkers should vanish
in sight in a big crowd, from 30 bodies: "ja 30"; `CorpseLogic.h`
PickCorpsesOver and LyingAges, Rise.cpp StepCorpses; LINK "Most walker
bodies around you", 0 to 200, LINK version 56; 0: no limit). With more
ended walkers lying in the player's space, the ones lying longest are
taken out of the world (Disable), in his sight too, five a second at most.
Counted are all that lie ended; taken are only references made in the
game that do not carry a fallen's things. A body goes only after lying 10
s: **bug found and fixed the same day** - a walker that will get up again
lies "ended" for its first looks, until the death's handling has put it on
the waiting list, and the first build took ten of sixty just killed
(`cap-crowd`, 15:10).

RUN IN THE GAME 2026-12-18 (`harness/cap-crowd.txt`, light slot,
MostLying=10): with `DieOnlyBeheaded=0` 60 killed, from 10 s on taken five
a second down to 10 or fewer (15:17, PASS); with walkers that get up none
taken, all 60 up again (15:20, PASS). One run between ended silently
before a walker was placed (15:19; OBVR's log: 300 MB of address space
free at the first frame - the known silent end near 4 GB, a guess, not
shown).

MEASURED 2026-12-18 15:23 and 15:27 (`perf-crowd`, exclusive, DSOAL, 90
Hz, MostAtOnce=100 in both; `lying-0-1` and `lying-30-1`), frame mean ms
at 50 / 100 / 200 placed: 22.8 / 36.1 / 49.0 without the limit (143 bodies
lying at the end), 22.3 / 38.9 / 50.4 with it (30 lying, 84 taken out).
**No gain: 113 bodies fewer did not move the frame.** That refutes the
reading above that the frame goes with the bodies lying. The cap took
walkers out in both runs (60 and 32 times). Across the day's four runs the
200 phase read 99.3 (no cap) and 44.5, 49.0, 50.4 (cap 100): one run
without the cap against three with it, and the runs of 2026-12-14 without
it read 34 to 112 - too wide a spread to credit the cap with the
difference. Neither limit has a measured gain yet.

MEASURED AGAIN 2026-12-18 15:47 to 16:20 (`perf-crowd`, exclusive, DSOAL,
90 Hz, DLL 9c597dcc, MostLying=0; `m3-cap0-1..7` and `m3-cap100-1..3`),
frame mean ms at 50 / 100 / 200 placed:

| run | 50 | 100 | 200 |
|---|---:|---:|---:|
| no cap, `m3-cap0-4` | 22.3 | 27.6 | 39.5 |
| no cap, `m3-cap0-5` | 22.3 | 32.9 | 49.6 |
| no cap, `m3-cap0-6` | 24.4 | 31.1 | 44.4 |
| cap 100, `m3-cap100-1` | 22.6 | 33.7 | 35.6 |
| cap 100, `m3-cap100-2` | 22.3 | 25.8 | 39.6 |

At 200 placed the cap's runs average 37.6 ms against 44.5 without it, and
the ranges touch (39.6 and 39.5): a gain of some 7 ms at most, not secured
by two runs against three. The scenario caps itself besides - its walkers
fall to the stand-in hands, so few more than 100 live at once without the
cap either.

**Five of ten runs did not finish, none by the cap as far as read:** four
of the seven without it (`m3-cap0-1`, `-2`, `-3`, `-7`) ended silently
right after "ready", before a walker was placed, with no exit report; one
with it (`m3-cap100-3`) crashed in the 200 phase, an access violation in
kernel32.dll+FCF5 with 147 MB of address space left. Every run began with
about 270 MB of address space free and a largest free block of 15 MB
(OBVR's memory line) - the game near its 4 GB limit since JALOD went into
the Linux game on 2026-12-17, which the slot mirrors. That four of the
five were runs without the cap is not explained: with MostAtOnce=0 and
nobody remembered the cap's step returns before it looks at anything, and
three later runs with 0 passed. Measuring hordes on this machine needs the
address space back first (a slot without JALOD).
**Corrected the same evening:** the address space as the cause is not
established. The OBNG session read the game's memory map every 10 s through
a whole `perf-crowd` run: 1150 to 1400 MB free throughout, the largest
block 864 MB at 0x80000000, and only 161 MB free below 2 GB at the end -
so OBVR's memory line is roughly "free below 2 GB" (their derivation).
Whether the game can allocate above 2 GB is open (OBNG builds a probe);
until then the five lost runs have no known cause. The probe (OBNG,
measured the same evening): VirtualAlloc reserved one block of 992 MB at
0x80000000 while VirtualQuery called 153 MB free - the game can allocate
above 2 GB under Wine, OBVR's line understates the room by about 1 GB. And
OBVR measured the first-frame line without JALOD at 292 MB against 296
with it. Neither the address space nor JALOD is shown to end the runs; the
logs of the silent ends stop without a line of their own (proton.log:
"Primary child shut down"). OBVR's runner has `--no-jalod` since 235e2fe7.
**Cause of the four silent ends found by the OBNG session (measured,
2026-12-18, a signal trace in the game):** the run's own runner kills the
game - SIGTERM from `hand-script-run.py`, whose script loop takes one
failed look for the game in the process list as "the game ended" and
closes the living game in its cleanup, about 36 s after the start, during
the load after "ready". Not the address space, not JALOD, not the cap, not
a crash. A fix is in OBVR's working tree (uncommitted then); until it is
in, a run that ends right after "ready" without a report is this and is
flown again. The one access violation at kernel32.dll+FCF5 in the 200
phase (`m3-cap100-3`) is a separate thing and open.

MEASURED A THIRD TIME 2026-12-18 18:43 to 19:12, the runner fixed (OBVR
ebce1416), six of six runs finished (`n3-cap0-1..3`, `n3-cap100-1..3`,
alternating, same settings and DLL), frame mean ms at 50 / 100 / 200:

| run | 50 | 100 | 200 |
|---|---:|---:|---:|
| no cap 1 | 22.3 | 33.4 | 39.6 |
| no cap 2 | 22.3 | 38.5 | 69.8 |
| no cap 3 | 22.3 | 23.7 | 49.4 |
| cap 100, 1 | 22.3 | 22.4 | 31.9 |
| cap 100, 2 | 22.3 | 36.8 | 39.7 |
| cap 100, 3 | 22.5 | 31.3 | 40.3 |

With the afternoon's five: at 200 placed the six runs without the cap read
39.5 to 69.8 ms (mean 48.7), the five with it 31.9 to 40.3 (mean 37.4).
**The cap holds a horde of 200 at about 37 ms where it otherwise averages
49 and reaches 70: some 11 ms a frame, and the bad runs go.** The best run
without it equals the worst with it, so in a good case it gains nothing.
At 50 and 100 placed it does nothing, as it must. The cap took 60 walkers
out in each of its runs.

RUN IN THE GAME 2026-12-18 20:0x (`harness/cap-save-load.txt`, light slot,
MostAtOnce=30, 60 placed): 30 waiting written at the save, 30 read at the
load, and all 30 back after a killall; PASS.

**Out of the player's sight first, BUILT 2026-12-18** (Nadi on the
proposal: "go 1"): a walker is taken out and brought back where the player
does not look - more than 80 degrees off the camera's forward, flat on the
ground (the scene graph's camera, 0x00B333CC +0xDC, its world rotation's
first column; the body's heading only when no camera can be read). Taken
out: the ones out of sight first, of them the farthest; only when none
stands out of sight one in sight, the farthest (the frame comes first).
Brought back: only ones out of sight, the farthest; when the cap has had
room for 15 s with only ones in sight to bring, those come too at the
usual pace, until the cap is full again. No switch of its own.

**Bug of the first build, found by asking and fixed the same evening:** it
took the view as the body's heading (100 degrees off it), as the grab's
PlayerSeesGrab does. The OBVR session read in its code that a head's yaw
never turns the body - standing, the eyes can be 180 degrees off the
heading - so that was no test of sight in VR. (The grab's PlayerSeesGrab
rested on the same reading; fixed the same evening, 7a.)

RUN IN THE GAME 2026-12-18 (light slots, MostAtOnce=30): `cap-sight.txt`,
thirty placed before him and thirty behind - the view read from the
camera, forward 17 degrees with the body's heading 17; all 30 taken out
and all 30 brought back out of sight, PASS. `cap-sight-head.txt`, the same
with the head turned to look behind the standing body - the camera's
forward -163 degrees, the body's heading 17; again all 30 out and back out
of sight, PASS (that these were the thirty before the body is derived from
the forward read, their IDs were not told apart). `cap-crowd.txt`, all
sixty before him (first build) - 30 taken out in sight at once, and after
the 15 s all 30 back in sight, PASS.

Not checked: the look in
the headset - a walker taken out
or brought back in view appears and vanishes at the far edge of the crowd,
nothing hides it; a siege with `WalkersAtGate` above the cap (the siege's
own count wins, the cap only takes free walkers out).

## 8b Clearer names for the INI and LINK (Nadi, 2026-11-15: "ein humanize run auf alle ini + LINK settings um texte und schlüssel zu humanizen"; 2026-11-16 "go 8"; built 2026-11-16)

Decided (the recommendation Nadi took): new names where the old ones were
the code's words (Units, Radius, Jitter, Stale, Count), and the old names
still read - an INI of an older version keeps every value. `IniNames.h`
holds the table; `Plugin.cpp` reads every setting through `IniInt`,
`IniString` and `IniFloat`, which take the new name and, where only the old
one stands, the old one. The section `[Zombies]` is `[Walkers]` now; each of
its keys is looked for under `[Zombies]` too. IniNamesTest.

LINK's variable names (`ini_...`) stay: no player sees them, and a new name
would only cost LINK's saved values. LINK's titles of the technical
settings say what they do now (17, e.g. "Join radius" is "Hordes: lone
walkers join within", "Your loaded grid" is "Your uGridsToLoad"), and every
"(units)" says "(units; 70 are about 1 m)".

The forty renamed keys:

| was | is |
|---|---|
| `[Zombies] Walk` | `[Walkers] WalkOnly` |
| `[Zombies] SpeedRandomPercent` | `[Walkers] PaceSpreadPercent` |
| `[Zombies] FamePerKills` | `[Walkers] KillsPerFamePoint` |
| `[Zombies] RenameVanilla` | `[Walkers] RenameEveryZombie` |
| `[Zombies] RiseAgainJitterSeconds` | `[Walkers] RiseAgainRandomSeconds` |
| `[Zombies] OthersEndPercent` | `[Walkers] OthersKillsEndPercent` |
| `[Zombies] SlowAggressionUnits` | `[Walkers] SlowAggressionDistance` |
| `[Rise] JitterSeconds` | `[Rise] RandomExtraSeconds` |
| `[Rise] OnlyGeneric` | `[Rise] OnlyNamelessPeople` |
| `[Rise] ZombieRace` | `[Rise] WalkerRace` |
| `[Rise] SoundAtGetUpPercent` | `[Rise] GroanChancePercent` |
| `[Horde] JoinRadius` | `[Horde] JoinDistance` |
| `[Horde] LeadUnits` | `[Horde] LeadDistance` |
| `[Horde] StaleSeconds` | `[Horde] NewHeadingAfterSeconds` |
| `[Horde] GroupMost` | `[Horde] WalkersPerLeader` |
| `[Horde] CityRange` | `[Horde] CityDistance` |
| `[Horde] GateHoldUnits` | `[Horde] HoldBeforeGateDistance` |
| `[Horde] GateHordesMost` | `[Horde] HordesPerGateMost` |
| `[Horde] GateNearUnits` | `[Horde] HoldOnlyWithinDistance` |
| `[Guards] ZombiesPerGuard` | `[Guards] WalkersPerGuard` |
| `[Guards] Radius` | `[Guards] GateDistance` |
| `[Guards] ClearSeconds` | `[Guards] GoInAfterSeconds` |
| `[Grab] StruggleCrowdStep` | `[Grab] HarderPerWalkerPercent` |
| `[Grab] StruggleCrowdMost` | `[Grab] CrowdMost` |
| `[Grab] StruggleCrowdRadius` | `[Grab] CrowdDistance` |
| `[Grab] StruggleGapSeconds` | `[Grab] SecondsBetweenPresses` |
| `[Grab] BiteResetSeconds` | `[Grab] BitesForgottenAfterSeconds` |
| `[Corpses] CorpseUnits` | `[Corpses] TakeAwayBeyond` |
| `[Corpses] CorpseLootUnits` | `[Corpses] TakeAwayWithThingsBeyond` |
| `[Night] RampHours` | `[Night] TwilightHours` |
| `[Night] HordeLeadPercent` | `[Night] HordeRoamPercent` |
| `[Noise] Radius` | `[Noise] HeardWithin` |
| `[Safeguard] Radius` | `[Safeguard] NoWalkerWithin` |
| `[Survivors] CampSpacingUnits` | `[Survivors] CampDistanceApart` |
| `[Survivors] LeashUnits` | `[Survivors] LeadStraysHomeBeyond` |
| `[Survivors] EscortBehindUnits` | `[Survivors] EscortLeftBehindDistance` |
| `[Dungeons] SpacingUnits` | `[Dungeons] DistanceApart` |
| `[Replace] MinCount` | `[Replace] WalkersPerSpawnMin` |
| `[Replace] MaxCount` | `[Replace] WalkersPerSpawnMax` |
| `[Replace] ExtraPercent` | `[Replace] ExtraSpawnPercent` |

Not renamed: keys that read plainly already (Enabled, AfterSeconds,
HealthPercent, ...), the advanced rise switches (AsCreature, DropSeconds,
LieSeconds, MatchCorpse, SettleSeconds, KeepCorpseApart, CloneBase,
LookAfterSeconds - proof and tuning switches), and the test switches. The
harness wrappers write the new names (camp-harness.sh, dungeon-walkers.sh,
night-harness.sh); the scenarios' comments keep the names of their day.

## 8c Harness runs owed (Nadi, 2026-11-16: "walkers darf erstmal keine harness runs machen. notiere dir in specs immer was noch einen harness run braucht")

The walkers make no harness runs until Nadi allows them again. Everything
built since that is not seen in the game stands here, with its scenario;
a run that passes moves its line into the section it proves. Keep this list
whole: every change that needs the game adds its line the day it is built.

| built | what is not seen in the game | scenario (wrapper) |
|---|---|---|
| 2026-11-16 | Boss guard: MO2's VFS (the plugin files read through it - Windows only, no MO2 on Linux); the clean copies (seen 2026-11-17, below) in the headset's long play - a boss spawned in the second between MOO's rewrite and the guard's next look can still be a walker | a play session with MOO under MO2 |
| 2026-11-16 | 6: the gate rumor said in dialogue, the compass pointing at the rewritten target, the Daedra broadsheet on a sheet | a look in the game |
| 2026-11-16 | 9: the red sky beside a weather mod (All Natural) | a look with the weather mod |


Seen 2026-11-17 (Linux, headless, without SteamVR - OBVR's stand-in runtime,
the Dream Air's 4036x3376 at 72 Hz; the scenarios' runs under
`artifacts/hand-script/`), so out of the table above:

| what | run |
|---|---|
| The gates looked at every 5 s; `OnlyFromOblivionGates` read; a band of 7 Daedra placed with its leader | `daedra-harness.sh band 1` PASS |
| Bands across a save and a load ('BAND'): 9 written, the same 9 read back, the leader found | `daedra-harness.sh save 1` PASS |
| Mode 2's fallen as fuel: a fallen bandit waits to rise | `daedra-harness.sh fuel 2` PASS |
| Mode 3: walkers and Daedra side by side, neither dead | `daedra-harness.sh fight 3` PASS (whom they target still owed above) |
| LINK's page with 231 variables, shown, left, written back | `tools/link-page.sh` PASS |
| 9: the red sky over a Daedra siege - 000836D5 set at the gate, let go once over (00038EEC after) | `daedra-harness.sh siege 1` PASS |
| 5/6 and 9 across a save: 4 standing Daedra written ('PLAC'), taken out after the load, the siege places its own again, the sky red again and let go at the end | `daedra-harness.sh siegesave 1` PASS (new `daedra-siegesave.txt`) |
| 10: the Legion comes out against a Daedra band within LegionDistance, 7 guards, sent at the band | `daedra-harness.sh legion 2` PASS - the wrapper now sets SharePercent=100: the first run rolled a walker band (Mode 2, 50 %), which the Legion rightly ignored |
| 7: the disguise across a save: out of the factions after the load, the full set fools again (ranks 0 0); too close (200) it ends and the Dremora fights | `daedra-harness.sh daedricblow 1` (the blow itself FAILED, above) |
| 5c: a camp's Daedra attack beaten - "the Daedra are beaten" (+1 fame, 150 gold, a thing of theirs) | `CAMP_SCENARIO=daedra tools/camp-harness.sh` PASS |
| A held place's outpost: its Daedra and boss placed, counted off, the place cleared and taken | `tools/dungeon-walkers.sh outpost` PASS |
| 7: the Daedric disguise across a save and ended by a sword blow: out of the factions after the load, fooled again (0 0), saved fooled; then the longsword swung round the player hits the one Dremora (Dremora0ChurlMelee1, 80 units) - four "Hit: FF000F9C hit by 00000014", "You struck one of them", out of the factions (-1 -1), the Dremora fights | `daedra-harness.sh daedricblow 1` PASS (the run's FAIL was the harness's own "met" check, which read a line OBVR does not write; dropped) |
| 7: a spell ends the Daedric disguise - xOBSE's OnHit fires for a spell's hit: StandardFireDamageTouch1Novice (0004C91E) cast from OBVR's left hand on the one Dremora 60 units ahead - "Magic hit: effect FIDG" and "Hit: FF000FA6 hit by 00000014" in the same frame, "You struck one of them", out of the factions, he fights once let go. Six target bolts (35-300 units) before touched no one: the harness cannot aim a bolt, the touch spell needs no aim | `daedra-harness.sh daedricspell 1` PASS |
| 7 in Mode 3: the walkers fooled by the Daedric set. First run: fooled (ranks 0 0), the player bitten and hit 29 times - the faction alone does not hold a walker back. Built (DisguiseLogic.h WalkersFooled, Rise.cpp WalkersFooledNow): in the set with the walkers the Daedra's allies they are held as in their own disguise - records' aggression 0, none turns on him, no grab, the fighting ones told StopCombat when the set goes on. Then: none hit or bit him in 40 s with three walkers; the helmet off, two hits (the control) | `daedra-harness.sh daedricwalkers 3` PASS (new `daedra-daedricwalkers.txt`) |
| 7 in Mode 3, decided (Nadi, 2026-11-17: "in mode 3 greifen auch walker mich nicht an wg der vollen daedra rüstung. aber sie greifen alles andere an. und mich auch wenn ich auffliege"): the first build held the walker records' aggression at 0 while fooled, so they attacked no one - wrong. Now the player only: none turns on him, none grabs him, a walker fighting him is told StopCombat (Actor::GetCombatTarget, vtable +0x338, read twice a second; DisguiseLogic.h WalkerDropsPlayer); the records keep their aggression, the others are fought as ever; found out, the set no longer holds them. And a blow on a walker in Mode 3 gives him away as one on a Daedra does (Nadi, 2026-11-17: "ja!"; DaedricDisguiseLogic.h DaedricStruck) | `daedra-harness.sh daedricwalkers 3` PASS (a walker struck by a touch spell gives him away; then 4 attacks on him) and `daedricguard 3` PASS (fooled beside a guard: none on him, 4 hits among walkers and guard) - 2026-11-17; on the way: the rouse was blocked for every walker while fooled (the walkers' own disguise's rule), now only the player is left out |
| Idea 1: a band breaks up when its leader falls - the leader killed by the test switch `[Daedra] TestKillLeaderSeconds` (INI only, BandLogic.h): "band 0's leader FF000FB0 is dead - 8 of them break up". **Found on the way and fixed:** the leader was placed through the Dremora rank list (LL0Dremora2Kynval100NOSUMMON), which MOO's dynamic lists rewrite in the game - placed by console it gave MOODremora0ChurlMelee4 (2316C9CA) - a Dremora of MOO's, but a Churl for a Kynval leader - and the plain list two clannfear runts; and the leader's look took any new actor near the marker, so in the first run three new actors were taken for him (10 broke up for a band of 7 and one leader; the dead in the roster afterwards were MOO's rabbits, MOORabbit02/04/06), in another a Caitiff of MOO's (MOODremora1CaitiffMelee2) for a Kynval (corrected 2026-11-18: the first note said "MOO's creatures"; the band's men through the ESP list A94 come as MOO's Dremora variants, which is fine). Now the leader and an outpost's boss are placed as one of the rank list's own actors in the file (DaedraLists.h kRankListActors, tools/daedra-lists.py; KindLogic.h LeaderActor, OutpostBossActor), and only a new actor of that base is taken for the leader | `daedra-harness.sh leader 1` PASS twice (new `daedra-leader.txt`; the leader 00000FD3, Dremora2KynvalMeleeNOSUMMON); `dungeon-walkers.sh outpost` PASS (the boss 00000FD6, a Kynreeve) - 2026-11-17 |
| Step 3: far bands reach their city and its siege chance rises - gate 2 held open (TestGateOpen), BandEveryHours=1, the game moved a day on every 8 s: 8 bands "reached its city from gate 2 ... Bravil", and with ChancePerDayPercent=0 and BandSiegePercent=50 "Bravil besieged - 13 Daedra (game day 403.55)" by their pressure alone | `daedra-harness.sh march 1` PASS (new `daedra-march.txt`, no test switch needed: GameDaysPassed set by console) |
| 6: `AfterMainQuest=0` - no save after the main quest, so MQ16 completed by console (`CompleteQuest MQ16`, the flag only): "Daedra: the main quest is done - the Daedra stop", Mode 1's replacement off ("entries back to their own"); LL0Goblin100 gave scamps before, goblins (0001FCB1) after | `daedra-harness.sh mainquest 1` PASS (new `daedra-mainquest.txt`) |
| Mode 3, whom they fight: a walker, a Churl (00000FCC) and a guard, `[Debug] CombatTrace=1` (new, CombatTraceLogic.h: each actor's combat target as it changes, four times a second). **First run FAILED:** the walker's time near the Churl ran out, the rouse set its Aggression to 100, and the engine had it fight the Churl - the faction alone does not hold a roused walker back. Built (DisguiseLogic.h WalkerMayRouseAt, WalkerDropsAlly; Rise.cpp): allied, a Daedra near never rouses a walker, and a walker fighting a Daedra is told StopCombat. Then twice: both fight the guard, never each other; the control (Mode 2): they fight each other | `daedra-harness.sh sidebyside 3` PASS twice, `sidebyside 2` PASS (new `daedra-sidebyside.txt`) |
| 6 across a save: "Close the gate" begun, saved and loaded - "the gate quest (gate 2) written", "read - gate 2", then done (stage 20) when the gate reads shut | `daedra-harness.sh gatesave 1` PASS (new `daedra-gatesave.txt`) |
| 5c across a save: a camp's Daedra attack saved while they fight - "the camps read - 1 attacked (1 by Daedra)" (the read's log names the Daedra now), the camp asks for 3 Daedra again before the test switch's next attack, then "the Daedra are beaten" | `CAMP_SCENARIO=daedrasave tools/camp-harness.sh` (new `camp-daedrasave.txt`; checked by its log) |
| 5c: a held place besieged by Daedra and defended - "The refugees of Toadstool Hollow are safe - the Daedra are beaten" | `dungeon-walkers.sh daedrasiege` PASS (new `dungeon-daedrasiege.txt`) |
| 10: the Legion beside walkers at one gate - "Anvil Main Gate for 30 walkers' worth near, 6 Daedra", guards sent | `daedra-harness.sh legionmixed 2` PASS (new `daedra-legionmixed.txt`) |
| The renamed INI keys on an old INI: the Linux game's live INI still has [Zombies] and MinCount/MaxCount - set to HealthPercent=37, MinCount=2, MaxCount=3: "health 29 (37% of 80)", the slots' counts 2 and 3 | `tools/oldini-harness.sh` PASS (new) |
| 4.20.7a B: new places rolled near the player - moved to cow Tamriel 20 -15, LeaveAfterDays=1, one place at a time: six given up, each new roll Veyond Cave (49586 units), the only one of the pool within 60000 | `tools/dungeon-sitesnear.sh` PASS (new `dungeon-sitesnear.txt`) |
| 5b counted: the banish log names the kinds left on the body after RemoveAllItems - a Dremora's 3-4 kinds, 1-2 into the bag, 2 left; the siege run as before | `daedra-harness.sh siege 1` PASS |
| 7, decided (Nadi, 2026-11-18: "keine ahnung mach laufzeit"): the Daedric pieces read at run time - every worn armor in the player's inventory changes whose male model lies in a folder named Daedric... (DaedricDisguiseLogic.h DaedricModelSlots; TESObjectARMO slots +0x68, model path +0x70) - the file table of Oblivion.esm's 62 (DaedricArmor.h, tools/daedric-armor.py) is gone. Red before: MOO's Daedric Lord set (moo\Armor\Daedric Lord\) "slots 00 (full set 0)", 7 of 7 FAIL; green: "slots 3D (full set 1)", fooled, too close he fights | `daedra-harness.sh daedricmod 1` FAIL with the a3a0c0d DLL (20261118-125445), PASS with the new (125707), both filmed (`--record 8 --clothed`); `daedric 1` PASS (Oblivion.esm's set) |
| The dungeon pool and the quests (Nadi, 2026-11-18: "wäre cool wenn infinitum voll funkt aber gleichzeitig alle nicht quest targets mit walker/daedra ersetzt werden"): the log of 2026-11-18 named the 80 - aaFighterMotherBrain and MGRTMotherBrain (Infinitum Compendium, their scripts) and VampireRadiantQuest (Vampire Hunting Infinitum, its targets). Their scripts keep a disabled reference in each of their places (FGHuntTarget01.., VampTown01..) and enable the one they choose. Built: a reference a quest names counts for the pool only while enabled (DungeonLogic.h DungeonQuestNames refCells/refEnabled), looked at every 5 s (Dungeons.cpp StepDungeonQuestRefs); a place a quest takes leaves the pool and an active site there is given up unless the player is close (DungeonSiteLogic.h DungeonQuestTakes); the log names the quest and the way it names the place. After the load 0 of 91 out (80 the day before; the main menu's look still reads the file's flags, 54); VampTown71 enabled by console: "Fort Horunn out - ...: VampireRadiantQuest (a target) (2A001645)", the active site "given up - a quest uses it now"; disabled: back in | `tools/dungeon-questrefs.sh` with QUESTREFS_SITE="Fort Horunn" PASS (new `dungeon-questrefs.txt`); `dungeon-sitesnear.sh` PASS again (now 7 of the pool within 60000) |
| 5c across a save: a held place besieged by Daedra, saved before the player goes in - "1 held dungeons read (1 of them the Daedra's side)", the place asks for its Daedra after the load, "the Daedra are beaten" (saved in the cell right after coc the game called the save corrupt; with the Daedra there it is a save in combat) | `dungeon-walkers.sh daedrasiegesave` PASS (new `dungeon-daedrasiegesave.txt`) |
| 5b answered: what stays on a banished body is the mods' unplayable tokens - Ascension's ascToken (ARMO) and MOO's MOOTokenNpcLoot (CLOT); RemoveAllItems takes every playable thing into the sack (the banish log names each kept item now) | `daedra-harness.sh siege 1` PASS |
| Boss guard with MOO: MOO's dynamic lists rewrite LL1GoblinBossLvl100 to MOOLL2RegionGoblin in the game; the guard points all five entries at a clean copy (BossCopyLogic.h, `[Replace] TestLogList=000340BA`: "5 of them the boss guard's clean copies"), 40 copies made in all, none names a walker | `daedra-harness.sh boss 0` PASS (outdoors at cow Tamriel -3 3) |
| 4.20.7a A: the news names the nearest held place - eight places anywhere (NewPlacesWithin=0), the player at cow Tamriel -30 10, then 30 -20: the new log line "news - the site now" (Dungeons.cpp; the kind's line stayed quiet between two refuges) names Varondo at 15482 units, then Onyx Caverns at 55122 - each the nearest of the eight (next Shattered Mine 35836, Newt Cave 85230); inside, the place not known, the kinds' order | `tools/dungeon-newsnear.sh` PASS (new `dungeon-newsnear.txt`) |
| 10: a Daedra band near a city the player is far from - he 15000 units before Chorrol's South Gate, LegionDistance=24000 (a test value: the band is placed near him): 16 guards of both Chorrol gates MoveTo'd into the unloaded cells (answered 1), each logged "without its 3D - its cell not loaded, it waits" (new, Horde.cpp; before, such a guard was skipped without a word); the player moved to the gate: each "has its 3D now" and is sent at the band (StartCombat) | `daedra-harness.sh legionfar 1` PASS (new `daedra-legionfar.txt`) |
| Boss guard from LINK: MOO's MOOLL0GoblinHard (2302FEA0) logged by TestLogList - with KeepHardLists=0 eight walker entries (2B000805); "set Walkers.ini_replace_keep_hard to 1" as LINK's toggle: "LINK: ini_replace_keep_hard now 1", the pass with KeepHardLists=1 (448 lists kept, 424 before), the list back to MOO's goblins (230DCFAB..); set to 0: walkers again | `daedra-harness.sh bosshard 0` PASS (new `daedra-bosshard.txt`) |

### 4.22a Steps 5-7 decided (Nadi, 2026-11-16: "5: passt, ja zur truhe 6: passt, aber gerüchte für alle nicht nur bettler/guards 7: passt"; 5 and 6 BUILT 2026-11-16, "go 5a 5b 5c 6"; 7 BUILT 2026-11-16, "go 7 10 9", idea 3 won't do)

**Built 2026-11-16 (5a, 5b, 5c, 6), and where it differs from the plan:**

- The placer (PlaceLogic.h, Placer.cpp): one request at a time at the ESP's
  `WalkersPlaceMarker` (0xA96) - marker moved, list placed, the new actors
  found within 1500 units; deleted in two looks (Disable, then xOBSE's
  DeleteReference, which takes disabled FF actors - xOBSE
  Cmd_DeleteReference_Execute; CorpseLogic.h's older note said it refuses
  actors). The placed ones still standing go into the co-save ('PLAC') and
  are deleted after a load - their owner places its own again.
- 5a: each new siege's side is rolled as a spawn's (Mode 0 walkers, 1
  Daedra, 2/3 by SharePercent). A Daedra siege is smaller: [Siege]
  DaedraMin 10 .. DaedraMax 30, DaedraAtGate 8 (1-24) at once - not in the
  plan, new keys (LINK 46). The side sits in the co-save's former pad byte.
  The gate guards come out against the plugin's Daedra too (built
  2026-11-16, "die gate-Wachen Lücke"): each one near a gate asks for a
  guard (`GateFoes`); a siege's within GateDistance only, so the city's
  other gates stay shut.
- 5b: only the Daedra the plugin placed (bands, sieges, camps, outposts) -
  the game's own stay (a disabled reference of the game's might stay
  disabled through its cell's reset). **Deviation: the shader is not the
  game's summon-end shader** - there is none to read: the summon effects
  name no shader (MGEF DATA), the EXE names only 0x144-0x146 by ID. So
  [Daedra] BanishShader picks one, effectEnchantConjuration (0018B576).
  The pile is the game's own LootBag (0000000E), no ESP ID. The piles are
  in the co-save ('PILE', built 2026-11-16): read back after a load, they go
  once the player is far, as before.
- 5c: a camp attack's side rolled the same; Daedra are placed on the attack
  ring and led in by the bank's travel package; overrun by Daedra none stay.
  A held place's siege or walker dungeon rolls its side; a Daedra walker
  dungeon is the outpost; overrun by Daedra the lost do not rise into it.
  Daedra stand where the player is - before the door outside, inside only
  when he is in the first cell (elsewhere they would be placed in an
  unloaded cell). The boss chest is Oblivion.esm's DungOblivionBossSack01
  (00037680, leveled loot) - **no ESP ID** (the plan said 1-2).
- 6: the broadsheet is one book for all cities (0xA97). The rumor is one
  line in the Rumors topic for anyone, said to the player while a gate is
  open and Daedra are in play (globals 0xA98, 0xA99, INFO 0xA9A). **Deviation:
  it names no gate or city** - dialogue text is read off the file, a line
  per gate would take 103 IDs. Heard, the quest WalkersCloseTheGate
  (0xA9B) begins at the open gate nearest the player; its one target is
  rewritten at run time to that gate's door (not its map marker), and a
  Message says where it lies ("north-east of Chorrol"). Done when the gate
  no longer reads open; the camps' reward. Co-save 'GATQ'.
  `AfterMainQuest` (INI, LINK): off, MQ16 completed stops the Daedra -
  every new side the walkers', Mode 1's spawn replacement off.
- IDs used: 0xA96..0xA9B (6); 0xA9C..0xAA3 free (8).

**Step 7 built 2026-11-16** (Nadi: "go 7 10 9 und die beutesäcke und
gate-Wachen Lücke"; idea 3 won't do - "3 wont do weil es eh gates in stadt
nähe gibt in der main quest": the quest's city gates already feed bands to
their city and raise its siege chance, step 3):

- Idea 7, the Daedric disguise (`DaedricDisguiseLogic.h`,
  `DaedricDisguise.cpp`): a full set - helmet, cuirass, greaves, gauntlets,
  boots; (until 2026-11-18 a file table: `tools/daedric-armor.py` read 62 pieces off Oblivion.esm, every
  ARMO under Armor\Daedric\: the plain, the enchanted, the Dremora's and
  the bound ones - puts the player into DaedraFaction (00053FED) and
  DremoraFaction (0003E9A6), which react +100 to each other; a Daedra
  attacks only when its disposition falls more than five points below its
  aggression (UESP Oblivion:Aggression). Every Daedra is fooled, a gate's
  too; with Mode 3 the walkers (in DaedraFaction) as well. A blow on a
  Daedra (xOBSE OnHit) or one within `DaedricNearDistance` (200) and they
  know him; none within 4096 units for `DaedricForgetSeconds` (60; Nadi's
  choice "60 s ohne Daedra") and they forget. A piece off ends it. The worn
  pieces read as OBVR's PlayerWearsItem does (0x0041E6F0, 0x00485FA0). After
  a load the player is taken out of the factions first.
- Idea 10, the Legion's answer - **deviation, agreed** (Nadi: "Fußtrupp"):
  no riders (no spare rider references; putting an NPC on a horse by
  script not read). A Daedra band within `[Guards] LegionDistance` (16000)
  of a city's gate brings that gate's guards out of the pool on foot, sent
  at the band's nearest Daedra (`DaedraNearGate`).
- Idea 9, the red sky (`MarchWeatherLogic.h`, `MarchWeather.cpp`,
  `[Daedra] MarchWeather=0`): built first for a Daedra band near the
  player; **moved the same day to the sieges** (Nadi, 2026-11-16: "Idee 9,
  roter Himmel, nicht bei daedra bande sondern bei belagerung durch daedra
  der stadt", then "bau das um"): the player outdoors in Tamriel within
  `MarchWeatherDistance` (12000) of the door of a gate the Daedra besiege
  (`NearestDaedraSiegeUnits`, any active Daedra siege, shown or not) sets
  OblivionStormTamriel (000836D5) with the override flag; 20 s after the
  siege ends or he leaves, or at once inside - the city's streets too, its
  own worldspace - ReleaseWeatherOverride and the weather before set again.
  The band trigger is gone.
- LINK 47, 231 variables (the six new keys). Found on the way: the Dremora
  race check read 0003E9A6 - DremoraFaction's ID; the race is 00038010
  (fixed, RiseLogicTest).

Harness PASS 2026-11-16 21:2x-21:4x (Linux): `daedra-daedric.txt` - the
five pieces read as slots 3D, the ranks 0 0 after joining (GetFactionRank;
the console answers 0 for SetFactionRank, no proof), a Dremora 529 down to
113 units off and 0 Daedra in combat while fooled, at 120 "Too close", the
ranks -1 -1, then 1 in combat. `daedra-siege.txt` - Anvil Castle Gate's
guards out for 4 Daedra, the Main and Dock gates shut (the first run had
all three out - the siege's now only within GateDistance). `daedra-legion.txt`
- a band 5000 before Anvil: the three gates' guards out for 5-8 Daedra,
sent at them; the sky read 000836D5, after letting go 00038EEC (the weather
before) - the band trigger, since moved to the sieges (8c). `daedra-piles.txt` - 4 piles written, the same 4 read after the
load.

**Harness PASS 2026-11-16 (Linux, Walkers in for the runs only):**
`daedra-siege.txt` (Mode 1): 4 Daedra placed before Anvil's Castle Gate,
refilled 1 and 1, all 6 counted off, the siege over, the bodies deleted
(DeleteReference answered for each); the bags found by their ID (a console
line cannot hand a reference back: `set Walkers.placed_ref to PlaceAtMe`
left the variable 0 - so the newest LootBag reference past the last ID is
taken), 0-2 kinds in each, empty bags taken away. `daedra-gate.txt`: gate 2
read open by TestGateOpen, the heard global set, the target rewritten
0001E8A3 -> 00026EBE, stage 10 (flags 09), "north-east of Bravil", shut
after 60 s - stage 20 (flags 0B), the camps' reward. `camp-daedra.txt`: camp
07 attacked by 4 Daedra, placed on the ring and led in (AddScriptPackage),
all 4 counted off, defended with the reward. `dungeon-daedra.txt`
(Toadstool Hollow - see below): 4 Daedra inside, the boss rank 4 of 7 at
level 1, the chest FF000FBD at its feet, all fell, the boss's fall last -
cleared, taken, the reward; the dead banished.

**Found on the way (not built):** the Linux list of 2026-11-16 has 80 of the
91 dungeon candidates out "by a loaded quest" (658 quests, 984 cells named -
on 2026-11-14 606 quests, 718 cells, all 91 in); the 11 left are
Outlaw Endre's Cave and ten from Sardavar Leed to Yellow Tick Cave - the end
of the alphabet, which smells of a cut-off rather than of quests. New since:
the three Infinitum plugins in the load order. Not read why; Fort Ash, the harness's place, is
out, so the outpost run took Toadstool Hollow.


The ESP holds 14 free IDs the plugin can look up (0xA96..0xAA3); each part
names what it takes of them.

- **5, Daedra in sieges, camps and dungeons.** A Daedra siege's foes come by
  `PlaceAtMe` of the Daedra list at its start (Mode 2 and 3 mixed by
  SharePercent) and are deleted at its end - no new pool. The camps' and
  the held dungeons' attacks the same way. An overrun dungeon becomes a
  Daedra outpost with a boss - a Dremora three ranks above the level - and
  **a boss chest of its own** (1-2 IDs). Idea 8: a dead Daedra goes back to
  Oblivion after some 10 s with the game's summon-end shader (to be read
  off the EXE), its things left in a small pile - fewer bodies, cheaper
  frames. Order: sieges, banishing, camps and dungeons.
- **6, the news.** One Daedra broadsheet ("Daedra at the gates of ...",
  1 ID) on the cities' news logic. **Rumors from everyone** - the general
  Rumors topic any person says, not only beggars and guards (1-2 IDs): the
  gate that feeds a city's attacks, its direction from the coordinates.
  "Close the gate" as a journal quest with the camps' reward, its target
  the gate's map marker, done when the door reads destroyed (1 ID).
  `AfterMainQuest=0`: with the spawn replacement the Daedra stop when
  the main quest ends (with OnlyFromOblivionGates they stop anyway - the
  quest shuts every gate). Reopening gates afterwards: not built (their
  script not read, a risk to the main quest).
- **7, the looks** (built 2026-11-16 but idea 3, above). Idea 3 through the main quest's own city gates (4.22
  idea 3's note): once the quest has opened a city's gate, a Daedra siege
  of that city starts from it; before that no gate - opening it ourselves
  would trouble MQ11's count. No prop of our own. Idea 7, the Daedric
  disguise (a full Daedric set: the Daedra take the player for one of
  theirs until the player strikes or comes very near), on the walkers' disguise.
  Idea 10, the Legion's answer from the gate guards' pool. Idea 9, the
  weather, last and off by default.

### 4.20.7a News of places near the player (Nadi, 2026-11-16, the last Windows run: rumors and quests of refugee places at the other end of the world; A and B BUILT 2026-11-16, "go a b")

Read 2026-11-16: the held dungeons' sites are rolled from all candidates
alike (`FillDungeons`: one of the free ones at random, anywhere in
Tamriel), and the news names the first site of the most pressing kind
(`DungeonNewsSite`: a siege first, then a place to clear, a fallen place,
a refuge - the first in the list of each), whatever the distance. The
rumor, the notice, the Courier's edition and the runner all tell that one.
The camps' rumor names no place (their kits stand near the player already).

Options: (A) the news names the nearest site with news - the kind only
breaks a tie (small: the sites' doors are known, DungeonNewsSite takes the
player's place). (B) new sites are rolled near the player: among the free
candidates within `RollWithinUnits` (say 60000, some 860 m) of the player, any
only when none is that near (small to medium; the far ones go on and run
out by LeaveAfterDays). Recommended A and B together. Both unit flows; the
game's proof is a harness run (8c) when the walkers may run again.

**Built 2026-11-16:** (A) `DungeonNewsSiteNear`: the nearest site with
news, the kind breaking a tie; the player's place is the last one known in
Tamriel (outdoors; inside, the one before going in), none known - the old
order. The rumors, the notice, the Courier's edition and the runner all
take it. (B) `FillDungeons` rolls among the free candidates within
`[Dungeons] NewPlacesWithin` (60000) of that place, anywhere only when
none is that near; 0 anywhere. LINK `ini_dungeons_new_within` (version
45, 220 variables). DungeonQuestLogicTest, DungeonSiteLogicTest.

### 4.23 Patient zero and the necromancers' hotspots (Nadi, 2026-11-16: "neue idee in die spec: patient zero ... und weitere szenario: ... necromancer hotspot"; A designed with Nadi 2026-11-26, design only, one point open; B designed with Nadi 2026-11-20 and built since, B's build below)

Two new ways for the outbreak to begin and spread - each a scenario beside
the present one (the walkers everywhere from the start).

**A. Patient zero.** Somewhere in the world one walker appears: far from
the cities (default on) or in one of them (default off). For his first 10
victims he cannot be killed; he attacks everyone, and whoever he hits turns
into a walker. Once 10 have turned he can be killed. From there it either
spreads over the whole game or is stamped out; stamped out, it begins
again elsewhere.

Read and derived for it:
- The plugin has a walker of its own base to place (the ESP's lists, the
  placer of 4.22a) and its rise (RiseLogic.h) - "turned" is the rise.
- "Whoever he hits turns" is not the rise as it is (the rise takes the
  dead): the hit has to end in a death - by the grab's bites (decided 2
  below).
- **The hit reaches the plugin already** (read 2026-11-26; this line said
  "to be read" before): the rise registers xOBSE's OnHit for every hit
  (Rise.cpp, the log's "Hit watch on"), and the grab, both disguises and
  the noise use it. Hits between two NPCs come too: the guard run of
  2026-11-17 (`daedra-harness.sh daedricguard 3`) logged "Hit: FF000F8E
  hit by FF000F8B" and three more between the walkers and the guard.
- Unkillable for 10: the game's essential flag on his base (knocked out,
  not killed) taken off at the 10th - one ESP record, or the health set
  back each second (no ID, but he can be seen at 1 health). Proposed
  instead (2026-11-26): the walkers' own way - he falls and gets up again
  (4.17's rise again) until his 10th victim has risen; no flag, no health
  trick. Open: OBVR cutting his head off before that - refused by a
  message to OBVR, or he ends and a new patient zero begins elsewhere?
- **Far from the player he bites no one** (derived 2026-11-26): actors
  far away are in low process and fight nothing - the reason the
  necromancers' realms are counts far away (4.23 B, "far away, as
  numbers"). So the chain is a count while the player is far - victims at
  a pace where patient zero roams, as a realm grows - and its walkers are
  placed as actors when the player comes near (WalkersAtOnce).
- **One idea in three places:** section 5's preset `PatientZero` ("one
  infected NPC somewhere ... until it is noticed"), 4.14's bite infection
  and this. This section is the design, the preset sets it, and 4.14 is
  the player's part (decided 3).
- **A source like the others** (4.24): `[PatientZero] Mode` 0 off, 1 on,
  beside the `Mode` of `[Walkers]`, `[Daedra]` and `[Necromancers]`. With
  Walkers 0 or 1 only the chain's dead rise, as only the necromancers'
  dead do (4.23 B, 10).
- "Stamped out": the chain's walkers all ended (they are tracked -
  RisenSet), then `RestartDays` and a new patient zero elsewhere.

**Decided (Nadi, 2026-11-26: "erstmal nur design" - designed, not
built):**

1. **Only a hit that lands counts; a blocked blow does not** ("nur
   getroffene treffer. geblockt zählt nicht"). How the plugin tells: the
   engine decides a block in 0x005F5B70 (thiscall: ECX the attacker,
   [esp+0x18] the blocker; it writes "%.20s blocks %.0f%% of %.20s's
   blow!"; read 2026-10-27, SkillLogic.h). A hook there notes the pair for
   the frame; the hit is judged at the next frame, as the grab judges its
   hits, so the order of the two calls does not matter. Not read: whether
   OnHit fires for a blocked blow at all - xOBSE's dispatcher does not
   look (DeepWiki, llde/xOBSE), the engine's side is not read. xOBSE's
   IsBlocking is no proof: it says the actor is in its block, and a
   blocking actor can be hit from the side. The cheapest step: a harness
   run with a person blocking a walker's blows, the hook and OnHit logged
   side by side.
2. **The infection is the grab, on people too** (Nadi: "die neue
   festhalten anim geht auch auf npcs, ginge das?" - it would). A landed
   hit of patient zero or one of his chain grabs a person as a walker
   grabs the player now (4.19): it holds with the grab's animation, bites
   every `BiteSeconds`, and the last of `BitesToDie` bites kills; the dead
   rises, and the chain has one more. A person who lands `StruggleHits`
   blows on the holder breaks free and lives (infected only once 4.14 is
   built).
   - There already: the trigger (OnHit, above); the hold, the bite and
     the let-go play on the walker through the idle queue, whoever it
     holds (seen 2026-10-28, `grab-anims.txt`); the rooting is the write
     that keeps the holder standing (HighProcess movement flags +0x1FC), so
     a held person stands the same way (derived, not seen on a person);
     the bites as `ModAV2 Health`, the last as `Kill`; a victim's blows on
     the holder come through OnHit as the player's do.
   - New: GrabLogic.h knows the player's two arms only - a small table of
     held people beside it (holder, victim, bites, blows), with its unit
     flows; no OBVR messages for people.
   - Not known: how a hold looks on a person who fights back (the pose
     reaches 50 units ahead at chest height, made for the player);
     whether a person's AI pulls against the flags harder than a walker's.
   - Settled by 4.25 (Nadi, 2026-12-01): every walker grabs people,
     `[Grab] People=1` by default, so the chain needs no grab of its own.
3. **The player** (Nadi: "whatever" - the proposal stands): grabbed as
   now (4.19); a bite gives 4.14's Zombie Rot; Cure Disease heals it;
   untreated the player dies and rises as a walker (4.20.3). So 4.14
   comes with A.
4. **Found by the news and a rumor** (Nadi: "ok"): the Courier and a
   rumor name where patient zero was last seen, as they name the nearest
   held place now (4.20.7a A).

**Open, Nadi's - point 2, said plainer** (Nadi, 2026-11-26: "versteh ich
nicht"): if patient zero is not stopped, how does it reach the whole game?

- (a) **Only the chain grows.** Each victim is one more walker; the rest
  of the world stays clean. Slow, from where it began; far away a count.
- (b) **The world tips.** At `OutbreakCount` victims (30?) the whole
  apocalypse begins everywhere - `[Walkers] Mode` set to 2 as LINK and the
  onboarding set it - and the Courier says so. Until then it is (a).

Mine: (b). It is what "spreads over the whole game" says, it is cheap (the
mode change exists - seen at a game's start through the onboarding,
2026-11-20; not tried in the middle of one), and it is felt wherever the
player is; the chain alone stays unseen while the player is far.

**B. Necromancers' hotspots.** Instead of the refugee places, many
dungeons - towers first - become a necromancer's hotspot: a necromancer
boss (always with 0-1 apprentices or servants) and the rest of the dungeon
full of walkers. The walkers spread from there into the world.

Read and derived for it:
- The held dungeons (4.20.7) are the frame: a site, its state, its walkers
  placed where the player is, its quest; the outpost of 4.22a step 5c is
  the same shape (a boss, its men, a chest). A hotspot is an outpost of a
  necromancer: Oblivion.esm's LL1NecromancerBoss100 for the boss and
  LL1Necromancer100 for the 0-1 apprentices (both in the file, read
  2026-11-16; no ESP ID).
- Towers: the candidates (DungeonCandidates.h) know caves, Ayleid ruins,
  forts and mines - no towers. Oblivion's towers are few and mostly
  quests' (Frostcrag Spire, the Mages Guild's) - to be read which are free;
  forts and Ayleid ruins first instead?
- "Masses of walkers": the walkers stand where the player is, placed
  WalkersAtOnce at a time (the pool's 12, or the placer); a hotspot's count
  is a number, not actors in the world - "massig" costs nothing until the
  player goes in, then WalkersAtOnce at a time (Nadi's performance rule).
- "Spread from there": the hordes (Horde.h) start from the hotspots - their
  first marker at its door - instead of anywhere; a hotspot cleared (the
  boss dead) sends no more.
- Found now (4.22a's note): on the Linux list 80 of the 91 candidates are
  out "by a loaded quest" - B needs many free places; that cut-off has to
  be understood first.

**Decided (Nadi, 2026-11-20, asked one by one; design only, not built):**

1. **Beside the refugee places**, not instead. One pool of free dungeons;
   a place belongs to one side at a time - refugees, a necromancer, or
   nobody.
2. **Every kind of place**: caves, mines, forts, Ayleid ruins - all 91
   candidates (no towers among them, see above).
3. **The necromancers are a few bosses spread over the world, rivals.**
   Their number is the player's: `BossesMin`/`BossesMax`, default 3 to 5.
   The pace is the player's too, default **1** (one band a day a boss).
   **The fewer they are, the more aggressive each one expands** (Nadi: "if
   only 1, then he is all the more aggressive").
4. **Expanding is both**: a boss sends walker bands toward the nearest city
   (the way an open gate sends its Daedra bands, 4.22 step 3) **and** takes
   a further free dungeon near his own every few days, an apprentice in it
   as his under-boss - his realm grows and can be seen to grow.
5. **They are enemies of each other by default** - their walkers fight -
   and the player can make them allies: all with all, or only some with
   some.
6. **The modes the player can set** (Nadi: important): the necromancers
   **alone**, the necromancers **with** the walker apocalypse as it is
   today, and either one **with or without** the Daedra.
7. **A cleared hotspot** (its boss dead) **becomes a refuge**: refugees
   move in and it is a refugee place of 4.20.7 from then on, with its
   journal and rumors.
8. **When the last boss is dead**: a switch; default, the necromancers come
   back after some days.
9. **The pace follows the living bosses**, by default also when one dies
   (kill two of four and the two left double their pace) - a switch.
10. **With the necromancers alone the dead rise only near them** - near
    their places and where their bands killed - not everywhere.
11. **The free walkers of the apocalypse stay neutral** to every team:
    they attack people as now; walkers of different teams fight each
    other, free walkers fight nobody's walkers.
12. **With `[Daedra] Mode=2` (allies) the bosses stand with the Daedra
    too**, not only their walkers: the Daedra leave a boss alone and he
    leaves them alone. Otherwise a passing Daedra band would kill a boss
    while his walkers, the Daedra's allies, stood by. With Daedra 0 or 1
    the question does not arise.

**Proposed for it (mine, 2026-11-20; 9-11 above confirmed it where it says so):**

- **The section** `[Necromancers]` (INI and LINK):

  | key | default | what |
  |---|---|---|
  | `Mode` | 0 | 0 off, 1 on. Alone or beside the walkers is `[Walkers] Mode` (4.24): the necromancers alone with Walkers 0, beside the free walkers with Walkers 1 or 2 |
  | `BossesMin`, `BossesMax` | 3, 5 | how many bosses at the start (rolled in between) |
  | `BandsPerDay` | 1 | a boss's bands a game day, at the middle of BossesMin..BossesMax |
  | `BandSizeMin`, `BandSizeMax` | 4, 9 | a band's walkers (the Daedra bands' defaults) |
  | `NewPlaceEveryDays` | 3 | a boss takes one more free dungeon near his own this often (the same scaling as the bands) |
  | `Teams` | `1,2,3,4,5` | a team a boss, in the order they rose; the same number = allies. `1,1,1,1,1` all allied, `1,1,2,3,3` some. Every boss on another team (the default) - all enemies |
  | `ComeBack` | 1 | 1: after the last boss falls, a new set rises after `ComeBackDays` (default 3); 0: it is over |
  | `PaceByLiving` | 1 | 1: the pace shared among the bosses alive (decided 9); 0: only the configured count scales it, a death changes nothing for the others |
  | `RiseWithin` | 8000 | with `[Walkers] Mode` 0 or 1 (no rise everywhere): the dead rise within this many units of a necromancer's door (decided 10; the number a guess, about two cells) |

- **"The fewer, the more aggressive"** as one rule: the necromancers'
  pace is the world's, shared among the living bosses - BandsPerDay times
  the middle of BossesMin..BossesMax, divided by the bosses alive (and the
  same for NewPlaceEveryDays). With the defaults (3-5, middle 4) one boss
  alone sends 4 bands a day. Kill two of four, and the two left double
  their pace (decided 9; `PaceByLiving=0` turns that off).
- **The modes**: see 4.24 - three switches, every combination.
- **Who fights whom:** a boss's walkers carry his team (the plugin's, not
  a faction - read 2 below); other teams' walkers and their bosses are
  enemies. The free walkers (`[Walkers] Mode` 1 or 2) stand with nobody:
  they attack people as now, not walkers of any team (decided 11).
  Against the Daedra the teams follow `[Daedra] Mode` (1 enemies, 2
  allies), as the free walkers do; with 2 the bosses too (decided 12).
- **The rise without the apocalypse:** if the dead rose everywhere, the
  necromancers alone would be the apocalypse again after a day. So with
  `[Walkers] Mode` 0 or 1 the dead rise only near a necromancer's places
  (within `RiseWithin` of their doors) and where a team's band killed
  them (decided 10); with Walkers 2 they rise everywhere as now.
- **A boss's death:** his realm stops - no more bands, no new places. His
  under-bosses' places stay full of walkers until each is cleared; every
  cleared place becomes a refuge (beyond `[Dungeons] ActiveMax` - a refuge
  won is a refuge kept).
- **Far away, as numbers:** a hotspot's walkers are a count until the
  player is near (WalkersAtOnce, Nadi's performance rule), a band far away
  is a number on the map (as the Daedra bands); two enemy bands that meet
  far away fight as numbers - each loses by the other's size and a roll.
  Actors only where the player is.
- **Found and told:** the news and the rumors name the nearest hotspot as
  they name the nearest held place now (4.20.7a A); the journal gets a
  hotspot as it gets a refuge.

**The three reads before building (done 2026-11-20):**

1. **The quest cut-off - understood; no limit for B.** The pool's first
   count is taken at the main menu, before a save is loaded, when every
   reference has its state from the plugins, not from the save.
   InfinitumCompendium.esp (on the Linux game since 2026-11-15 21:16, its
   file time) places 100 Worm Cult necromancers and undead, one in each of
   100 dungeons (bases MGRTNecro01.., MGRTUndead..; enabled in the ESP),
   and its quest MGRTMotherBrain names them. Its start script
   (aaMageKickoffScript, once a game) disables all 100; its contract
   script (aaaMGRTRadiantScript) enables one at a time. So at the menu
   44-54 places are "out by MGRTMotherBrain"; once the save's states are
   read they come back. Measured: the whocomes runs of 2026-11-20 go from
   37 in the pool to 91 of 91; a peer's run of 2026-11-20 15:13 (a larger
   load order, OblivionWalkers.esp at index 48) from 33 to 77 - 14 stay
   out by other plugins' quests (QOTW024..QOTW078, BANGHCDeliveriesRural,
   BANGHCGoldHorseRanks, BANSkingradThePlotThickensQuest,
   BANLeyawiinNewGreylandDefender; their plugins not found by name in
   Data). The counts before: 0 on 11-14 (Infinitum not installed), 80 on
   11-16 (references counted enabled or not, before c751c79), 54 on 11-18
   (the menu's count). A Worm Cult contract running keeps its one dungeon
   out while it runs (the 5 s refresh) - as it should.
   **Open bug found by it:** the held dungeons roll their first sites
   before the pool is refreshed after the load. Measured: the whocomes
   run 2026-11-20 11:54 rolled at log lines 4478 and 4632 with 37 in the
   pool, the places came back at 4810; the 15:13 run rolled at 4633 and
   4789 with 33 in the pool, 77 at 4989. The first roll picks from a third
   of the places, and could pick a place a running quest needs (its
   reference enabled in the save, disabled in the plugin). Fix: refresh
   the quests' references and the pool right before a fill
   (FillDungeons). Small; a unit flow and the whocomes log order as the
   harness check.
2. **A faction per team - not the engine's; the plugin keeps the teams.**
   `SetFactionRank` on a reference sets the faction on its base too:
   every actor of that base has it (the CS wiki,
   https://cs.uesp.net/wiki/SetFactionRank, Notes). The walkers are 64
   bases shared by every walker; a boss is one of LL1NecromancerBoss100's
   NPCs, shared with the game's necromancers. A faction a team on them
   would put every walker or every necromancer of the base in it. A base
   a team in the ESP (64 x 5) or a copy a walker at run time
   (CreateFullActorCopy) would work; both heavy. And a faction does not
   decide a walker's fights anyway: measured 2026-11-17
   (daedra-sidebyside, daedra-daedricwalkers), a roused walker at
   Aggression 100 fights a Daedra of its own faction, and the plugin holds
   it back (DisguiseLogic.h WalkerMayRouseAt, WalkerDropsAlly). So: a team
   a reference, kept by the plugin (in the co-save, as the risen are);
   enemies set on each other with `StartCombat` (used already: Horde.cpp's
   guards, Rise.cpp's rouse); allies and their own boss left alone by the
   rules that hold the Daedra's allies back today (no rouse at them, a
   fight with one stopped, `StopCombat` as the Daedric disguise does).
   - (b) settled by it: with Daedra 2 every walker base stays in
     DaedraFaction as now; the teams are no factions, nothing clashes.
   - Decided 12 the same way: no DaedraFaction on a boss's base (it would
     ally every necromancer of the game with the Daedra); a Daedra
     fighting a boss, or a boss fighting a Daedra, is told `StopCombat`.
   - Not read, for the harness: whether the engine has the Daedra join a
     fight between two teams on one side (they are allies of both), and
     whether a team's walkers turn on their own boss (a necromancer is in
     none of the walkers' factions). One run: two teams' bands meeting
     near a Daedra band, Daedra 2.
3. **Free places far apart - enough.** From DungeonCandidates.h's outer
   doors and the 77 places of the 15:13 run's pool (the smaller of the
   two): the places span x -178176..195630, y -132589..157952; a place's
   nearest other is 16415 units away (median, 4 cells). The widest start:
   3 bosses at least 267376 units apart (65 cells), 4 at 172406, 5 at
   151732 (Capstone Cave, Veyond, Garlas Agea, Doomed Mine, Nisin Cave).
   Five rolled at random: only 21% have every pair 60000 or more apart,
   6% 80000. So the start is not rolled blindly: the first boss's place
   at random, every next one among the few places farthest from those
   taken (a roll among them, so starts differ). Each boss's share with 5
   (the places nearer to him than to any other): 12 to 20 - room for his
   new places and the refuges. "Near his own" for a new place: within
   30000 units a place has 3 free neighbours (median; 0 to 7), within
   16000 none (median) - so a new place is the nearest free one in his
   share, not one within a fixed radius (no key for it). 69 of the 77 lie
   20000 units or more from a city (MOO's boards' places as the cities).

Nothing left to decide or to read before building; the proposed keys and
defaults are confirmed or changed when B is built.

**Cost (first guess, from what exists):**

| part | cost | why |
|---|---|---|
| B core: the bosses on the held dungeons and the outpost, bands out of them, a cleared one a refuge, ComeBack | medium | site, placer, boss, chest, quest, journal, rumors and the gates' bands exist; new: the hotspot state, the boss's lists, the bands' source, the pace rule; unit flows + 2-3 harness runs |
| B: the realm grows (new places, under-bosses) | small to medium | a site taken like a refuge is rolled; the under-boss is the apprentice list |
| B: teams (allies, enemies' walkers fighting, the bosses with the Daedra) | medium | no faction (read 2): a team a reference in the plugin, StartCombat/StopCombat and the allies' rules exist; off-screen fights as numbers are new; risk: the Daedra joining a team fight; one harness run with two teams' bands meeting near Daedra |
| B: the necromancers alone (Walkers 0) - the rise near them | medium | the rise gated by distance; touches the hordes and the sieges (they start from walkers that are there) |
| B: the first roll after the refreshed pool (read 1's open bug) | small | the refresh before FillDungeons; also fixes the refugees' places today |
| A: patient zero placed, up again until his 10th, the switch, the restart | small | the placer, 4.17's rise again, 4.24's switches and RisenSet exist (2026-11-26; the first guess, medium-large, waited on the hit hook - it was there) |
| A: a blocked blow told apart (0x005F5B70) | small | one hook at a call the skill hook already reads; risk: a new engine hook; one harness run |
| A: the grab on people (the chain's infection) | medium | the trigger, the animations, the rooting and the bites exist; new: the table of held people; risk: the look on a person who fights back |
| A: the chain far away as a count | medium | the necromancers' pace and placing are the model |
| A: "spread over the whole game" | small | the gate of the first guess (large) exists since 4.24 (2026-11-20): with `[Walkers] Mode` 0 or 1 the apocalypse's systems are off; (b) sets 2 as LINK and the onboarding do - not tried in the middle of a game |
| A: the news and the rumor | small | the Courier and the rumors name the nearest place already |
| A: the player's Zombie Rot (4.14), the death and the rise (4.20.3) | small to medium | the disease is one ESP record; the infected player's death and rise are new |

Recommended order: B first (built since 2026-11-20). A whole: medium to
large (2026-11-26). Its hit hook is read (above); the cheapest step left
is one harness run - a person blocking a walker's blows, and a walker
holding a person (a test grab on a person, new) - which settles the block
and the look of a hold on a person.

**B's build (Nadi, 2026-11-20: "go"; steps in this order, each committed
and pushed with its unit flows, the harness where it shows in the game):**

1. *The realms as numbers* - NecroLogic.h, process-free: the settings and
   `Teams`, the start (the first home at random, each next among the few
   free places farthest from those taken - read 3), the pace shared by the
   living (decided 3, 9), a band due per boss, a new place due (the
   nearest free one in his share - read 3), a boss's fall, the last fall
   and `ComeBack`, the co-save image. Unit flows only.
2. *The switch* - `[Necromancers]` in the INI, LINK (version 51, indices
   232-245; Teams INI only) and the start's log line. Onboarding page 4
   and the summary's line (4.24a) come with step 3, once a hotspot can
   be seen in the game - not a choice that does nothing.
3. *A hotspot in the game* - a realm's place is a held dungeon's site of
   its own (a walker dungeon with a necromancer as its boss: the outpost's
   way, 4.22a 5c, with LL1NecromancerBoss100 0004B949 at a home and
   LL1Necromancer100 00034092 as an under-boss), outside the held places'
   count, never left for being unseen; its boss down - the realm stops;
   cleared - a refuge kept (decided 7). Harness: a home placed near the
   player (a test key), the boss and walkers there, killall, the refuge.
4. *Bands out of the realms* - toward the nearest city as the gates'
   bands (4.22 step 3), walker bands of the boss's team; far as numbers,
   near as actors. Harness: a band out of a test home reaches the player.
5. *Teams* - a team a reference in the plugin (read 2), `StartCombat`
   between enemy teams' walkers near, allies and the own boss left alone,
   with Daedra 2 the bosses kept from the Daedra (`StopCombat`, decided
   12); enemy bands far away fight as numbers. Harness: two teams' bands
   meeting near a Daedra band.
6. *The rise near them* - with `[Walkers] Mode` 0 or 1 the dead rise only
   within `RiseWithin` of a realm's door or where a team's band killed
   (decided 10). Harness: a kill near a home rises, one far stays down.
7. *Told* - news, rumors and the journal name the nearest hotspot (as the
   held places, 4.20.7a A). BUILT 2026-11-23, below.

Progress (2026-11-20): steps 1-6 built and committed (47ad572, 97201c7,
7cea85c + b70da06, cb62d70 onboarding page 4, e3c1416, e4fff04, 7318ba3,
f0fda57), unit flows green (50 tests), deployed to both games
([Necromancers] Mode=0 by default). Harness runs 2026-11-20 on Linux,
headless, all PASS (tools/necro-harness.sh): hotspot - boss 0 rose at
Toadstool Hollow, the pool's 4 walkers and the necromancer (0004B947)
placed inside, his chest (00037542) at his feet, killall: he fell, the
realm stopped, the last fall set a comeback, the place taken - a refuge
won; band - a band of 3 near the player placed as the gates' bands are, no
leader (the first run placed 15 for 3: the variant list 0805 gives up to
MaxCount a pick - now WalkersAnyWalker 094A, one a pick); teams - two
bands of teams 1 and 2 fought, the six down to two; rise - a
bandit killed before Toadstool Hollow's door waits to rise, one killed at
Abandoned Mine's (some 200000 units off) stays down. Regression with the
final DLL: whocomes apocalypse, dungeon-settle PASS. Step 7 not begun.

**The unchecked paths, 2026-11-20 evening** (Nadi: "go die ungeprüften
Wege mit eigenen Harness-Läufen prüfen"; 9c8d346, c833add):

- *Corrected:* the first teams run read "the engine had them fight on its
  own - the plugin's StartCombat not needed". Wrong: the teams' rule
  counted a fight only when the console answered 1, and StartCombat
  answers 0 though the fight starts (4.21, 2026-11-08) - the plugin's
  fights never showed. Now a line sent counts and each is logged. Rerun
  `necro-harness.sh teams` PASS: "6 set on an enemy team's", then "5 fight
  an enemy team's", 21 "set on" lines, three dead of it - the plugin starts
  the teams' fights.
- Far bands meeting (`TestFight=far`, two bands of 4 of teams 1 and 2
  formed 40000 units off at one spot) - in the teams run: "met an enemy
  band", then the smaller destroyed. PASS.
- Allies (`allies`: Teams=1,1,1,1,1, `TestFight=ally` sets one walker on
  its ally) - "told to let go of ... (an ally of its team)" once, no fight
  again, all six alive at the end. PASS.
- Growth, a city, save and load (`march`: one boss, NewPlaceEveryDays=1,
  BandsPerDay=4, the days set by console 2..6) - he took five more dungeons
  (RealmMost 6), 20 bands formed, 16 "reached its city - the siege pressure
  up"; saved and loaded: "1 necromancers' bosses and 4 far bands written",
  "1 ... read, 1 alive, 4 far bands (version 2)", 7 held dungeons written
  and read, no new boss after the load. PASS (the first check read the
  held dungeons' line after the necromancers' - the harness's error).
  Found: with the necromancers alone **no city is ever besieged** - the
  bands raise the pressure, but a siege needs the apocalypse's walkers or
  the Daedra (SiegeLogic.h SideOf: Nobody) - open, Nadi's to decide.
- Daedra Mode 2 (`daedra`: a Dremora put down, `TestFight=daedra` brings it
  to the necromancer and sets the two on each other) - FAILED, two bugs and
  one gap:
  1. *Bug, fixed (c833add):* the necromancer was taken out of the world
     alive once his place's walkers were all ended - he followed the
     walkers' pool's site (DungeonKitLogic.h WalkerSite: walkers left), so
     a player who kills the walkers first never meets him and his realm
     never stops. Now DungeonKitLogic.h NecroSite: his place while the
     player is inside. `hotspot` now kills his walkers first
     (`TestFight=walkers`) and checks he stays.
  2. *Bug, fixed (c833add):* with Walkers 0 the necromancers' walkers were
     not the Daedra's allies (KindOf: Daedra, not Allied) - the Dremora
     killed both. Now KindLogic.h WalkersAllied: Daedra 2 and any walkers,
     the free or the necromancers'; the LINK switch sets it anew.
  3. *Before the fixes* StopCombat did not hold the necromancer and the
     Dremora apart: both told to let go every half second (24 and 14
     times), the Dremora hit him six times between - while it fought his
     walkers beside him. The walkers' alliance stands on DaedraFaction (the
     records, in memory); for him the same would be his four records
     (0004B945-0004B948, LL1NecromancerBoss100) joining it in memory - every
     necromancer boss of that list, the game's own too, the Daedra's friend
     with Daedra 2 - or copies of them in the ESP.
  Rerun with c833add (Dremora 0001E5EF put down by the harness - the list
  gave none once): `hotspot` PASS - his 4 walkers killed by the test, "0
  walkers left", he was not taken out, the roster at "alone" holds him
  alive, then killall: he fell, a refuge won. `daedra` PASS - "the walkers
  join DaedraFaction - 64 records", the two set on each other, each told
  to let go once, no hit in 40 s, the necromancer, the Dremora and his two
  walkers alive. So with his walkers allied one StopCombat each held - why
  it held now and not before is not measured (a guess: before, the Dremora
  still fought his walkers beside him). One run of three crashed 2 s after
  the stop: an access violation in Oblivion.exe+25D2 (a heap pool's
  allocation) on the loader's thread loading MagicEffects\fireShield.NIF,
  OBNG 68e6b3c2 in the game; not reproduced, cause unknown (told OBNG).
  OBNG's reading of it: the pool allocator unlinking a free 12-byte block
  whose link words were overwritten (mov [edx],ecx, edx 6EFEF8A0; the block
  at 1DF25808 held {0, 6EFEF8A0}) - a write into freed memory by someone
  earlier, not the model being loaded; OBNG's new routes were off in that
  run. If it comes again: keep the crash log and that run's OBNG.log.
  Regression whocomes apocalypse PASS. Deployed 047e0345 to both games.
  The faction for him is not built; it stays the fallback if he and the
  Daedra are seen fighting in play.
  Found too: a walker roused near its own necromancer turned on him and
  was told to let go (the allies' rule) - it holds.
- Seen in the teams run, not changed: the hordes put both teams' walkers
  into one group (team 2 followed team 1's leader) - harmless while the
  set-on reach (1500) is the join reach (1500), they fight at once.

**Decided 13 (Nadi, 2026-11-20: "ja Belagerung durch einzelne oder Teams
des Nekromanten. ein necro kann ja 0-n verbündete haben. diese können sich
zusammenschließen und belagern. oder einzeln. oder gar nicht.") - BUILT
2026-11-20 (b8cf71f, 5861680):** a band of a necromancer that reaches a
city gives him `[Daedra] BandSiegePercent` points there (100 at most,
fading by `BandSiegeFadePerDay`; NecroLogic.h NecroBandArrived) - his own,
no longer the gates' shared pressure. Once a game day a city open to a
siege is besieged by a team by the roll against the sum of its living
bosses' points there (NecroSiegesDue): those whose bands marched there
besiege it, each other living ally joins by `[Necromancers]
SiegeJoinPercent` (default 50, mine; INI and LINK 246, version 52) - alone,
together or not at all. The siege (SiegeLogic.h BeginNecroSiege) at the
gate their bands reached, a draw of `[Siege] WalkersMin..WalkersMax` for
each necromancer; its walkers before the gate carry the team. Co-saves:
SIEG version 2 (team, how many), NCRO version 3 (the points), each reading
its older version. Mine: no siege of theirs from the base daily chance -
only by their bands' points. Harness `necro-harness.sh siege` PASS: two
allied bosses (Teams=1,1), "team 1 besieges Bruma East Gate - boss 0, boss
1 (2 of them)", "80 walkers of the necromancers' team 1 (2 of them)", the
player at the gate: 11-12 "of theirs near", saved and loaded: the siege read
(version 2), its walkers team 1's again. The first run moved four days on
and the guards' toll ended the siege before the player came - the harness's
error. Not rerun with this build: hotspot, allies (stopped on Nadi's word).

**The pool-12 crash, read 2026-11-20 (a fork of this session, objdump and
the crash logs):** 10 crash logs end at 0x004025D2 - 9 of OBNG's stress and
profile rides of 13-14 Nov and Walkers' 19:44. The free 12-byte blocks are a
doubly linked list (+0 prev, +4 next); allocating (0x402480) unlinks the
head - its next was overwritten after the free (today {0, 6EFEF8A0}, no
module there). Allocation and free hold the heap lock (EnterCriticalSection
0xB32B80), so no race in the pool: a write into freed memory by someone
before. Not found who. Seven of the nine November crashes had the head 2
below an aligned address (a refcount at +4 decremented on a freed object,
OBNG's reading); today's is aligned. Walkers' console lines run on the main
thread under that lock; nothing ties them to it. Next, the cheapest: a
per-frame check on the main thread that pool 12's head and next lie in the
pool, logging the first frame it breaks with the plugin's lines of that
frame; and `necro-harness.sh daedra` ten times with TestFight=daedra and ten
without.

2026-11-22, done: `[Debug] PoolProbe` (PoolProbeLogic.h; every frame,
under the heap's lock taken with TryEnterCriticalSection) and
`tools/necro-crash-ab.sh`, OBNG's five routes on: 1 crash in 5 fight runs, 0
in 5 without; the probe found no broken pool-12 link in any run. The crash
was another site: 0x0040163F, the heap's free path for large blocks, a
non-heap pointer handed to free; its stack the A* path search's open list
(0x680B40 pops the head node, 0x573D00 deletes a 12-byte list node {next,
prev, data}), run as a background path task (`bUseBackgroundPathing`).
Friday's crash was a freed 12-byte block written at +4 - the prev field this
list writes. Both crashes came about 2 s after the test's pair "StartCombat
both ways, then StopCombat both" (StopCombat's handler 0x501D30 calls the
actor's vtable +0x334 and +0x340 - not read what they free). Guessed, not
measured: StopCombat tears down the actor's path request while the
background A* still walks its list. If so, every StopCombat of Walkers (the
teams, the disguise, the allies) can hit it in play. Next: the fight arm
with bUseBackgroundPathing=0 (NECRO_BGPATH_OFF=1) and with OBNG's routes off
(OBNG's ask), five runs each.

Run 2026-11-22 22:05-22:30, fight arm only: bgpath off 2/5 crashed, OBNG's
five routes off 2/5, its two new ones off 2/5 - neither. The probe caught
two breaks, and in both the plugin had sent StartCombat both ways and
StopCombat on both actors in the same frame (2772, 2778); pool 12 broke 2
and 226 frames later. Measured: with that pair 6 of 20 runs crashed
(0x4025D2, 0x40163F, 0x4016B0, 0x401A46, 0x680C1D - all the heap or the A*
list), without it 0 of 5. Derived: StartCombat and StopCombat on one actor
in one frame is an engine use-after-free (the kin of Disable+Enable in one
frame). Fixed (ac6f87e, CombatGuardLogic.h): a StopCombat on an actor
within 10 frames of a StartCombat on it is held back - every rule sends it
again half a second later (10 frames chosen, not measured). Rerun, 8 fight
runs: no crash at those sites; 1 crash at kernel32.dll+FC8D (writing
000001B4) while the Dremora fought the necromancer on (the held stops let
the fight run longer) - a site OBNG saw on 13 Nov without Walkers too; not
read. 0 of 8 against 6 of 20 is a strong sign, not a proof.
That kernel32 crash, read 2026-11-23 (a fork and OBNG): InterlockedIncrement
from 0x4740AC (fn 0x474070 add-refs [item+8]) in the animation clone loop
0x476D10, the list at animData +0xB4 - an item queued raw, freed while
waiting (an engine lifetime bug, derived; who frees it not read). Seen only
in this one run; OBNG's AnimationLazyAppend writes that list (no mismatch in
its checks). Rerun 2026-11-23 with the guard, all OBNG routes on: 5 fight +
5 control runs, 0 crashes. Totals with the guard: 1 crash in 13 fight runs
(not the heap class); without it 6 in 20.

The hold measured (2026-11-24, Linux, headless, all OBNG routes on): the
hold is `[Debug] CombatGuardFrames` now (INI only, 10 by default, 0 = off),
and every 10 s the log counts the StopCombat lines by their gap to the last
StartCombat on that actor ("Combat guard: ... held back N in the
StartCombat's frame, M later; sent ... least gap sent G"). 8 fight runs
with hold 10 and 8 with hold 1: 0 crashes in 16. In every run the only
stops held back were in the StartCombat's own frame (2 a run), none later;
the nearest stop sent came 36 or 37 frames after its StartCombat. So in
these runs the danger is the same frame only; hold 1 is enough and 10
leaves a margin no rule came near. Kept at 10. Totals with the guard now:
1 crash in 29 fight runs (not the heap class); without it 6 in 20.

The risen near them join a team (Nadi, 2026-11-23: "go"; cdc7651): killed
by a walker of a team - that team; else in or within `RiseWithin` of a
necromancer's place - his boss's team; else a free walker (NecroLogic.h
RisenTeam). Noted at the death, taken when he gets up himself or when the
walker that takes his place is found (RisenTeams, 32 at most; kept in the
co-save since 2026-11-24, below). Harness `riseteam` PASS (2026-11-23 14:10,
Linux, headless): a bandit killed before Toadstool Hollow's door, 30 s later
"walker FF000FAC in FF000FA2's place - a walker of the necromancers' team 1",
the teams' look from "4 of theirs near" to 5; regression `rise` PASS. Not
seen in a run: a man killed by a team's walker (the killer's team - unit
flows only), the risen walker fighting an enemy team.

A held place's walkers with the necromancers alone (Nadi, 2026-11-23: "go"
on the nearest living boss): with `[Walkers] Mode` 0 there are no free
walkers, so the walkers of a fallen refuge or of a refuge's siege carry the
team of the living boss whose place is nearest to it (NecroLogic.h
PoolBoss; the first found on a tie; none while no boss lives, nor for the
Daedra's). With Walkers 1 or 2 they stay the free walkers'. Harness `held`
(TestSite=Grayrock Cave as a walker dungeon, one boss at Toadstool Hollow;
TestSite now keeps the necromancers' places, DungeonKitLogic.h
KeepNecroSites): before (the old rule with that test fix, 2026-11-23 16:54)
FAIL - 6 walkers inside, no team, no teams' look; after (16:52) PASS - "the
pool's 6 walker(s) at site 0 (a held place, the nearest living boss's)
carry boss 0's team 1", "6 of theirs near"; regression `hotspot` PASS. Not
seen in a run: a refuge's siege (unit flows only), two bosses (the nearer
one - unit flows only).

The teams in the save (2026-11-24): co-save record `TEAM` version 1
(NecroLogic.h TeamImage/ReadTeamImage): two 16-bit counts, then 5 bytes an
entry (the reference, the team) - first the walkers' teams kept (a band's
men, the risen; 256 at most), then the fallen waiting to rise with one
(RisenTeams, 32 at most). Left out: the pool's walkers and a siege's, whose
team is given again every 0.5 s (the 12 pool references move between
places), and team 0. At the load a reference that no longer resolves is
dropped; a save without the record loads as before. Harness `teamsave`
(as `riseteam`, then save and load; 2026-11-24): before FAIL - no TEAM
lines, 4 of theirs near after the load against 5 before; after PASS - "1
walkers' teams and 5 fallen waiting to rise with one written", the same
read (version 1), 5 of theirs near after the load. Not seen in a run: a
band's man kept over a load (the same path, unit flows only).

Not covered by the build so far: [Dungeons] Enabled=0 leaves the
realms numbers only.

The player's summons (measured 2026-11-23, harness necro-summon with
TestFight=summon: he and his summoned Dremora moved beside the necromancer,
[Debug] CombatTrace on): with Daedra Mode 2 the summon counted as a Daedra -
the walkers and the necromancer took it as their target, were told
StopCombat (20 + 20 lines, and the summon twice of the necromancer) and never
struck it, while it struck them 4 times; with Mode 0 (the control) they
fought it both ways. Fixed (cef1c29, SummonLogic.h): IsDaedraActor leaves
out the actors of the player's summon effects (MagicTarget at the player's
+0x68, GetEffectList slot 2; an effect whose code starts with 'Z', its actor
at +0x3C - xOBSE GameObjects.h, GameMagicEffects.h). After: 0 let-go lines,
the walkers and the necromancer hit it 4 times, as in the control; the
daedra regression PASS.

A companion's or another NPC's summons (2026-11-24, SummonLogic.h
NonDaedraSummons): IsDaedraActor leaves out the summons of every caster that
is no Daedra itself - the player and the actors on the high list, each
one's own effect list read (the same +0x68 for every Actor, xOBSE
GameObjects.h); a Dremora mage's summons stay allies. Read at most every
250 ms. Measured: an NPC's self-cast summon lies in its own effect list
(the after runs found it there). Harness `summonnpc` (Jauffre placed in
Toadstool Hollow casts Summon Dremora on himself; TestFight=summon brings
the player and that Dremora to the necromancer): before, 3 runs - once the
Dremora was out of the hook's 1500 units (no test), once 18 walkers' let-go
lines, once the necromancer told to let go of it 14 times while it struck
4 walkers and nobody struck back; after, 3 runs - 0 let-go lines each, the
walkers and the necromancer took it as target each time, struck it in 1 of
3 (in the other two it was gone or they fought the player first). So the
let-go is gone, measured; the strike back depends on the fight's course.
Derived, not seen: the necromancer's own summons count as no Daedra now
too (he is no Daedra), so they fight a Daedra as his walkers do.

**Step 7, told - BUILT 2026-11-23** (Nadi: "go schritt 7"; 3a0264d and the
fix after the first run). Measured before (necro-hotspot 2026-11-22): his
place was told as a fallen refuge - journal stage 40 ("... is lost. Whoever
held it is dead") in "Refugees at <place>", rumor kind 4 ("that refuge ...
Gone"). Now (DungeonQuestLogic.h, NewsLogic.h):
- the journal: stage 45, "A necromancer has made <place> his lair ..."
  (something to do); a save told 40 there before is told 45 once; cleared,
  stage 60 as every place;
- the news: kind 5, its own rumor (0xA9C); the nearest place with news is
  named, his ranked as a fallen place;
- the Courier: edition 38, "Necromancers Raise the Dead!" (0xA9D), in place
  of the general one while his place is the news; read, it tells his place.
  Each paper names its own kind (`NewsOf`): his edition his place, the
  refugees' edition and notices a held place - the first run read his
  edition while a fallen refuge (Grayrock Cave) was nearer and told that one.
Harness `necro-harness.sh told` PASS (2026-11-23 12:50, Linux, headless):
news kind 5 Toadstool Hollow, 28 broadsheets on edition 38, the edition read:
"told ... by the necromancers' edition", stage 45 (heard), the map marker,
inside nothing new, killall: he fell, stage 60. Regression `hotspot` PASS
(stage 45 seen, then 60). In that run his place was the nearest, so the
"another place nearer" case is covered by the unit flows and the red first
run only. Not covered: a rumor said by an NPC (the same global as the paper,
not seen spoken), the quest's name - still "Refugees at <place>" (a name is
in the file; a neutral one would rename the refugees' quests too - open,
Nadi's), the runner (never for his place), Windows and the headset.

Mine, for the build (not asked; changed on a word): a hotspot holds
`WalkersMin`..`WalkersMax` walkers, default 16 to 30 (the held walker
dungeons' 8 to 16 doubled - "full of walkers"); a boss holds `RealmMost`
places at most, default 6 with his home (the share of read 3 is 12 to 20;
6 leaves room for the refuges).

### 4.24 Who comes: three switches, every combination (Nadi, 2026-11-20: "a mode where the mod is off, then we have all combos", then "a 0 that switches everything off and a 1 that only replaces the existing zombies"; BUILT 2026-11-20 for Walkers and Daedra; seen in the game 2026-11-20: whocomes zombies, apocalypse, off PASS, both modes filmed; the necromancers' switch waits for 4.23 B)

Until now one key mixed two questions: `[Daedra] Mode` 1 meant "the
Daedra, and no walkers", and the necromancers' design had "alone" and
"beside the apocalypse" as two modes. Now each source is one switch, the
walkers too (Nadi, 2026-11-20: a 0 that switches all off, and a 1 that
only turns the game's zombies into walkers with every walker feature):

| key | values | default |
|---|---|---|
| `[Walkers] Mode` | 0 off. 1 **only the game's zombies**: the spawn replacement turns the Zombies category alone into walkers - with every walker rule (the head rule, getting up again until the head is off, the grab, the slow aggression, the pace, the nights, the noise, the disguise) and nothing of the apocalypse: the dead do not rise, no hordes, sieges, camp attacks or held dungeons' walkers. 2 **the apocalypse**: every category as set in `[ReplaceCategories]`, every dead rises, the hordes, sieges, camps and held dungeons | 1 |
| `[Daedra] Mode` | 0 off. 1 the Daedra out of the open gates, enemies of the walkers. 2 the same, allies of the walkers | 0 |
| `[Necromancers] Mode` | 0 off. 1 the necromancers' realms (4.23 B) | 0 |

Eighteen combinations. **All three at 0 is the mod off**: no walkers, no
Daedra, no necromancers - the plugin loads and changes nothing in the
game. The default is the mild one: the game's zombies are walkers, the
rest the player puts together (Nadi, 2026-11-20: the players should
choose actively).

No fallback for an older INI (Nadi, 2026-11-20: nobody has the mod): an
INI without `[Walkers] Mode` takes the default, 1. A box at the first start to choose was weighed and left out: with
1 by default something happens at once, and LINK's page "Who comes" is
the place to choose.

| Walkers | Daedra | Necromancers | the world |
|---|---|---|---|
| 0 | 0 | 0 | **the mod off** |
| 1 | 0 | 0 | the game's zombies as walkers (the default) |
| 2 | 0 | 0 | the apocalypse (the mod as it was until 2026-11-20) |
| 1 or 2 | 1 / 2 | 0 | that, and the Daedra out of the gates, at war / allied |
| 1 or 2 | 0 | 1 | that, and the necromancers' realms |
| 1 or 2 | 1 / 2 | 1 | all three |
| 0 | 1 / 2 | 0 | the Daedra invasion alone; nobody rises |
| 0 | 0 | 1 | the necromancers alone; the dead rise only near them (4.23 B, 10) |
| 0 | 1 / 2 | 1 | the necromancers and the Daedra |

With the walkers at 1 the dead rise only where a necromancer makes them
(4.23 B, 10) - the zombies' mode raises nobody. With Daedra 1 or 2 and
no walkers of any source, "enemies" or "allies" changes nothing.

Not read yet for Walkers 1: whether the game places zombies only through
its leveled lists (then the replacement catches them all) or also as
actors placed in a cell (those it would not touch today).

What it settles of 4.23 B's gaps (2026-11-20):
- (a) The necromancers' walkers are there whenever the necromancers are
  on - whatever the apocalypse and the Daedra say.
- (d) `[Daedra] AfterMainQuest=0` stops only the Daedra (the gates are
  shut); the walkers of the apocalypse and of the necromancers go on.
- (c) Decided by Nadi 2026-11-20: with Daedra 2 the bosses themselves
  (the game's NPCs) are the Daedra's allies too (4.23 B, decided 12).
- (b) Settled by a read 2026-11-20 (4.23 B, read 2): the teams are kept
  by the plugin, not by factions, so every walker base stays in
  DaedraFaction with Daedra 2 and nothing clashes; the bosses (12) are
  held back from the Daedra by StopCombat.

As built 2026-11-20 (code read; unit flows in KindLogicTest, BandLogicTest,
RiseLogicTest, SiegeLogicTest, CampLogicTest, DungeonSiteLogicTest,
LinkLogicTest; the harness runs passed 2026-11-20, see the heading) - where the code differed from
the design below:
- The hordes: `StepHordeInGame` also moves the Daedra bands (they are
  its candidates), so it runs with the apocalypse or a Daedra mode; with
  Walkers 0 or 1 its candidates are the bands' members only, no walkers.
- Camps and held dungeons run only when a side exists: Rise.cpp hands
  them copies of their settings with `enabled` cleared while there is
  none (the user's own settings stay).
- Walkers 1 also leaves out `[Replace] ExtraSpawnPercent`'s extra entries
  (only the zombies are replaced); entries added earlier in a session
  stay until the next start - they were never taken out with Enabled=0
  either.
- Walkers 1 with `EverywhereUntilGatesOpen=1` and no gate open: the
  Zombies entries alone go to the Daedra by SharePercent.
- A gate's band is always Daedra; the bands stop with `AfterMainQuest=0`
  once MQ16 is done (before, they went on as walker bands).
- LINK: `ini_walkers_mode` is index 208, `ini_daedra_mode` 209; the old
  `ini_daedra_only_from_oblivion_gates` (211) is gone, so nothing after
  index 211 moved. Version 49.
- Logs: "Mod: Walkers Mode=.. Daedra Mode=.." at the start (a clear
  "the mod is off" line with both 0), "Spawns: Walkers Mode=.. Daedra
  Mode=.. SharePercent=.. EverywhereNow=.." after every pass, and the
  rise verdicts "stays down (Walkers Mode 0 ...)" and "(Walkers Mode 1: the
  game's zombies only)".

What changes in the code (design):
- `KindLogic.h`: "walkers in play" is `[Walkers] Mode` 1 or 2 or a
  necromancer's realm, not a Daedra mode; `InPlay`, `MayRise`,
  `ReplacementRuns` ask the three switches; Walkers 1 limits the
  replacement to the Zombies category (`CategoryReplaced`) and raises
  nobody. The old Daedra Mode 1 is Walkers 0 with Daedra 1; the old 2
  and 3 are Walkers 2 with Daedra 1 and 2. No fallback for the old numbers: the
  section never shipped.
- Read 2026-11-20: only the replacement (`Replace.cpp`) and the rise
  (`RiseLogic.h` MayRise) ask whether walkers are in play. The sieges, the
  camps' attacks and the held dungeons' attackers roll their side with
  `ReplacementGroup` (Mode 1 always Daedra, Mode 0 always walkers) and
  never ask whether anyone is in play; the hordes form from the walkers
  that are there and need nothing. So `ReplacementGroup` gets a third
  answer, nobody (no walkers and no Daedra in play; Walkers 1 counts as
  no walkers there), and each of its three callers starts no siege,
  attack or attackers on it.
- INI and LINK: the new key at the top of a LINK page "Who comes" with the
  other two (LINK version 49, with the gates-only change of 4.22).

Cost: medium, together with 4.22's "only out of the gates" - the
switches are a few functions' answers in `KindLogic.h`, but five systems
take them (replacement, rise, sieges, camps, held dungeons).
Unit flows: the eighteen combinations in KindLogicTest (who is in play,
who rises, does the replacement run, what a gate's band is). Harness: the
Daedra runs that set Mode 1 for "Daedra alone" set Walkers 0 and Daedra
1 instead, every other run Walkers 2; one run with all three at 0 (the
mod off: no replacement in the log, nobody rises) and one with Walkers 1
(only the zombies' entries replaced, a killed bandit stays down, a
walker gets up again until its head is off). Sonnet 5.5 high: plain code over
read and tested logic; the risk is a system that starts walkers without
any of these functions (the nights' extra spawns, the noise) - every
place that places a walker read first.

#### 4.24a The onboarding: what the mod does, and the player chooses (Nadi, 2026-11-20: "an onboarding where everything is explained and you choose what goes on"; BUILT 2026-11-20 without the necromancers' page; seen in the game 2026-11-20: whocomes onboard (Choose, Apocalypse, Daedra enemies, Start) and onboardoff (Turn the mod off, Start) PASS through `[Onboarding] TestAnswers`; the boxes in the headset owed)

At the first start a chain of the game's message boxes explains the mod
page by page and takes the player's choice of the three switches (4.24).
The choice goes into the INI and into the save's LINK values at once (the
spawns written anew, as a LINK change of `Mode` does); the chain is not
shown again.

**When:** the first frame in play after a load or a new game with no menu
open - not over the race menu, the inventory or a dialogue, and not over
OBVR's own onboarding (it waits until that box is closed). In a new game
that is the prison cell. Shown once an install: `[Onboarding] Show=1` in
the INI, set to 0 by the plugin once the player has chosen. LINK gets a
switch "Show the onboarding again" (sets `Show=1`; the chain comes at
the next frame in play).

**The pages** (texts as proposed, in-game English; each a box with its
buttons):

1. *OblivionWalkers* - "This mod changes what threatens Cyrodiil. Pick
   what you want. You can change it any time in the mod menu (LINK)."
   Buttons: **Choose** (page 2) / **Just the game's zombies** (Walkers 1,
   the rest off, to page 5) / **Turn the mod off** (all 0, to page 5).
2. *Walkers* - "Walkers are undead that only stay down once their head
   is off. Until then they get up again. They grab and bite, notice you
   slowly, and come to noise. Their blood on you hides you from them.
   Zombies only: the zombies you meet become walkers. Apocalypse:
   walkers everywhere, the dead rise, hordes march on the cities."
   Buttons: **Zombies only** / **Apocalypse** / **No walkers**.
3. *Daedra* - "Out of every open Oblivion gate a Daedra war band marches
   on the nearest city. Close the gate and its bands stop." With walkers
   chosen: "Do they fight the walkers or stand with them?" Buttons:
   **No Daedra** / **Daedra, enemies of the walkers** / **Daedra, allies
   of the walkers**; without walkers: **No Daedra** / **Daedra**.
4. *Necromancers* (only once 4.23 B is built) - "A few rival
   necromancers hold dungeons full of walkers. They send walkers toward
   the cities and take more places. Kill one and refugees move into his
   place." Buttons: **No necromancers** / **Necromancers**.
5. *Your world* - one line a switch, as chosen ("Walkers: zombies only.
   Daedra: none. Necromancers: none."), then "Change it any time in LINK,
   page 'Who comes'." Buttons: **Start** / **Choose again** (page 1).

Read and derived for it:
- The plugin shows the game's message box already: the disguise's offer
  (`Disguise.cpp`, ShowMessageBox 0x00579C10 with its callback, the
  button read at 0x00B09E24). The chain is that, one box after the other.
- The pages' order is pure logic (`OnboardingLogic.h`): which page
  follows which answer, which buttons page 3 has, the summary's lines,
  what is written. Unit flows: every path through the five pages, "Choose
  again", the two shortcuts on page 1, walkers 0 folding page 3.
- Not read yet: how long a message box's text may be, and how many
  buttons the game takes (xOBSE's MessageBoxEx allows ten - the game's
  own limit to be read). A page too long is split in two.
- VR: OBVR shows the game's message boxes; whether the chain reads well
  in the headset is a headset check.

As built 2026-11-20 (OnboardingLogic.h and IniEditLogic.h with
OnboardingLogicTest and IniEditLogicTest; Onboarding.cpp shows the boxes):
- Pages 1, 2, 3 and 5; no necromancers' page and no "Necromancers" line in
  the summary until 4.23 B is built. Since 4.23 B step 3 (2026-11-20):
  page 4 "No necromancers" / "Necromancers" after page 3, the summary's
  "Necromancers: their realms / none", [Necromancers] Mode written with
  the rest; the shortcuts of page 1 leave them off. Page 3 folds to two buttons with
  walkers off ("No Daedra" / "Daedra", the second sets Daedra 1).
- Each page's text is one paragraph that starts with its title and a colon
  ("Walkers: Walkers are undead ..."), no line breaks: whether the game's
  box takes a line feed in its text is not read. Every text is under 400
  characters (the test checks it). The game's own limit for a box's text and
  for the length of a button's label is still not read.
- When: the player has a cell, no menu but the HUD's four (0x3EC, 0x3ED,
  0x3EE, 0x3F2) is in the interface's menu stack, the disguise's box is not
  up, and 5 s of play have passed since the load (0.5 s after an answer for
  the next page). Both waits are guesses for the harness to set. The log says
  once per menu "Onboarding: waiting - the menu NNN is open".
- The disguise's offer waits while an onboarding box is up, and the
  onboarding while the disguise's is (`DisguiseAsking`, `OnboardingBoxUp`).
- Start: the switches go into the running settings and the LINK variables
  `ini_walkers_mode`, `ini_daedra_mode` and `ini_onboarding_show`, the spawns
  are written anew as a LINK change does, and `[Walkers] Mode`, `[Daedra]
  Mode` and `[Onboarding] Show=0` are written into the INI by `SetIniKey`
  (the keys changed in place, a missing key or section added, all else byte
  for byte, the file's line ends). A save made before the choice still holds
  `ini_onboarding_show` 1 and shows the chain once more when loaded.
- LINK: `ini_onboarding_show` ("Show the onboarding again") is index 231,
  header "Onboarding", LINK version 50.
- Logs: "Onboarding: page 2 Walkers shown (..)", "Onboarding: answered 1 -
  Apocalypse", "Onboarding: chosen Walkers 2 Daedra 1, written to the INI".
- Test: `[Onboarding] TestAnswers=1,1,1,0` sends the console's
  `SetButtonPressed N` for the box up, one a second ("Onboarding: test -
  ..."), as harness/disguise.txt does (the disguise's own test mode only
  offers its box; the harness answers it). The wrappers under tools/ put
  `[Onboarding] Show=0` into the live INI (tools/walkers-ini-mode.sh).

Harness: `[Onboarding] TestAnswers=` (INI only) presses the buttons in
order, one a second, as the disguise's test mode does. Two runs - a full
path (Choose, Apocalypse, Daedra enemies, Start: the INI and the log
show Walkers 2, Daedra 1) and "Turn the mod off" (all 0, nobody rises).
The other harness runs need `Show=0` in the live INIs.

Cost: small to medium - the box exists, new are the page logic, the
INI write and a LINK switch. Sonnet 5.5 high: ordinary code on a call
that works today; the risk is the box at the start of a game (it must
not open over the race menu or OBVR's onboarding) and the text length.

### 4.25 Grabbed together: walkers grab people, and many hold at once - `[Grab] People=1`, `MaxHolders=4` (Nadi, 2026-12-01: "neuer toggle default an für alle modi ... greifen sie auch NPCs und player mit dem neuen griff ... nicht nur einer kann festhalten: mehrere ... umso mehr umso schwerer los zu kommen"; designed with Nadi 2026-12-01, BUILT 2026-12-01, harness PASS, headset open)

What: walkers still fight as now, but a landed hit may grab a person as it
grabs the player (4.19), and the bite comes later. More than two walkers can
hold the same victim; the more hold, the harder it is to get free.
Surrounded and grabbed means dead.

**Read and derived:**
- The player is grabbed already (4.19, `ChancePercent=66`, two arms, two
  holders at most). New are people as victims and holders beyond two.
- People: everything for it is listed in 4.23 A point 2 (the hit through
  OnHit, the hold, bite and let-go on the walker, the rooting write, the
  bites as `ModAV2 Health`, the last as `Kill`). A person bitten to death
  rises as any dead person does (the rise, section 2: people rise,
  creatures never). New is a table of held victims in `GrabLogic.h`, with
  its unit flows. Not known: how the hold looks on a person who fights
  back, and whether a person's AI pulls against the flags harder than a
  walker's.
- Far from the player nothing changes: hits and grabs happen only where
  actors are processed, near the player (derived).

**Design:**
1. **The switch.** `[Grab] People=1`, default on, the same in every mode
   (`[Walkers] Mode` 1 and 2; Mode 0 has no walkers). A LINK row under
   Grabbed. Off: only the player is grabbed, as now.
2. **People.** A walker's landed hit on a person grabs by `ChancePercent`.
   The person stands rooted, the holder plays the hold, bites every
   `BiteSeconds`; the last of `BitesToDie` bites kills, and the dead rises.
   The person's own landed blows on a holder count toward `StruggleHits`
   and free them from that holder. Essential people (quest people) are
   bitten but never killed: the last bite lets go and leaves them as the
   engine leaves a beaten essential, down for a moment. No 4.14 infection
   until 4.14 is built.
3. **Many holders.** Up to `MaxHolders` (4) walkers hold one victim. The
   first two take the arms as now, the third and fourth the body. Each
   holder bites on its own clock, and the bites add up toward
   `BitesToDie`, so four holders kill in about one `BiteSeconds`. That is
   the "harder": more holders, faster death.
4. **Getting free.** Each success frees one holder, the longest first, as
   now. Every holder counts double in the crowd factor of the struggle's
   formula (walkers only standing near count as now), so four holders need
   far more presses or shakes than one.
   - Flat: Block presses and blows, as 4.19.
   - VR: shaking an arm frees that arm's holder (4.19). A body holder goes
     by a blow or a shove of the free hand on it (OBVR's 'WGFR'), or by the
     Block presses.
   - OBVR: 'WGRB' gets arm 3 for "body" (count, then reference and arm per
     holder, as now). OBVR's grip IK knows the two forearms; a body holder
     keeps the fixed hold pose without IK. OBVR must accept arm 3 and may
     ignore it. A small OBVR change.

**Pushed back, Nadi's to decide:**
- More than two holders turns back the decision of 2026-10-28 ("no walker
  at the neck"; Saints & Sinners dropped the third holder as too much).
  Mine: do it as Nadi says, but capped at 4 - around one person there is
  room for about four walkers anyway (derived), and the cap keeps the
  per-frame writes small.
- People grabbed by every walker, on by default, makes the apocalypse much
  harder: guards and townsfolk who meet walkers die faster and rise. That
  is the point, but it changes the balance of every mode. Mine: on, as
  Nadi wants; the switch is there for players who find it too hard.
- This settles 4.23 A point 2's open question: people are grabbed by every
  walker, so patient zero's chain needs no grab of its own.

**Cost:**

| Part | Cost | Why |
| --- | --- | --- |
| `GrabLogic.h`: a table of victims, up to `MaxHolders` each, the new crowd weight | small to medium | pure logic, flows unit-testable; the player's two-arm code becomes one case of it |
| `Grab.cpp`: grab, root, bite, kill for people | small | the player's path exists; new is the victim instead of the player |
| Essential people | small | the base flag is read already (section 2) |
| OBVR: arm 3 in 'WGRB', a shove frees a body holder | small | OBVR's change; 'WGFR' exists |
| LINK rows `People`, `MaxHolders` | small | as the other grab rows |
| Harness: a guard grabbed and killed, four walkers on the player | medium | two scenarios with the test grab; the look on a fighting person only in pictures |

Together **medium**. The risk sits in the engine: a person's AI against
the rooting, and a held guard's blows hitting the holder. Opus 5.5 high:
engine unknowns and the OBVR protocol; Sonnet 5.5 would do the pure logic
but may miss the engine side.

The cheapest first step: a harness run with `TestGrabSeconds` turned on a
guard instead of the player - does the guard stand, and does the hold look
like a hold?

**Decided (Nadi, 2026-12-01: "1. ok 2. ok erstmal 3. ok 4. ja, ein schlag
auf einen halter entfernt diesen! aber nur diesen einen 5. ok nein"):**
1. `MaxHolders=4`.
2. The bites of all holders add up, four holders kill in about one
   `BiteSeconds` - for now.
3. Essential people are bitten, never killed; the last bite lets go.
4. Helpers: one landed blow on a holder by anyone but its victim (a guard,
   a companion, the player helping a person) frees that holder at once -
   only that one, the others hold on. The victim's own blows still need
   `StruggleHits` (my reading: a single own blow would make an armed
   guard nearly ungrabbable; Nadi's to change).
5. Only people are grabbed, no creatures (they do not rise).

4.25 is designed in full; nothing open.

**Built 2026-12-01** (Nadi: "go"; `GrabLogic.h`, `Grab.cpp`, `Rise.cpp`,
`LinkLogic.h`):
- `GrabLogic.h`: `Arm::Body`; `ArmFor` takes the arms first, then the body
  while fewer than `MaxHolders` (held to 1..4) hold; refusal `Full`.
  `TryGrab(..., person)` asks `People` for a person, `Enabled` for the
  player - two switches apart. A table of held people (`PeopleGrab`, 8
  victims, each its own `GrabState`), `VictimDone` when nobody holds and the
  bites are forgotten, `PersonBiteOutcome` (damage, kill, or let an essential
  one go), `BlowOnHolder` (own, helper, a walker's: nothing). The struggle's
  crowd counts each holder beyond the first twice
  (`max(near, holders) + holders - 1`).
- Who is grabbed: a living person of a playable race, no walker, not the
  player (`GrabbablePerson`, the rise's own rule of who rises - so a
  Dremora is not grabbed; my reading of point 5).
- 'WGRB' carries the arms' holders only: OBVR's parser refuses more than two
  holders or another arm (`WalkersShake.h` ParseWalkersHolds, read
  2026-12-01). 'WGBT' carries arm 3 for a body holder's bite; OBVR refuses it
  until it takes the 3 (told OBVR 2026-12-01, OBVR put it to Nadi).
- A walker holds one victim at a time, the player or a person.
- LINK: "Walkers grab people" (247) and "Grab: walkers holding at once"
  (248, 1..4) under the header "Grabbed - people and crowds", version 53.
  The CFG passed 128 KB with 249 settings: Rise.cpp's buffer is 256 KB now
  (LinkLogicTest's size check failed first - without it LINK's files would
  not have been written).
- INI only, test switches: `TestGrabHolders` (1..4, the test grab brings that
  many walkers - before the player, right, left, behind) and
  `TestPeopleGrabSeconds` (the nearest walker moved before the person
  nearest the player, grabbing him).
- Tests: `GrabLogicTest` (many holders, the bites adding up, OBVR's message,
  the crowd weight, people, the table, the bite's outcome, the blows, the
  test switches), `LinkLogicTest` (the two rows) - all unit tests PASS.

**Seen in the game** (Linux, headless, god mode, 2026-12-01,
`tools/grab-together-harness.sh`):
- `grab-crowd` (20261201-121302, filmed 121759, both PASS): four walkers
  moved in - "grabbed the right ... 1 hold", "the left ... 2 hold", "the
  body ... 3 hold", "the body ... 4 hold"; presses to break free 8, 10, 12,
  12 (strokes 12, 15, 18, 18); the stick pulled back: "moved 0 units" each
  second; three bites (right arm, body, body), the third "the last", every
  holder let go. The films (rec-*.mp4) show the walkers close around the
  camera in the hold.
- `grab-people` (121420 with the combat AI on; 121605 and filmed 121947
  with `tcai`): AI on - one bite, then the bandit cut his holder down and
  was free ("cut down"). AI off - three bites 4 s apart at the same spot
  (329 -1077 each time), health 190, 152, 114, "it kills", the bandit's
  death with the walker as killer, and 30 s later his rise as a walker.
- **Not seen / open:** whether a fighting person stays rooted (with `tcai`
  he stood still anyway); a helper's blow (the harness cannot aim one; unit
  flows only); an essential person; the look - in the pictures the walker
  stands beside the bandit at about an arm's length, arms raised, not on
  him (the hold pose is made for the player, 4.19); OBVR's body-bite flash.
  In both crowd runs one holder died with no killer named and rose again
  (4.17) - cause not found; the Kill console line on a person returned 0
  though the person died by it.

**Runs redone 2026-12-02** (Nadi on the films: "auf den vids sehe ich aber nix
da die camera nach hinten verläuft ... der npc und walker sind auch viel zu
weit weg ... alles neu"). Cause, read off OBVR.log: the test grab came at
17.5 s, before the marks; the last bite fell at 21.5 s, and the stick, pulled
from 21 s, ran the free player 1400 units off (OBVR's "player at" per mark).
Rooted was right, the films were wrong. Now the scenarios face -x, pitch the
head down, take `BitesToDie=8` (crowd), time the marks to the grab and pull
the stick only while held; the people's test walker stands 62 units beyond
the person, 50 degrees off the camera's line (`BeyondVictim`), retried every
0.5 s so the bandit has not walked off; the hold log names every holder's
distance each second.
- `grab-crowd` 20261202-124747: four holders 49-72 units from the player
  for 8 s, the player "moved 0 units" every second, the stick pull
  included; the films show the hands reaching for the arms in front of the
  camera.
- `grab-people` 20261202-130006: the bandit 170 units before the camera,
  three bites at 97 -1589, killed by the walker. In the pictures the two
  stand nearly on one line from the camera (each eye shows one of them).

Cost as estimated: medium. Headset and Windows not tried.

**Real hits and an essential person, 2026-12-06** (Nadi: "npc harness go").
Until then every people's run had grabbed through the test switch; a
person grabbed by a real hit was seen only in one played game (the Linux
game's log of 2026-12-03 10:32, at Anvil's main gate, a build before 4.26:
14 grabs, three on one guard, 5 bites, a kill, 8 helpers' blows). Two new
scenarios, each run twice in harness slots (Linux, no SteamVR, god mode,
the DLL of 022e838, 56 unit tests PASS):
- `grab-town` (`tools/grab-together-harness.sh town`): eight walkers and
  three Redguard bandits placed 800 units off at Tamriel -47,-7 near Anvil's
  main gate, the combat AI on, no test switch, the grab's defaults; only
  `Enabled=0`, so every grab is a person's.

  | Run | Grabs (people) | Most holders | Body / arms | Bites | Kills | Helper's blow | Own blows | Cut down | Hands out of reach |
  | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
  | `20261206-204446-slot1` | 20 (12) | 2 | 11 / 9 | 12 | 2 | 6 | 0 | 2 | 5 |
  | `20261206-204506-slot2` | 35 (14) | 4 | 21 / 14 | 23 | 4 | 9 | 1 | 3 | 8 |

  Read from the logs: every grab came from a real hit, rolled within 66;
  the victims were the placed bandits, the gate's pool guards and Anvil's
  own people. Four holders on one person (0004F001), three of them biting,
  the third bite the kill. The two bandits bitten to death in run 1 waited
  21-22 s and rose as walkers (the swap); in run 2 two named people stayed
  down for the safeguard (`OnlyGeneric=1`), a generic one rose, a pool guard
  went to its pool. No error line.

  Seen and not as hoped (measured, the cause not read):
  - The hands on a fighting person: the grip's lines read "not laid on - out
    of reach" 39 and 28 times against 9 and 17 "hands on"; where a hand was
    short, by 6.8 and 12.4 units (median), 27.7 and 42.2 at most. 25 of the
    35 grabs of run 2 lunged in, from 43 to 127 units off the shoulder. 5 of 20 and 8 of 35
    holds ended by 4.28's rule (hands out of reach half a second).
  - Rooted: a held person who fights still moves. Between the first grab
    and the last bite or grab of one hold, the person's place moved up to
    107 units (run 1) and 93 (run 2); 12 to 65 in most holds with more than
    one line. Whether his own steps, the holders' lunges or the blows move
    him was not read.
- `grab-essential` (`tools/grab-together-harness.sh essential`): the people's
  test with the bandit's base made essential (`setessential 00069AD1 1`).
  Both runs (`20261206-204526-slot3`, `-204546-slot4`): the grab line ends
  "- essential", two bites "taken some", the third "essential - all let go";
  the test grabbed again half a second later and the bites began at 1 again.
  Once the bites had brought the bandit to 4 to 21 health the next bite put
  him down ("the one it held is down") and he came back at 57 to 60 health;
  no "Death:" line in either run - he never died.

Not run still: a full table (8 people held), the flat game, the headset,
the look of a real fight on film.

### 4.26 A hand on what it holds - `[Grab] HandsOn=1` (Nadi, 2026-12-02 on 4.25's films: "der walker grabt nicht wirkjlich den arm des npcs"; 2026-12-03 on doing it through OBVR's arm solve: "ja soll er aber auch ohne obvr für flat gamer"; BUILT 2026-12-03, unit tests PASS, RUN IN THE GAME 2026-12-03 on a person and on the VR player's body holders; the flat player and the headset open)

**What was wrong.** The hold idle (`WalkersGrabHold.kf`, 4.19) only raises
both hands before the walker's chest. On the VR player OBVR bends the
holder's arm onto the forearm it holds (its `game/WalkerGripLogic.h`); beside
a person, and beside a player played flat, the hands closed on air.

**What it is now.** Walkers solves the arms itself, so it needs no OBVR:
- Every frame, after the actors' animation and before the world is drawn,
  each holder's nearer arm is solved as two bones from its shoulder onto the
  arm it holds (`GripIkLogic.h` `SolveLimb`, OBVR's solver without the
  stretch and the softened reach it has for the player's own arms).
- **A held arm is raised to meet the hand** (`HeldWristPoint`): its wrist
  goes out from its shoulder towards the holder's shoulder, half the way,
  between 0.45 and 0.9 of the arm's length, a quarter of that below the line
  between the shoulders; the walker's wrist then goes 5 units up that
  forearm from the wrist. Why: a walker's shoulder stands about 105 units
  up, a hanging wrist about 62, and its arm is 36 long - it cannot reach a
  hanging forearm from where it stands (derived from the skeleton's
  lengths, OBVR's body check 21.8 + 14.8 units an arm; not measured in the
  game).
- A body holder (4.25's third and fourth) lays its hand on the victim's
  upper arm, on the side it stands on; that arm is not moved. Two on one
  side take places of their own (`BodyGripShare`, `FreeBodyPlace`): the
  first the middle, a second a quarter down from the shoulder, a third
  three quarters. Why: in the crowd run of 11:23 both wrists lay on one
  point.
- The grip eases in and out over 0.25 s by blending the solve's inputs (the
  target from the animation's own wrist, the elbow's way from the
  animation's own elbow), so taking hold and letting go do not snap. The
  weight rises only while the hand reaches: a frame without a weight asks
  whether the hand could be laid on and writes nothing (`GripEntry::reaches`);
  out of reach while held, the grip eases out and comes back from nothing.
  Why: a walker that grabbed from 93 units and lunged in was out of the
  solve's reach for 5 to 10 frames, and its hand came in at full weight
  when it arrived (crowd run 11:42). The ease's time is dropped while
  nobody is held (`GripTimeWaiting`); before, the first grip started at
  full weight.
- **Only turns are written, never places** (`LayArm`, `TurnsFor`): the
  local rotations of the upper arm and the forearm, then one node update
  from the upper arm. Bone lengths come from the bones' locals, composed
  through the nodes between (`FrameUnder`, `BoneLength`). Why: writing the
  forearm's place and reading the lengths back from the world fed on
  itself; the held arm grew to a streak, its wrist 105.5 units from the
  shoulder (run 11:15, 14 of 879 grip frames refused).
- **A skeleton's own nodes between the bones are allowed** (`DepthUnder`,
  up to `kArmMostBetween` = 3): in the player's game the human forearm
  hangs under a node of the skeleton's own ("ReScale ..."), not under the
  upper arm directly. Before, such an arm was "not found".
- Which of its hands: the one whose wrist, as the animation has it, is
  nearer the victim's shoulder; kept for the hold.

**Who lays the hand on** (`GripFor`):

| victim | arm | flat | VR |
| --- | --- | --- | --- |
| a person | left, right | Walkers, the arm raised | Walkers, the arm raised |
| a person | body | Walkers, the upper arm | Walkers, the upper arm |
| the player | left, right | Walkers, the arm raised | OBVR (as before; the controllers' place is OBVR's to know) |
| the player | body | Walkers, the upper arm | Walkers, the upper arm (new: OBVR leaves body holders alone) |

**Reach and lunge.** A hit grabs a person - and the player where Walkers lays
the hand on - only when the walker's nearer shoulder reaches: within
`ReachUnits` (37) of a body holder's point, within `ReachUnits` + 23 (the way
a raised arm comes to meet it, `kHeldArmMeetsUnits`, derived) of the held
arm's shoulder. Farther, up to `LungeUnits` more, it lunges in the units it
lacks plus 15 over `LungeSeconds` (`GrabLunge.cpp`, the same verdict and
pace as the VR forearm's lunge, 4.19); farther still the hit is only a hit.
Before, a person's holder and a flat player's held where they hit. A bone
that does not read: holds where it hit, as before.

**The hook - the first code Walkers changes in the EXE.** The arms have to be
written after the animation, which writes them anew every frame; the tick
(xOBSE's task queue) runs before it. Oblivion 1.2.416 draws the world by one
call, read in the EXE 2026-12-03 (Steam's Oblivion.exe, sha1 42b5268a3dc9...):

    0040D658  E8 D3 F1 FF FF   call 0040C830

in `FUN_0040d4d0` (tes4decomp: `Main.cpp`), OBVR's "ordinary world pass";
0040C830 is the function OBVR detours at its entry, which this call still
reaches, once a frame before OBVR's two eye passes. The place's offset is
turned to a 14-byte thunk (pushad, pushfd, call the step, popfd, popad, jmp
to whatever stood there). The step returns at once while nobody is held.

What the modded game has there, read in the slot's game 2026-12-03 (both in
`~/Projects/OBNG/knowledge/other-plugins-code-patches.md`):
- At 0x0040D658 Blockhead has put a jump, `E9 A3 6B 96 79` (to
  Blockhead.dll + 0x44200: its handler, then the render, then back to
  0x0040D65D). `ReadCall` takes a call (E8) or a jump (E9); the thunk keeps
  every register, the flags and the stack, so it stands before either and
  jumps on to the old target. Before, the hook refused ("no call there").
- At the node update 0x00707370 OBNG has a detour, `E9 FB D0 A0 78 90 90`
  and then the EXE's own bytes. `ReadUpdateNode` reads 16 bytes and accepts
  the EXE's, or a jump followed by nops up to an instruction's end (5, 7,
  11 or 13 bytes in) with the EXE's bytes after it. Before, the first 8
  bytes had to be the EXE's and the hook refused.
- **Written at the first grip, not at the plugin's load** (`GripIkOn`,
  once). A plugin that loads later and writes the same five bytes with a
  target of its own would drop a hook written at load without a word.
Refused, with a log line that names the bytes and nothing changed, when the
place holds neither a call nor a jump, the target is nothing, or the node
update reads as neither of the two.

**Cost.** Per frame and holder: no lookup while its bones are kept (looked up
by name when the hold starts, a reference's 3D is another, or a bone no
longer hangs where it did), two solves and two of the engine's node updates
for a held arm, one each for a body holder. The step times itself and logs
"Grip: the step ran N frames - X us a frame, the worst Y us; A grips laid
on, B not" when the last grip is gone.

Measured 2026-12-03, Linux, harness slot without SteamVR, the step's own
clock (the whole step, once a frame). Not exclusive runs: other sessions'
slot runs ran beside, and the people runs with and without hands ran at
once.

| run | commit | holders with a hand of Walkers' | frames | mean | worst | laid on | not |
| --- | --- | --- | --- | --- | --- | --- | --- |
| people 11:19 | 1f0f571 | 1, a held arm (two arms solved) | 851 | 10.0 us | 802.6 us | 850 | 0 |
| people 11:37 | 1f0f571 + places | 1, a held arm | 866 | 8.2 us | 434.6 us | 865 | 0 |
| crowd 11:42, grab 1 | 1f0f571 + places | 2 body holders | 591 | 5.8 us | 116.1 us | 1180 | 0 |
| crowd 11:42, grab 2 | same | 1 | 772 | 3.4 us | 68.9 us | 771 | 0 |
| crowd 11:42, grab 3 | same | 2 | 593 | 4.7 us | 37.8 us | 1014 | 0 |
| crowd 11:42, grab 4 | same | 2 | 628 | 6.1 us | 52.5 us | 1210 | 10 |
| crowd 11:42, grab 5 | same | 1 | 836 | 3.8 us | 31.4 us | 835 | 0 |
| crowd 11:42, grab 6 | same | 2 | 587 | 7.1 us | 212.3 us | 1079 | 5 |
| crowd 11:42, grab 7 | same | 2 | 692 | 5.2 us | 204.5 us | 974 | 6 |

The frames "not" laid on were a lunging holder still out of reach (88 units
from the point); b02e48e gives such a grip no weight until it reaches. The
single worst frames of the people runs (0.4 to 0.8 ms) are guessed to be a
grip's first frame - the bones looked up by name and two log lines inside
the timed step; not measured apart.

**b02e48e in the game** (2026-12-03, the same scenes on later commits that
carry it). The step counts a frame "not" laid on only while its grip has
weight, so a holder that lunges in without weight adds none:
- people, an arm, 12:38 (2845402, `grab-people/20261203-123802-slot1`):
  835 frames, 10.2 us a frame, the worst 73.5 us; 833 laid on, 0 not; the
  wrist on the point, 0.0 short - the plain grip as before;
- four on the player, 13:03 (3b35819, `grab-crowd/20261203-130304-slot2`):
  a body holder lunging in from 105 units logged "out of reach (weight
  0.00)", and its grab's step counted 0 frames not laid on (2038 laid on).
  Before b02e48e (11:42, above) such a lunge gave 5 to 10 frames not laid
  on a grab. The 6 of that run's last grab were another case: a torso
  holder whose hands had lain on (weight 1.00) and whose shoulder was then
  93 units from its point, past the farthest reach - 4.27's ease-out
  (3b0c3b9) is for it. Why that holder stood so far off was not read.
- With 3b0c3b9 and the collar rule (bfb9145, batch 15:35 to 15:46, 4.27):
  four runs, 0 frames not laid on in any grab.

**What the runs showed** (people 11:37, `HandsOn=1`, the log's report line):
865 grip frames laid on, none refused; the held wrist 26.8 units out from
its shoulder (the arm 36.6 long); the walker's wrist on the point, 0.0
short; the walker's elbow at 21.5 along its upper arm's own x and the
person's at 21.8 - the bones keep their lengths. With `HandsOn=0` in the
same scene the hook is left alone and the hands close on air, as before.
Films: `artifacts/hand-script/grab-people/20261203-113719-slot1` (without),
`.../20261203-113739-slot2` (with), `grab-crowd/20261203-114220-slot2`.
Frame by frame, run 11:19: the grab (`rec-placed`) and the let-go at the
death (`rec-hold-4`) show no pop; the death's own snap is the engine's.

**Switches.** `[Grab] HandsOn=1`, INI only (a fallback switch): 0 keeps the
hold idle's arms and leaves the world render's call alone; read at the
start. The test grabs stand their walker nearer where a hand is laid on
(`TestStandUnits`: 62 as before, 52 for a held arm, 45 for a body holder),
and the people's test takes the arm of the side the walker stands on. The
people's test now places the person itself, 110 units before the player and
facing him (`SpotBefore`, `kTestPersonBeforeUnits`), with the walker a
quarter turn to the side (`kTestPersonSideDegrees`; since 4.27 the key
`TestPersonDegrees`, 90 by default); before, the person
walked off before the test took him and the camera saw the grab from behind.

**Files.** `src/GripIkLogic.h` (pure: the solve, who and where, the held arm,
one arm's plan, the weight, which hand, the table of grips, the places on an
upper arm, the turns, the hook's bytes), `src/GripIk.cpp` (the hook, the
bones, the step), `src/GrabLunge.cpp` (the lunge by a point), `src/Grab.cpp`
(the reach at a hit, the holds handed on each tick, the test's spot),
`src/GrabLogic.h` (`SpotBefore`), `src/Pose.cpp` (the bones' accessors:
`BoneLocal`, `SetBoneLocalTurn`), `tools/grab-together-harness.sh` (in a
slot of its own, `--parallel`: the player's game and its INI are not
touched; `WALKERS_RUNNER_ARGS` for the runner's own switches, e.g.
`--record 2 --record-width 1280 --clothed`; `WALKERS_GRAB_KEYS="HandsOn=0"`
films the same scene without the hands; the run folder and the slot's log
are read from the runner's own report).

**Tests.** `GripIkLogicTest`, `GrabLogicTest` - every flow of the pure part,
with the bytes observed in the game (Blockhead's jump, OBNG's detour) as
cases; all 55 unit tests PASS. The first version's tests were written after
the logic; every fix since was written test first.

**Open.**
- Two hands on one upper arm with places of their own: not seen - in the
  run of 11:42 the two body holders stood on different sides.
- A body holder that stays short: one report "not reached, 8.3 short" with
  the shoulders 49.1 apart. Its reach and lunge are not tuned.
- The walker's hand keeps the hold idle's pose; it lies on the arm, it does
  not close around it, and can hover a little over the forearm.
- The flat player: the harness runs only with OBVR in VR, so the flat
  player's own grip was seen on a person only (the same code, another
  victim). In first person the player's third-person skeleton is the one
  raised (`TESObjectREFR::niNode`); whether that skeleton is animated and
  where its arm lies in first person is not verified.
- VR: whether the body the player sees is the skeleton whose upper arm the
  hand lies on; a body holder lunges in closer than before. Headset.
- A person who fights back, a helper who strikes a holder off, an essential
  person: not run with hands laid on.
- Frame by frame, run 11:37 too (`rec-placed`, `rec-hold-4`, all 143 frames
  each): the grab falls into the fade-in and shows no pop; after the kill
  the held arm goes down over about 18 frames. One thing seen there that is
  not the hands': at the killing bite the person, who had turned towards
  the walker during the hold, faces front again within one frame. The run
  with `HandsOn=0` shows the same turn, so it is older than 4.26; what
  turns him (the engine at the death, or the hold's end) was not read.
- The first run of the day (10:33) showed the person on the ground at the
  first mark; its log was lost to the wrapper's fault and it did not recur.
- The stand and lunge distances (52, 45, the 23, the overshoot 15) are as
  first derived; the runs gave no reason to change them, none was tuned.
- The run's single screenshots (`NN-*-game.png`) show the desktop, not the
  game (the OBVR runner's matter); only the films count.

### 4.27 Hands on the torso - `[Grab] TorsoPercent=50` (Nadi, 2026-12-03 on 4.26's films: "lassen wir walker nun auch nicht nur arme sondern auch torsos grabben"; RUN IN THE GAME 2026-12-03 in the harness: from behind, from the front, four on the player, real hits, the collar rule (batch 4), the ease-out in a tear test (batch 5); the VR torso-holder bug FIXED 2026-12-03, harness red and green; the look in the headset open)

**What was.** A walker took an arm: the arm of the side it stood on, else
the other; only with both arms held did a third and a fourth take "the
body", and since 4.26 that meant one hand on an upper arm. A walker behind
its victim reached round for a forearm.

**What it is now.**
- **Who goes for the torso** (`TorsoGripLogic.h` `StandOf`, `TorsoFirst`): a
  walker behind its victim (within 60 degrees of its back) always; one
  before it (within 45 degrees of its forward) `TorsoPercent` times of 100;
  one beside it takes an arm as before. Up to two hold the torso
  (`kTorsoMostHolders`); a third that wants it takes an arm. With both arms
  held the next takes the torso wherever it stands, as before. `MaxHolders`
  stays 4: two arms, two on the torso.
- **The player is grabbed only by what he sees, in first person** (Nadi,
  2026-12-03: "den player dürfen sie wenn er in 3rd person ist von allen
  richtungen grabben. in 1st person (und damit auch obvr full vr mode) nur
  im sichtfeld also dann whl nur arme torso front"). In third person
  (`PlayerCharacter` +0x588, a byte, 1 in third person; OBVR reads the same)
  every side grabs, as with people. In first person, and so in OBVR's VR,
  only a walker within 60 degrees of the player's heading
  (`SeenByPlayer`, `kFirstPersonViewDegrees`); a hit from beside or behind
  stays a hit, with its damage. So there he is held by the arms and by the
  torso from the front, never from behind. The 60 are chosen, not measured
  (a headset shows about 50 to 55 degrees to a side, a flat 75-degree
  picture 37). The view is taken as the player's heading: OBVR brings the
  body round to the gaze (`PlayerYawForGaze`); how far the head may be off
  the body was not read. People are grabbed from every side as before.
  The test grab's fourth walker stands 28 degrees off a first-person
  player's forward instead of behind him (`TestHolderAngle`).
- **Where the hands go** (`PlanTorso`): before or behind, both hands on the
  shoulders, each on the shoulder of its own side, so no arm crosses the
  other. Beside the victim (one shoulder nearer than the other by more than
  0.8 of the shoulders' width - a holder that found the arm of its side
  taken): one hand on the near shoulder, the other on that upper arm (the
  places of 4.26, `BodyGripShare`). A walker with one arm lays that hand on
  the nearer of the two.
- **The point** (`TorsoPointFor`): 4 units over the shoulder joint, and the
  wrist 4 units back from there towards the holder's own shoulder, so the
  palm lies on the shoulder. Neither is measured.
- **The plan is made once per hold** and kept in the slot: made anew every
  frame, a holder near the line between "beside" and "before" would swap
  its hands from one frame to the next. **Both arms are solved before
  either is written**; a grip whose one hand cannot be laid on has no
  weight (4.26's rule), so one hand never comes in alone and the other
  late.
- The reach at the hit is taken to the shoulder nearer the walker
  (`NearerShoulder`), `ReachUnits` as for a body holder before.
- The message for the flat player whose first holder has the torso names no
  arm: "A walker grabs you! Strike it or mash Block (N)."
- OBVR: a torso holder is arm 3 of 'WGRB', as the body's holders were since
  4.25, and the first holder can be arm 3. Until 2026-12-03 'WGRB' carried
  no torso holder at all; fixed with OBVR's side, see "Bug fixed" at the
  end of 4.27.

**What changes for the player - Nadi's to weigh:**
- In first person and VR a walker beside or behind the player no longer
  grabs him at all: its hits hurt as any hit. Before, every walker's hit
  could grab, whatever its side.
- With `TorsoPercent=50` about half the walkers that come at the player
  from the front take the torso and not an arm. In VR that walker is not
  shaken off (shaking frees an arm's holder); it goes by a blow or a shove
  of a hand ('WGFR') or the Block presses, and both hands stay free for it.
  Fewer arm grabs means less of the forearm grip OBVR shows.
- `TorsoPercent=0` gives the choice of before 4.27; the torso's look (both
  hands on the shoulders) stays.

**Switches.** `[Grab] TorsoPercent=50` (INI; no LINK row yet). Test
switches, INI only: `TestGrabTorso=1` - the test grab's first walker takes
the torso; `TestPersonDegrees=90` - where the people's test stands its
walker, clockwise off the line from the player through the person (0 behind
the person, 90 beside as before, 180 before him). In the harness:
`WALKERS_GRAB_KEYS="TestPersonDegrees=20" tools/grab-together-harness.sh people`.

**Cost.** Per frame and torso holder: four bone reads for the victim's
shoulders and elbows, two solves, two node updates - twice a body holder's
of 4.26 (measured there: 3.4 to 7.1 us a frame for one or two). Not measured
yet for 4.27.

**Files.** `src/TorsoGripLogic.h` (pure: where a walker stands, whether it
goes for the torso, which hand goes where, the points),
`tests/TorsoGripLogicTest.cpp`, `src/GrabLogic.h` (`ArmFor` and `TryGrab`
with the torso first, `BodyHolders`, the message), `src/GripIk.cpp`
(`TorsoSlot`, `ResolveTorso`, `LayTorso`; `LayArm` split into `SolveArm` and
`WriteArm`; the reach), `src/Grab.cpp` (`GoesForTorso` at the hits and the
tests, `TestPersonSpot`), `src/Plugin.cpp` (the keys), `OblivionWalkers.ini`.

**Tests.** `TorsoGripLogicTest` (every flow of the stand, the choice, the
plan and the points), `GrabLogicTest` (the torso first in `ArmFor` and
`TryGrab`, the message); all 56 unit tests PASS.

**What the runs showed (2026-12-03, harness slots, Linux, no SteamVR, god
mode; films on the page of 4.26).** Three batches, 12:38 to 13:50, each run
beside other sessions' runs, the machine swapping - no timing here is an
exclusive measurement.

- The torso is taken from behind and from the front, by the test and by a
  real hit that lunges in; the bites and the kill go on as with an arm.
- OBVR's VR reads as first person at +0x588: the test put its fourth walker
  before the player.
- The view rule in a run of real hits (13:07): a walker 73 degrees off the
  view hit the player and did not grab, 20 log lines (the line's limit);
  walkers within 60 degrees grabbed.
- A walker's arm is about 36 units long. Standing 38 off, it reaches both
  shoulders only when nearly square to its victim: 22 degrees off the line
  the far hand was 0.7 to 2.2 units short, 50 degrees off 12.5 to 13.0. So
  (bfb9145) a hand that cannot reach its shoulder goes along the line of the
  shoulders towards the neck, as far as the arm reaches
  (`ShoulderTopWithin`); the run after it, 50 degrees off behind: both hands
  "reached, 0.0 short".
- The reach at the hit was taken to the nearer shoulder; it is the farther
  hand's way now, and the lunge goes to the middle between the shoulders
  (3b35819).
- The test's torso holder stood 45 units off and both hands were 9 to 10
  short; it stands at 38 (3b35819).
- Four test walkers on a first-person player: at 0 and 28 degrees two stood
  in each other and one ended 92 units off; they stand at -22, 50, -50 and
  22 (3b35819). In the run after it both torso holders reached both
  shoulders, 1154 grips laid on, none not.
- A holder torn 90 units away was left to its animation within one frame
  (refused at weight 1.00). The arm is now still written past the farthest
  reach and eases out with the falling weight (3b0c3b9) - seen in batch
  5's tear test (below).

| Run | Commit | Frames | Mean a frame | Worst frame | Laid on | Not |
| --- | --- | --- | --- | --- | --- | --- |
| a person, an arm from behind (`TorsoPercent=0`) | 3b35819 | 851 | 8.2 us | 34.3 us | 849 | 0 |
| a person, the torso from behind | bfb9145 | 802 | 7.5 us | 134.1 us | 800 | 0 |
| a person, the torso from the front | 3b35819 | 879 | 6.2 us | 26.6 us | 877 | 0 |
| four on the player, two on the torso, first grab | 3b35819 | 579 | 13.4 us | 63.3 us | 1154 | 0 |
| four on the player, the last grab of that run | 3b35819 | 542 | 18.9 us | 1120.3 us | 1074 | 6 |
| the player, real hits | 3b35819 | 850 | 14.5 us | 244.2 us | 1689 | 0 |

A torso holder is two arms, so two grips a frame for it. The 6 frames not
laid on in the run's last grab were a torso holder whose hands had lain on
(weight 1.00) and whose shoulder then stood 93 units from its point, past
the farthest reach - the case 3b0c3b9 eases out; why it stood so far off was
not read. The 1.1 ms frame came in the same grab with the machine out of
memory; whether the load made it was not looked into.

**Batch 4 (15:35 to 15:46, bfb9145: the collar rule and the ease-out), one
run at a time** - the four runs stopped at 13:55 for want of memory:
- Four on the player, two on the torso from the front
  (`grab-crowd/20261203-153603-slot1`, `TestGrabTorso=1`): 19 of 26 hands
  reached their point, the rest 1.8 to 10.2 units short, on average 1.5
  short. The same scene on 3b35819 (13:03): 22 of 34 reached, up to 23.9
  short, on average 3.5. The shortfalls left: in two of the four test
  grabs (all four hands 3.6 to 8.9 in one, one hand 1.9 in the other),
  which stand their walkers the same way each time - what differs between
  them (the VR body, the holder's idle) was not read; and at two of five
  real hits that lunged in (10.2 from 90 units, 1.8).
- Four on the player by default (`grab-crowd/20261203-154100-slot1`): 16 of
  18 hands reached, the others 0.8 short and 0.6 folded past; the third
  holder with both arms taken lays one hand on a shoulder and one on that
  upper arm ("beside it"), as planned.
- A person, the walker set 40 degrees off his front (`TestPersonDegrees=140`,
  `grab-people/20261203-153832-slot1`): the hands found the walker beside
  him - the left on his left shoulder, the right on that upper arm, both
  reached. The run of 12:58 with the same switch had it before him (both
  shoulders, 5.9 and 5.1 short): the grab's stand (within 45 degrees is
  before) and the hands' plan (a shoulder nearer by 0.8 of their width is
  beside, about 55 degrees off) are two rules, and a walker near 45 degrees
  can fall to either side of the second.
- A person, an arm from beside (default, `grab-people/20261203-154316-slot1`):
  as 4.26, the wrist on the point, 0.0 short.
- Every grab of the four runs: 0 frames not laid on. So no hand went past
  the farthest reach, and the ease-out of 3b0c3b9 was not seen.

| Run (batch 4) | Frames | Mean a frame | Worst frame | Laid on | Not |
| --- | --- | --- | --- | --- | --- |
| four on the player, two on the torso, test grab 1 | 584 | 11.2 us | 60.6 us | 1164 | 0 |
| the same run, its other six grabs (three tests, real hits) | 572 to 857 | 6.9 to 10.5 us | 36.4 to 107.4 us | 569 to 1368 | 0 |
| four on the player by default, six grabs | 588 to 811 | 5.1 to 10.6 us | 23.0 to 765.3 us | 701 to 1201 | 0 |
| a person, the walker 40 degrees off his front | 874 | 7.2 us | 31.2 us | 872 | 0 |
| a person, an arm from beside | 881 | 5.5 us | 35.4 us | 879 | 0 |

The test's immediate let-go (13:47, below in "Open" before): the people's
test had grabbed just after the placing, twice in 17 runs of the day (11:01,
13:47), the hold not played, the hold ended the same frame. Guessed: the
person or the walker not in the world yet. The test waits for both now
(88bb4c0) and logs when it waits.

**Batch 5 (15:54 to 16:05, 40f46d8: 88bb4c0 and the tear test), one run at
a time:**
- A person, the walker 20 degrees off his front (`TestPersonDegrees=160`,
  `grab-people/20261203-155403-slot1`): grabbed at the test's first try,
  the hold played; no "not in the world yet" line - 88bb4c0's wait was not
  needed in this run, so whether it ends the immediate let-go is still
  unproven. Both shoulders: the left hand reached, the right 4.9 short
  (12:58, 40 degrees off his front on 3b35819: 5.9 and 5.1 short).
- The tear test (`TestPersonDegrees=50`, `TestTearSeconds=3`,
  `grab-people/20261203-155722-slot1`): 3 s into the hold the walker was
  moved 150 units off; its shoulders then stood 147.2 and 138.4 units from
  their points, past the farthest reach (2.5 arms, about 90). The log:
  "hand not laid on - out of reach (weight 1.00)", then 19 frames with
  weight and not laid on (the ease-out), 215 laid on before. In the film
  (`rec-grab-1.mp4`, the move at frame 37 of 72 fps) the arm that pointed at
  the bandit comes back to the hold idle's pose over frames 37 to 56, about
  0.26 s: the walker's part of the picture changes by 0.4 to 2.6 grey levels
  a frame (mean of the pixels' differences), no frame standing out, against
  4.9 for the frame of the move itself.
- Red, the same scenario on 40f46d8 with 3b0c3b9 reverted (a scratch
  worktree, `grab-people/20261203-160301-slot1-red-ease`): the log alike -
  "out of reach (weight 1.00)", 214 laid on, 18 not (the weight falls the
  same way; the arm is no longer written). In the film (`rec-grab-1.mp4`,
  the move at frame 35) the arm stands in the animation's pose already in
  the frame of the move: it left its grip within that one frame. Then 6
  frames of 2.2 to 3.0 (the animation lowering the arm), then 0.1 to 0.4.
  Green keeps the arm on its line for 2 frames (0.6, 0.4) and brings it back
  over 19. The test moves the walker within one frame, so red's snap falls
  into the frame of the move; a holder pushed off over several frames would
  show it on its own - derived, not filmed. After the ease-out green's
  walker sways on at about 1.5 a frame and red's stands (0.1 to 0.4): the
  hold idle in another phase (later in the hold both walkers show the same
  poses); nothing is written at no weight (`PlanGrip`: "no weight").
  The page with both films, the strip and the curve: Artifact
  f77e5323-a51c-472c-bd10-3ca494595a6c (version 1796310719-7994).
- At the grab of the tear runs, 50 degrees off the line behind him: the
  left reached, the right 7.0 and 7.4 short (13:47 on bfb9145: both
  reached, its grab at the test's second try). The value is the one of the
  first frame at weight 1.00 only.
- Seen in the tear run: the walker 150 units off still bit three times and
  killed. The hold lets go only past `TearFreeDistance` (1000, Nadi
  2026-10-30: walking off frees no one); with the hands eased out it holds
  and bites with nothing laid on. In play a holder stood 93 units off once
  (13:03, cause not read). Nadi's to decide: let go when the hands stay past
  their reach (small: a pure rule, the tick, the tear test shows it), or
  step back in, or leave it. Decided 2026-12-03: it lets go (4.28).

| Run (batch 5) | Frames | Mean a frame | Worst frame | Laid on | Not |
| --- | --- | --- | --- | --- | --- |
| a person, the walker 20 degrees off his front | 883 | 4.5 us | 28.0 us | 881 | 0 |
| the tear: 50 degrees behind, moved off 150 units at 3 s | 864 | 2.1 us | 25.9 us | 215 | 19 |
| the same with 3b0c3b9 reverted (red) | 864 | 2.1 us | 28.3 us | 214 | 18 |

The ease-out costs nothing measurable: 2.1 us a frame both ways (not
exclusive runs).

**Open:**
- 88bb4c0 (the test waits for the world): run, but its wait not needed in
  batch 5 - whether it ends the immediate let-go is not proven;
- a holder past its reach keeps holding and biting (above) - decided
  2026-12-03 (Nadi: it lets go after half a second) and built, 4.28;
- the shortfalls left in test grabs: two of four on the player in batch 4,
  in batch 5 4.9 from the front and 7.0, 7.4 from behind - cause not read;
  each value is the first frame at weight 1.00 only;
- a holder pushed off over several frames: the ease-out not filmed (the
  tear test moves the walker within one frame);
- the hand's pose: it keeps the hold idle's and does not close;
- two torso holders, one before and one behind: their hands share the two
  shoulders - not run;
- the bite: the holder's head goes forward with its hands on the shoulders -
  not looked at frame by frame;
- the flat player and the headset, as 4.26; in VR how a torso holder
  feels: the stick locked with no call, the red flash at its bite (the
  harness shows the lock and the log, not the look);
- the balance of `TorsoPercent=50` in VR (above);
- the view rule: how the 60 degrees feel against the headset's picture, and
  the head turned away from the body (the view is the body's heading).

**Bug fixed 2026-12-03: in VR a torso holder did not root the player**
(found reading the code for Nadi's question whether the grab works
everywhere; not reported by a player).
- Why (read): `GrabMessage` (GrabLogic.h) put only the arms' holders into
  'WGRB' (`HasForearm`), because OBVR's `ParseWalkersHolds` (OBVR
  src/vr/WalkersShake.h) refused any arm but 1 and 2 and would have dropped
  the whole message. Its comment "a body holder is never alone, the arms are
  taken first" stopped being true with this section's torso-first rule.
  OBVR locks the stick only while 'WGRB' names a holder (`WalkLocked`);
  Walkers' movement flags do not reach OBVR's own walking.
- First seen (measured): `grab-crowd/20261203-130743-slot4` - Walkers
  "FF000F92 holds the player's body ... 1 hold", OBVR "Walkers: 0
  holder(s)".
- Red (measured): `harness/grab-torso.txt` through
  `tools/grab-together-harness.sh torso` - one walker takes the torso, the
  stick is pulled back for 2 s. `grab-torso/20261203-182212-slot2`, FAIL,
  with the game's OBVR (main 0233be8e, sha256 b245f158) and Walkers main
  800815f (the DLL's md5 9efbb858, as in the game). OBVR read "Walkers: 0
  holder(s)" and refused each of the 16 bites ("a 'WGBT' message of 16
  bytes refused"). With the stick pulled the player walked 105 units in a
  second while Walkers called them rooted; the holder stayed 150 units away
  and bit on from there.
- The fix, both sides. OBVR (9f7289c5) takes arm 3 and up to four holders,
  so `WalkLocked` counts them; a torso holder gets no shake call, no
  strokes and no jolt, and its bite flashes red. OBVR's hello 'WGVR' got a
  second word, bit 0 = it takes torso holders. Walkers (82ae806) reads it
  (`ObvrTakesBodyOf`) and only then puts torso holders into 'WGRB'
  (`GrabMessage(..., bodyToo)`). An older OBVR sends one word and still
  gets the arms only; an older Walkers reads the hello's first word only.
- Green (measured): the same scenario with both builds (OBVR sha256
  b309a73b, Walkers 144baa0f), `grab-torso/20261203-182838-slot2`, PASS.
  Walkers "OBVR says the player plays in VR ...; it takes the torso's
  holders"; OBVR "Walkers: 1 holder(s) - left arm 00000000, right arm
  00000000, body FF000F8A" and "held - the stick does not walk" at the pull;
  Walkers "the player rooted moved 0 units" each second through the pull,
  the holder 46 units away; OBVR "a bite at the torso - N of 8" for each of
  the 19 bites. One later line read 9 units: the second before a re-grab,
  after the script had ended and with the stick at rest; what moved the
  player then was not looked into. The films of both runs (the walker
  close in green, gone off in red) are on 4.27's page.
- Tests: GrabLogicTest "To OBVR: the torso's holders" (3 checks red with
  the old message rule, green after); OBVR's walkers_shake_test (8 checks
  red with the old parsers, green after).
- Not affected: the flat player (rooted by the movement flags), people.
- Still open: the headset (above).

### 4.28 Out of reach: a person's holder lets go (Nadi, 2026-12-03, asked whether a walker torn off a person should let go once its hands have not got there for half a second: "ja"; BUILT 2026-12-03, unit tests PASS, RUN IN THE GAME 2026-12-03 in the tear test; the headset open)

**Why.** 4.27's tear test (batch 5): the walker moved 150 units off the
bandit it held bit on three times and killed him, its hands eased out. The
hold let go only past `TearFreeDistance` (1000).

**The rule.**
- A walker holding a person lets go when its hands stay out of reach of
  that person for half a second in one stretch (`kOutOfReachLetGoSeconds`,
  GrabLogic.h). The let-go plays as for every other reason; the log says
  "its hands out of reach".
- Out of reach is the hand's own verdict, the one the ease-out already acts
  on (4.26, 4.27: `GripPlan::tooFar`): the point it holds lies past the
  farthest reach, 2.5 arms from its shoulder (about 90 units); for a torso
  holder, either hand. Short of that - a hand some units short, an arm
  pointing straight at the grip - it holds on. The arm eases out over about
  0.26 s (batch 5), so the walker lets go about a quarter second after its
  hands came down.
- Back in reach for one frame, the half second starts anew.
- Cut down, gone or torn free (`TearFreeDistance`) come first.
- A person's holders only. The player's hold stays as 4.19 has it: walking
  off - VR's room, a shove - frees no one (Nadi, 2026-10-30); only
  `TearFreeDistance` lets go there. The player's holder views never carry
  the verdict.
- Only with hands laid on (`HandsOn=1` and the hook in, 4.26). Without them
  there is no verdict, and nothing changes.
- No setting, as the farthest reach has none: the half second is Nadi's
  number, nothing a player tunes (a setting would be LINK's too, AGENTS.md).

**Where it is decided.** GripIk.cpp's step before the world is drawn keeps
each grip's verdict of that frame in its entry (`GripEntry::outOfReach`, set
from `LayOn`: `LayTorso`, and `LayArm`'s `tooFar` for the walker's arm; the
held arm raised to meet the hand decides nothing). The tick asks for each
person's holder (`GripOutOfReach(holder, victim)`: a look through the grip
table's 36 entries that stops at the holder's), and `StepGrab` keeps the time
(`Holder::outOfReachSeconds`) and lets go (`LetGo::OutOfReach`).

**Cost.** Per frame, for each person's holder, one look through at most 36
entries - derived, not measured on its own; the grip step's own cost is in
the table below.

**Unit tests.** Red - the headers copied without the rule (and the table
without its reset and the victim's check): 8 checks of GrabLogicTest and 2
of GripIkLogicTest fail. Green: both PASS, all 56 tests PASS.
- GrabLogicTest "Out of reach (4.28)": 0.3 s out of reach: held; back in
  reach for a frame: the time starts anew; 0.3 s out again (0.6 s in all,
  not in one stretch): held; 0.2 s more: it lets go (`OutOfReach`, its arm
  named); at 72 frames a second it lets go at the 36th or 37th frame; a bite
  due in that half second does not come; of two holders only the one out of
  reach lets go, the other bites on; 10 units apart but out of reach: it
  lets go; 150 units apart, in reach (the player's hold): held, and it
  bites; cut down, torn free and gone come first; a new holder starts at
  nothing in the slot of one that was out of reach. "Letting go" and "The
  messages": its words "its hands out of reach", nothing said on the screen.
- GripIkLogicTest "Out of reach (4.28)": a new grip is not out of reach;
  the verdict counts for its own victim only; another holder or a walker
  with no grip: no; the same hold named again keeps it until a frame finds
  anew; the same walker on another victim: reset; let go and eased out: no
  verdict left.

**In the game.** The tear test as in 4.27's batch 5 (`TestPersonDegrees=50`,
`TestTearSeconds=3`; the people scenario's `TestPeopleGrabSeconds=0.5`):
- Before, `grab-people/20261203-155722-slot1` (batch 5's run on 40f46d8,
  the hold as on main eb0f067): 1 grab, 1 tear, then 3 bites from 150
  units; the third killed the bandit ("lets go - the one it held is down").
- After, `grab-people/20261203-172833-slot4` (branch out-of-reach-1203, DLL
  5e19c62c): 52 grabs, 51 tears, 51 let-gos "its hands out of reach", 0
  bites; the bandit stands to the end. The test grabs again half a second
  after each let-go (`TestPeopleGrabSeconds=0.5`), so the run is one cycle
  after another: grabbed, held 3 s, torn off, let go, grabbed again. The
  grip step's lines (20 of the 51 cycles, its line budget) give a cycle's
  frames: 213 laid on (median; 3.0 s at 72 fps), 18 easing out, and 38
  (median; 27 to 39) from the tear to the grip's end - about 0.53 s at 72
  fps: the half second, the verdict a frame late, and the frame the entry
  goes.
- The films (right eye, 1280 wide; the after run went beside two of OBVR's
  slot runs, so grab-0, grab-1, hold-2 and bite-1 came out short, 15 to 42
  frames): before, the torn walker stands off with its arms raised for the
  rest of the hold, and at hold-4 the bandit falls; after, at hold-1 it
  lets go, the test sets it back beside the bandit, and it grabs again.
  The page with both runs' films side by side and two strips: Artifact
  f77e5323-a51c-472c-bd10-3ca494595a6c (version 1796315966-39e8), its
  first part.

| Run | Cycles | Frames a cycle | Mean a frame | Worst frame | Laid on | Not |
| --- | --- | --- | --- | --- | --- | --- |
| before: batch 5's tear | 1 | 864 | 2.1 us | 25.9 us | 215 | 19 |
| after: 20 of 51 cycles, median (range) | 20 | 251 (212 to 254) | 7.6 us (5.2 to 10.6) | 40.4 us (25.5 to 307.3) | 213 (179 to 215) | 18 (15 to 19) |

The means do not compare: 630 of batch 5's 864 frames only asked about a
grip with no weight, which costs little; here 213 of 251 had the hands laid
on (batch 5's front run, laid on throughout: 4.5 us a frame). The after run
went beside two other slot runs. The rule's own work - two flags in the
grip step, one look in the table in the tick - was not measured on its own.

**Open:**
- a person knocked down while held: the shoulders low, the hands may be out
  of reach, and the walker then lets go after half a second - by the rule,
  not run;
- the lunge past the farthest reach (about 0.13 s at most) is derived from
  `LungeTime` and its easing, not measured;
- a holder pushed off over several frames: not filmed (the tear test moves
  it within one frame);
- the headset.

### 4.29 Held means held: a person stays where it was grabbed (Nadi, 2026-12-07 on the town runs of 4.25: "wenn der griff daneben geht dann ist der auch failed . und 100 einheiten weiter weg wäre auch schlecht"; the cause MEASURED 2026-12-07; the fix not built - a pin in the tick was tried and dropped)

**The trace.** `[Grab] TraceHeld=1` (new, INI only, off by default): every tick
a held person moved half a unit or more - the step, its AI's movement flags
as they stand before the tick clears them, its animation action (high
process +0x1F4, `sAnimAction` in tes4decomp), its knock state, each holder's
distance and whether it lunges - and every hit on or by a held person.

**Measured** (`grab-town/20261207-101144-slot1`, the DLL with the trace and
nothing else changed; a second run died at the cell change without a crash
log, a third one's log was lost because the wrapper was edited while it ran):
- 23 holds of a person. The person's farthest point from where the hold took
  it: median 40 units, worst 143; 20 of the 23 over 20 units.
- Of the 1396 units moved while held, by what went on in that tick: 30 %
  while a holder lunged in; 26 % with the AI's step flags set again - 0x0101
  (walk forward) or 0x0201 (run forward) in 170 of 524 traced ticks, though
  the tick before had cleared them; the rest with no step asked for: the
  speed the person had at the grab, dying out over about 0.7 s (25 to 40
  units), a stagger from another walker's blow (51 ticks, up to about 70
  units, 8.7 in one tick), a bow drawn.
- The holder stays where its lunge put it. The gap grows from about 55 to
  80-130 units within a second, the hands no longer reach, and 4.28 lets go:
  7 of 31 let-gos.
- So the misses and the drift are one fault. The flags cleared in xOBSE's
  tick root the player (4.25: "moved 0 units") but not a person: its AI
  writes them again inside its own update, before it moves (derived from the
  trace and OBNG's actor-frame-map), and what moves it without a step - the
  slide, the stagger - never reads them. Written up for OBNG in
  `knowledge/combat-ai-and-blocking.md` (OBNG a6ef3ba).

**Tried and dropped: the person put back on its spot every tick**
(`DirectSetPos` to where the hold took it, from the first tick held; left to
the engine while knocked down). Runs `grab-town/20261207-101921-slot3`,
`-101936-slot4`, and the new `grab-fight` without (`20261207-101851-slot1`,
`HoldInPlace=0`) and with it (`-101906-slot2`), filmed:
- The numbers went the right way: the farthest point median 3.3 and 3.5
  units (one tick's step before it is put back), 0 and 1 holds over 20
  units; hands out of reach 1 of 33 and 0 of 47 let-gos.
- But it fights the engine. In `grab-fight` the bandit, attacking, was found
  6 to 7 units off his spot at every tick and put back at every tick;
  without the pin he stood still (no tick over half a unit). In the films,
  frames changing more than 0.1 % against the one before: 40 to 73 a 2 s
  film from hold-2 on with the pin, 0 to 22 without (OBVR's
  `tools/film-flicker.py`). A person who shakes is no fix (the no-flicker
  rule). Each SetPos also updates the whole skeleton, per person per frame
  (not measured). The code was taken out again; nothing of it is in the DLL.

**What would fix it** (derived, not built):
- At the root: the held person's own movement stopped where it is made - in
  the actor's update, after its AI, before its movement: no step, no slide,
  no stagger's travel, while collision still pushes. A hook of Walkers' own
  into the actor's movement step; which call in `Actor::Update` moves the
  controller is not mapped (OBNG's actor-frame-map: open). OBVR reroutes the
  flag setters for its slow approach, so the hook must not sit there.
  Medium to large: engine reading first, then the hook, the trace's runs red
  and green, a film.
- Cheaper and weaker: the same pin, but in the world render's call (4.26's
  hook), after the movement and before the picture, so the drawn person
  stands still; its AI's steps would still play as legs walking on the
  spot, and the engine would still push against it every frame. Small to
  medium.

**Also new:** `harness/grab-fight.txt` (`tools/grab-together-harness.sh
fight`): the bandit held while he fights, traced. Without a fix he stood
still in it - a lone walker in the testing hall does not make him drift -
so it shows a held person fighting, not the drift; the town shows that.

**Open:** the fix; the holders (they stand where the lunge put them, their
flags cleared the same way - not traced); 8 people held at once; flat; the
headset.

### 4.30 The swing that grabs ends at its hit (Nadi, 2026-12-07: "wenn er trifft und der würfel passt dann lassen wir am ende wenn der hit kam die anim stoppen und der grab ist an"; BUILT 2026-12-08, unit tests PASS, seen in the log of the town runs; not looked at in a film or the headset)

Read first (pyffi, Oblivion - Meshes.bsa; the walkers' KFFZ lists in the ESP): only one of the zombie's attacks
is a lunge - HandToHandAttackForwardPower carries it 123 units forward by its hit at 0.83 s, 139 by its end.
Every other swing stands in place and leans 3 to 13 units at the hit. So the hit is no contact, and the short
lunge of 4.26 stays for the gap that is left.

When a walker's landed hit grabs (a person or the player), its swing is cut right there and the hold takes
over: `CutSwing` (`src/GrabSwing.cpp`) is the engine's own `Actor::StopAttack` (0x005F8460) with an ease -
`Animation::ClearGroup` (0x00470FC0) on the right and left arm's sections over 0.2 s (`kSwingEaseOutSeconds`,
not tuned), then the process's action set to none. The grab's line says "its swing cut, action N".
`[Grab] TraceHeld=1` now also writes each holder's tick (its action, its right arm's group, its idle).

Seen 2026-12-08 in `grab-town` (three runs): 100 of 102 grabs "its swing cut" (two had no swing going), all
runs PASS. **Not checked:** how the cut looks (no film), the player's grab, the headset.

**Noted, not fixed:** `PlayIdle` (Grab.cpp) skips re-queueing when Animation +0x24 equals the idle; by
tes4decomp's layout +0x24 is a sound bone, the playing idle is the AnimIdle at +0xCC. If so the hold is
queued anew every second. Derived, not measured.

### 4.31 Held means held, built two ways - `[Grab] HoldMode=1` (Nadi, 2026-12-07 "go A", 2026-12-08: "bau mal beide mit schalter damit ich ingame umschalten und beide testen kann"; BUILT 2026-12-08, harness PASS for both; the look in the game is Nadi's to compare)

`HoldMode` (INI and LINK "Grab: how held people stay put", version 54, read live): **1** the engine way,
**2** the picture way, **0** as before 4.31. `src/GrabHold.cpp`, decisions in `src/GrabHoldLogic.h`.

- **1, in the engine.** Two places of the EXE, each taken only if it still reads as the engine's own, at the
  first held person: Character's vtable slot of `Actor::Move` (0x00A6FE50, holding 0x005EFAE0) and
  `HighProcess::Update`'s last call of `Actor::PickAnimations` (0x0063AD74 -> 0x005FCAB0). A held person's
  step flags are cleared before its animation is picked; in Move its own step is zeroed, and what the
  controller still gave way is taken back right there (`DirectSetPos` to the spot the hold took it on).
- **2, before the picture.** In the world render's hook (4.26), before the hands are laid on: a held person
  more than half a unit off its spot is put back. Its AI's steps are not touched.
- One knocked down is left to the engine in both.

**Measured 2026-12-08** (`grab-town`, one run a mode, `TraceHeld=1`; the "Hold: ... let go" lines):

| mode | holds | farthest from the spot, median / worst | holds over 20 units | let-gos "hands out of reach" |
| --- | --- | --- | --- | --- |
| 0 (`20261208-121817-slot1`) | 25 | 41.3 / 131.2 | 20 | 8 of 38 |
| 1 (`20261208-122624-slot1`) | 25 | 0.5 / 0.5 | 0 | 0 of 41 |
| 2 (`20261208-121857-slot3`) | 13 | 0.5 / 0.5 | 0 | 0 of 21 |

**What 4.29 had wrong.** Zeroing the person's own step alone did not hold it (`20261208-122250-slot1`:
farthest still 16 to 105 units, all of it moved inside the engine's Move with the step at zero and the flags
clear). So most of the drift is the character controller giving way to the walkers pressing on it, not the
AI's steps; the pick's hook found step flags to clear in only a few holds. Mode 1 therefore takes that push
back inside Move - 9 to 184 units a hold, well under a unit a tick.

**Not checked:** how either looks (no film; whether mode 1 shakes as 4.29's tick pin did, whether mode 2's
legs walk), the cost per frame, the player near a held person, flat, the headset.

## State-change audit (2026-11-28)

A code read against the rule set "State changes without glitches or side effects" (claude-md-state-changes.md): every visible state change happens as specified, nothing visible, empty or in a wrong state for even a frame, prepare before show, side effects set and fully reset, robust input. Nothing was built or run; each finding says whether it was read in the code, derived from it, or guessed.

| # | Transition | Rule | What happens | Evidence | Label | Suggested fix |
|---|---|---|---|---|---|---|
| 1 | A walker's box opens (onboarding page, disguise dialog) | Side effects: global state | `Ask()` writes the game's shared message-box globals (button pressed = 0xFF, script ref = 0) before showing its box. A script's own `MessageBox` answered a moment earlier and not yet read by `GetButtonPressed` (quest scripts poll every few seconds) loses its answer. While the plugin's box is marked up, `PollAnswer` also takes any answer from those globals and clears it. | `src/Onboarding.cpp:77-78`, `:176-183`; `src/Disguise.cpp:148-149`, `:163-169` | read (the writes); guessed (a script's answer pending at that moment) | Ask only when the button global already reads 0xFF and no script ref is set; leave the globals alone otherwise. |
| 2 | The disguise dialog opens | Prepare-then-show; one element at a time | The onboarding waits until no menu is open (`OpenMenu`); the disguise dialog does not. It opens the frame after a sneaking activation of a dead walker, which is the same activation that opens the corpse's inventory. The box can come up over, or race with, the container menu. | `src/Disguise.cpp:256-259` against `src/Onboarding.cpp:243-245`; `src/DisguiseLogic.h:53-56` | derived; guessed (that the container opens on that activation, e.g. with NoLoot) | Hold `g_offerDue` until `OpenMenu()` answers no menu, as the onboarding does. |
| 3 | A save is loaded while the blood disguise is on in it | Side effects fully reset | `ResetDisguise` forces the "on" flags and calls `Show(false)` inside xOBSE's load callback, not at the next frame as its comment says. `Show` marks the blood shader and the ability as off whether or not the console line was accepted, so a refused `StopMagicShaderVisuals` or `RemoveSpell` is never tried again and the save's blood or ability stays on the player. | `src/Disguise.cpp:285-291`, `:104-105`, `:112-113` | read (flags set regardless of the answer); guessed (the console refusing during the load callback) | Keep the flags as they were when `Say` returns false and retry in `StepDisguiseInGame`; or do the reset there, as the comment says. |
| 4 | A save is loaded while a walker holds the player | Side effects fully reset (other mods' state) | `ResetGrabInGame` empties the grab state but sends no `SendState`, so OBVR is not told the arms are free. Every other release path sends it. | `src/Grab.cpp:822-843` against `:547-554`, `:236-243` | read; guessed (that OBVR keeps its held-arm state over a load) | Call `SendState()` at the end of `ResetGrabInGame`. |
| 5 | A save is loaded while the red sky is forced | Side effects fully reset | `ResetMarchWeather` forgets `forced` and the weather from before without `ReleaseWeatherOverride`. If the override survives the load, the next save keeps the red sky and nothing lets it go. | `src/MarchWeather.cpp:124-129`; force at `:94-98` | read; guessed (that the sky's override survives a load) | On load, release the override once when the state said forced, then reset. |
| 6 | Guards sent out to a gate | No pop-in; old state stays until new is ready | A dead pool guard is sent "wherever it fell": `Enable` and `MoveTo` this step, `Resurrect 0` and `ResetHealth` only in the next step. The body moves from where it fell, lies dead at the gate for at least a frame, then stands up without the get-up. Recalled guards are `Disable`d where they stand, with no check whether the player sees them. | `src/GuardLogic.h:255-271`, `:293-301`; `src/Horde.cpp:547-548`, `:566-570`, `:434-443` | derived | Raise and heal before the `Enable`/`MoveTo` (or keep it disabled until raised); recall only out of the player's sight. |
| 7 | A refugee place's quest stage is told | No hitch at a state change | Stage 20 opens the quest box with a 43-44 ms frame, often in the first seconds of a fight. Known and decided as A (left as is). | this spec, D2 | read | Option B of D2, when it is taken up. |
| 8 | A risen person's look changes (clone path, `[Rise] AsCreature=0`) | No visible swap | The 3D is rebuilt from the clone (`Update3D`) `LookAfterSeconds` (3 s) after the get-up, in front of the player. Off by default (`AsCreature=1`). | `src/RiseLogic.h:63-66`; `src/Rise.cpp:1853-1857` | derived | Only matters if the clone path comes back: rebuild before the get-up, or out of sight. |

Mapped to the rule file's principles: 1 P8 (global message-box state), also P3 (two boxes share one global through scattered flags, not one state machine); 2 P2 and P3; 3 P8; 4 P8; 5 P8; 6 P1 and P4 (the guard is shown, then corrected); 7 P2 (a 43 ms frame as the box appears); 8 P1. Checked and fine: P7 for the struggle and shake input (edge-counted, `src/Grab.cpp:745-758`).

Not verified: nothing was run - no harness, no game. Whether the engine keeps the weather override over a load (5), whether OBVR clears its grab state on a load (4), whether the console refuses lines in the load callback (3), and whether a corpse's inventory opens on the disguise activation (2) are open; a harness scenario per finding with a per-frame log line of the state would settle each. The rule set file named in the request (`D:/Modding/claude-md-state-changes.md`) was not on disk; the audit used the rules as summarised in the request. Camps, Dungeons, Siege, Necro and Bands enable/disable paths were only skimmed (they wait a frame for a Disable, `src/Dungeons.cpp:539`), not audited one by one. None of the rule file's mandatory checks were made: no stress run (low frame rate, reload, key spam, abort midway) and no per-frame state log or frame-by-frame test; until they are, every finding stays open.
