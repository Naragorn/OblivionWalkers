// Every flow of LINK's in-game configuration (docs/walkers-spec.md 4.18;
// Nadi, 2026-10-27: "ok passt für mich so"): the settings in the menu, their
// values both ways, what a game load does, and the two files LINK reads.

#include "LinkLogic.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	std::printf("  %s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition) {
		++g_failures;
	}
}

using walkers::kLinkSettingCount;
using walkers::kLinkSettings;
using walkers::LinkSetting;

int IndexOf(const char* var) {
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		if (std::strcmp(kLinkSettings[i].var, var) == 0) {
			return static_cast<int>(i);
		}
	}
	return -1;
}

void TestTable() {
	std::printf("The menu's settings\n");
	bool unique = true;
	bool prefixed = true;
	bool ranged = true;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		for (UInt32 j = i + 1; j < kLinkSettingCount; ++j) {
			unique = unique && std::strcmp(kLinkSettings[i].var, kLinkSettings[j].var) != 0;
		}
		prefixed = prefixed && std::strncmp(kLinkSettings[i].var, "ini_", 4) == 0;
		ranged = ranged && kLinkSettings[i].min < kLinkSettings[i].max;
	}
	Check(kLinkSettingCount == 252,
	      "252 settings (the last two the most walkers at once and the most bodies lying, 2026-12-18): the 26 agreed, NoLevelingXP, NoSkillGain, the grab's three, the struggle's four, the 31 "
	      "advanced ones, the VR shake's two, the 45 replacement categories, 4.17's three, the siege's seven, the grab's reach and lunge, NoRiseInCities and RaiseAtHome, the night's six, the noise's three, the camps' fifteen, the camps' count, the grab's shock sound, the slow aggression's five, KeepQuestLists, the camps' things and the escort's five, OthersEndPercent, the disguise's two, EscortIntoCity, the gates' waiting three, the slow aggression's calm time, the dungeons' OnlyChosen, the held dungeons' sixteen, WalkersAtOnce, Journal, Rumors, MessengerHours, Beds and WalkersOutsidePercent, the headshots' seven, the corpses' three and the camps' LeashUnits, the Walkers switch and the Daedra's three, the gates' four bands', the boss guard's three, the held dungeons' NewPlacesWithin, the Daedra sieges' three, BanishSeconds and AfterMainQuest, LegionDistance, the Daedric disguise's three, the marching weather's two, the onboarding's Show, the necromancers' fifteen, the grab's People and MaxHolders, the grab's HoldMode - every INI setting but BandsMost, the boss words, Name, CampSpacingUnits, the corpses' LogSeconds, "
	      "StruggleControl, the necromancers' Teams, the lists and the test and proof switches");
	bool categories = walkers::kLinkCategoryFirst == 68;
	for (UInt32 k = 0; k < walkers::kReplaceCategoryCount; ++k) {
		std::string var = "ini_cat_";
		for (const char* p = walkers::kReplaceCategories[k].key; *p != '\0'; ++p) {
			var += static_cast<char>(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
		}
		const LinkSetting& s = kLinkSettings[walkers::kLinkCategoryFirst + k];
		categories = categories && var == s.var && s.kind == walkers::LinkKind::Toggle &&
		             std::strcmp(s.title, walkers::kReplaceCategories[k].title) == 0;
	}
	Check(categories,
	      "from 68 on a toggle per category, in the table's order: ini_cat_<key in small letters>, its title");
	bool defaultsInRange = true;
	walkers::RiseSettings fresh;
	walkers::ReplaceSettings freshReplace;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		const double v = walkers::LinkValue(fresh, freshReplace, i);
		defaultsInRange = defaultsInRange && v >= kLinkSettings[i].min && v <= kLinkSettings[i].max;
		if (!(v >= kLinkSettings[i].min && v <= kLinkSettings[i].max)) {
			std::printf("    out of range: %s = %g\n", kLinkSettings[i].var, v);
		}
	}
	Check(defaultsInRange, "every default lies inside its slider's range");
	static char cfg[1 << 18];
	Check(walkers::LinkCfgText(cfg, sizeof(cfg)) > 0, "the whole menu fits the 256 KB Rise.cpp writes it from (64 KB was passed at 128 settings, 128 KB at 249)");
	Check(unique && prefixed && ranged, "each its own variable, named ini_..., a range from low to high");
	Check(std::strcmp(walkers::kLinkQuestEditorId, "Walkers") == 0 && walkers::kLinkQuestLocalId == 0x94B &&
	          walkers::kLinkScriptLocalId == 0x94C,
	      "the quest Walkers (0x94B) with its script (0x94C), right after the any-walker list");
}

void TestValues() {
	std::printf("Values both ways\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	const int health = IndexOf("ini_health_percent");
	const int enabled = IndexOf("ini_rise_enabled");
	const int speed = IndexOf("ini_speed_multiplier");
	const int maxCount = IndexOf("ini_max_count");
	const int courier = IndexOf("ini_courier");
	const int guardsHealth = IndexOf("ini_guards_health_factor");
	Check(health >= 0 && enabled >= 0 && speed >= 0 && maxCount >= 0 && courier >= 0 && guardsHealth >= 0,
	      "the settings are there by name");
	Check(walkers::LinkValue(rise, replace, health) == 15.0 && walkers::LinkValue(rise, replace, enabled) == 1.0 &&
	          walkers::LinkValue(rise, replace, maxCount) == 10.0,
	      "read off the settings: HealthPercent 15, Rise on, MaxCount 10");
	Check(walkers::SetLinkValue(rise, replace, health, 40.0) && rise.healthPercent == 40, "a new value: set, changed");
	Check(!walkers::SetLinkValue(rise, replace, health, 40.0), "the same again: no change");
	Check(walkers::SetLinkValue(rise, replace, health, 250.0) && rise.healthPercent == 100 &&
	          walkers::SetLinkValue(rise, replace, health, -5.0) && rise.healthPercent == 1,
	      "out of the slider's range: held to 1..100");
	Check(walkers::SetLinkValue(rise, replace, health, 33.6) && rise.healthPercent == 34, "a whole number rounded");
	Check(walkers::SetLinkValue(rise, replace, enabled, 0.0) && !rise.enabled &&
	          walkers::SetLinkValue(rise, replace, enabled, 1.0) && rise.enabled,
	      "a toggle: 0 off, 1 on");
	Check(walkers::LinkValue(rise, replace, speed) == 100.0 && !walkers::SetLinkValue(rise, replace, speed, 100.0) &&
	          walkers::SetLinkValue(rise, replace, speed, 150.0) && rise.speedMultiplier == 1.5f &&
	          walkers::LinkValue(rise, replace, speed) == 150.0,
	      "a fraction in whole hundredths: the pace 1 is LINK's 100, LINK's 150 the pace 1.5");
	Check(walkers::SetLinkValue(rise, replace, maxCount, 4.0) && replace.maxCount == 4, "a spawn setting");
	Check(walkers::SetLinkValue(rise, replace, courier, 0.0) && !rise.news.courier, "a news setting");
	Check(walkers::SetLinkValue(rise, replace, guardsHealth, 2.5) && rise.guards.healthFactor == 2.5f, "a guard setting");
	const int grab = IndexOf("ini_grab_enabled");
	const int grabChance = IndexOf("ini_grab_chance");
	const int bites = IndexOf("ini_grab_bites");
	Check(grab >= 0 && grabChance >= 0 && bites >= 0 && walkers::LinkValue(rise, replace, grab) == 1.0 &&
	          walkers::LinkValue(rise, replace, grabChance) == 66.0 && walkers::LinkValue(rise, replace, bites) == 3.0,
	      "the grab: on, a chance of 66 (Nadi, 2026-11-04), three bites - the INI's defaults");
	Check(walkers::SetLinkValue(rise, replace, grab, 0.0) && !rise.grab.enabled &&
	          walkers::SetLinkValue(rise, replace, grabChance, 80.0) && rise.grab.chancePercent == 80 &&
	          walkers::SetLinkValue(rise, replace, bites, 5.0) && rise.grab.bitesToDie == 5,
	      "the grab's settings set from the menu");
	Check(walkers::SetLinkValue(rise, replace, bites, 0.0) && rise.grab.bitesToDie == 1 &&
	          walkers::SetLinkValue(rise, replace, bites, 50.0) && rise.grab.bitesToDie == 10,
	      "the bites held to 1..10");
	const int presses = IndexOf("ini_grab_struggle_presses");
	const int crowd = IndexOf("ini_grab_struggle_crowd");
	const int fatigue = IndexOf("ini_grab_struggle_fatigue");
	const int messages = IndexOf("ini_grab_messages");
	Check(presses >= 0 && crowd >= 0 && fatigue >= 0 && messages >= 0 &&
	          walkers::LinkValue(rise, replace, presses) == 4.0 && walkers::LinkValue(rise, replace, crowd) == 50.0 &&
	          walkers::LinkValue(rise, replace, fatigue) == 5.0 && walkers::LinkValue(rise, replace, messages) == 1.0,
	      "the struggle: 4 presses, 0.5 per walker more (LINK's 50 %), 5 fatigue a press, the lines on - the INI's defaults");
	Check(walkers::SetLinkValue(rise, replace, presses, 0.0) && rise.grab.strugglePresses == 0 &&
	          walkers::SetLinkValue(rise, replace, crowd, 100.0) && rise.grab.struggleCrowdStep == 1.0f &&
	          walkers::SetLinkValue(rise, replace, fatigue, 12.0) && rise.grab.struggleFatigue == 12.0f &&
	          walkers::SetLinkValue(rise, replace, messages, 0.0) && !rise.grab.messages,
	      "the struggle's settings set from the menu (presses 0: off)");
	const int strokes = IndexOf("ini_grab_shake_strokes");
	const int shakeFatigue = IndexOf("ini_grab_shake_fatigue");
	Check(strokes == 66 && shakeFatigue == 67 && walkers::LinkValue(rise, replace, strokes) == 6.0 &&
	          walkers::LinkValue(rise, replace, shakeFatigue) == 2.0,
	      "the VR shake: 6 strokes, 2 fatigue a stroke - the INI's defaults, after all the others");
	Check(walkers::SetLinkValue(rise, replace, strokes, 0.0) && rise.grab.shakeStrokes == 0 &&
	          walkers::SetLinkValue(rise, replace, shakeFatigue, 4.0) && rise.grab.shakeFatigue == 4.0f,
	      "the shake's settings set from the menu (strokes 0: off)");
	const int beheaded = IndexOf("ini_die_only_beheaded");
	const int again = IndexOf("ini_rise_again");
	const int againJitter = IndexOf("ini_rise_again_jitter");
	Check(beheaded == 113 && again == 114 && againJitter == 115 && walkers::LinkValue(rise, replace, beheaded) == 1.0 &&
	          walkers::LinkValue(rise, replace, again) == 20.0 && walkers::LinkValue(rise, replace, againJitter) == 10.0,
	      "4.17 after the categories: DieOnlyBeheaded on, 20 s and 10 s - the INI's defaults");
	Check(walkers::SetLinkValue(rise, replace, beheaded, 0.0) && !rise.end.dieOnlyBeheaded && replace.headlessWalkers &&
	          walkers::SetLinkValue(rise, replace, again, 45.0) && rise.end.riseAgainSeconds == 45.0f &&
	          walkers::SetLinkValue(rise, replace, againJitter, 5.0) && rise.end.riseAgainJitterSeconds == 5.0f,
	      "set from the menu; the rule off lets the headless walkers into the spawns again (at the next start)");
	const int siegeOn = IndexOf("ini_siege_enabled");
	const int atGate = IndexOf("ini_siege_at_gate");
	const int toll = IndexOf("ini_siege_toll");
	Check(siegeOn == 116 && atGate == 117 && toll == 122 && walkers::LinkValue(rise, replace, siegeOn) == 1.0 &&
	          walkers::LinkValue(rise, replace, atGate) == 24.0 &&
	          walkers::LinkValue(rise, replace, IndexOf("ini_siege_chance")) == 10.0 &&
	          walkers::LinkValue(rise, replace, IndexOf("ini_siege_min")) == 40.0 &&
	          walkers::LinkValue(rise, replace, IndexOf("ini_siege_max")) == 120.0 &&
	          walkers::LinkValue(rise, replace, IndexOf("ini_siege_pause")) == 3.0 &&
	          walkers::LinkValue(rise, replace, toll) == 2.0,
	      "4.12 last: on, 24 at the gate, 10 percent a day, 40 to 120, a pause of 3 days, 2 a game hour");
	Check(walkers::SetLinkValue(rise, replace, atGate, 5.0) && rise.siege.walkersAtGate == 12 &&
	          walkers::SetLinkValue(rise, replace, toll, 0.0) && rise.siege.guardKillsPerHour == 0.0f &&
	          walkers::SetLinkValue(rise, replace, siegeOn, 0.0) && !rise.siege.enabled,
	      "set from the menu, held to the range (12 at the gate at least)");
	const int reach = IndexOf("ini_grab_reach");
	const int lunge = IndexOf("ini_grab_lunge");
	const int lungeTime = IndexOf("ini_grab_lunge_seconds");
	Check(reach == 123 && lunge == 124 && lungeTime == 125 && walkers::LinkValue(rise, replace, reach) == 37.0 &&
	          walkers::LinkValue(rise, replace, lunge) == 100.0 &&
	          walkers::LinkValue(rise, replace, lungeTime) == 300.0 &&
	          !walkers::SetLinkValue(rise, replace, lungeTime, 300.0) &&
	          walkers::SetLinkValue(rise, replace, lungeTime, 450.0) && std::fabs(rise.grab.lungeSeconds - 0.45f) < 1e-6f &&
	          walkers::LinkValue(rise, replace, lungeTime) == 450.0 &&
	          walkers::SetLinkValue(rise, replace, lunge, 0.0) && rise.grab.lungeUnits == 0.0f,
	      "the arm's reach 37, the lunge 100 units in 0.3 s (LINK's 300 ms; 450 ms from the menu); the lunge 0 from "
	      "the menu");
	const int gap = IndexOf("ini_grab_struggle_gap");
	Check(gap >= 0 && walkers::LinkValue(rise, replace, gap) == 800.0 &&
	          !walkers::SetLinkValue(rise, replace, gap, 800.0) && walkers::SetLinkValue(rise, replace, gap, 500.0) &&
	          rise.grab.struggleGapSeconds == 0.5f && walkers::LinkValue(rise, replace, gap) == 500.0,
	      "the struggle's gap of 0.8 s is LINK's 800 ms; 500 ms from the menu");
	const int cities = IndexOf("ini_rise_no_cities");
	Check(cities == 126 && walkers::LinkValue(rise, replace, cities) == 0.0 &&
	          walkers::SetLinkValue(rise, replace, cities, 1.0) && rise.noRiseInCities,
	      "no rise in cities, off by default, on from the menu");
	const int atHome = IndexOf("ini_safeguard_at_home");
	Check(atHome == 127 && walkers::LinkValue(rise, replace, atHome) == 1.0,
	      "raised at home, on by default");
	const int nightOn = IndexOf("ini_night_enabled");
	const int nightSpeed = IndexOf("ini_night_speed");
	const int nightSpawns = IndexOf("ini_night_spawns");
	const int nightLead = IndexOf("ini_night_horde_lead");
	const int nightStart = IndexOf("ini_night_start");
	const int nightEnd = IndexOf("ini_night_end");
	Check(nightOn == 128 && nightSpeed == 129 && nightSpawns == 130 && nightLead == 131 && nightStart == 132 &&
	          nightEnd == 133 && walkers::LinkValue(rise, replace, nightOn) == 1.0 &&
	          walkers::LinkValue(rise, replace, nightSpeed) == 130.0 &&
	          !walkers::SetLinkValue(rise, replace, nightSpeed, 130.0) &&
	          walkers::LinkValue(rise, replace, nightSpawns) == 150.0 &&
	          walkers::LinkValue(rise, replace, nightLead) == 150.0 &&
	          walkers::LinkValue(rise, replace, nightStart) == 20.0 && walkers::LinkValue(rise, replace, nightEnd) == 6.0,
	      "the nights last: on, x1.3 (LINK's 130 %, read back no change), 150 %, 150 %, 20:00 to 6:00 - the INI's defaults");
	Check(walkers::SetLinkValue(rise, replace, nightOn, 0.0) && !rise.night.enabled &&
	          walkers::SetLinkValue(rise, replace, nightSpeed, 160.0) && std::fabs(rise.night.speedMultiplier - 1.6f) < 1e-6f &&
	          walkers::SetLinkValue(rise, replace, nightStart, 22.0) && rise.night.startHour == 22.0f &&
	          kLinkSettings[nightOn].effect == walkers::LinkEffect::Live &&
	          kLinkSettings[nightSpeed].effect == walkers::LinkEffect::Live,
	      "the nights off and quicker from the menu, live: the night's step applies what changed");
	const int noiseOn = IndexOf("ini_noise_enabled");
	const int noiseRadius = IndexOf("ini_noise_radius");
	const int noiseSearch = IndexOf("ini_noise_search");
	Check(noiseOn == 134 && noiseRadius == 135 && noiseSearch == 136 && walkers::LinkValue(rise, replace, noiseOn) == 1.0 &&
	          walkers::LinkValue(rise, replace, noiseRadius) == 1200.0 &&
	          walkers::LinkValue(rise, replace, noiseSearch) == 30.0,
	      "the noise last: on, heard within 1200, searched 30 s - the INI's defaults");
	Check(walkers::SetLinkValue(rise, replace, noiseOn, 0.0) && !rise.horde.noise.enabled &&
	          walkers::SetLinkValue(rise, replace, noiseRadius, 2500.0) && rise.horde.noise.radius == 2500.0f &&
	          walkers::SetLinkValue(rise, replace, noiseSearch, 45.0) && rise.horde.noise.searchSeconds == 45.0f &&
	          kLinkSettings[noiseOn].effect == walkers::LinkEffect::Horde &&
	          kLinkSettings[noiseRadius].effect == walkers::LinkEffect::Horde,
	      "the noise off, farther, longer from the menu: the horde configured anew with it");
	const char* campVars[] = {"ini_camps_enabled", "ini_camps_people", "ini_camps_women", "ini_camps_trader",
	                          "ini_camps_fame", "ini_camps_fame_points", "ini_camps_gold", "ini_camps_gold_amount",
	                          "ini_camps_attack_chance", "ini_camps_walkers_min", "ini_camps_walkers_max",
	                          "ini_camps_at_once", "ini_camps_kills", "ini_camps_loss", "ini_camps_return"};
	const double campDefaults[] = {1, 6, 50, 1, 1, 1, 1, 150, 15, 6, 12, 1, 2, 25, 10};
	bool campsInOrder = true;
	for (int k = 0; k < 15; ++k) {
		const int at = IndexOf(campVars[k]);
		campsInOrder = campsInOrder && at == 137 + k && walkers::LinkValue(rise, replace, at) == campDefaults[k] &&
		               kLinkSettings[at].effect == walkers::LinkEffect::Live;
	}
	Check(campsInOrder, "the camps last, 137..151: on, 6 refugees, 50 % women, a trader, 1 fame, 150 gold, 15 % a day, "
	                    "6..12 walkers, one at once, 2 kills and 25 % lost an hour away, 10 % back a day - live");
	Check(walkers::SetLinkValue(rise, replace, 137, 0.0) && !rise.camps.enabled &&
	          walkers::SetLinkValue(rise, replace, 138, 4.0) && rise.camps.peoplePerCamp == 4 &&
	          walkers::SetLinkValue(rise, replace, 139, 70.0) && rise.camps.womenPercent == 70 &&
	          walkers::SetLinkValue(rise, replace, 140, 0.0) && !rise.camps.trader &&
	          walkers::SetLinkValue(rise, replace, 141, 0.0) && !rise.camps.rewardFame &&
	          walkers::SetLinkValue(rise, replace, 142, 3.0) && rise.camps.famePoints == 3 &&
	          walkers::SetLinkValue(rise, replace, 143, 0.0) && !rise.camps.rewardGold &&
	          walkers::SetLinkValue(rise, replace, 144, 300.0) && rise.camps.gold == 300 &&
	          walkers::SetLinkValue(rise, replace, 145, 40.0) && rise.camps.attackChancePercent == 40 &&
	          walkers::SetLinkValue(rise, replace, 146, 3.0) && rise.camps.walkersMin == 3 &&
	          walkers::SetLinkValue(rise, replace, 147, 20.0) && rise.camps.walkersMax == 20 &&
	          walkers::SetLinkValue(rise, replace, 148, 2.0) && rise.camps.campsAttackedAtOnce == 2 &&
	          walkers::SetLinkValue(rise, replace, 149, 3.5) && rise.camps.refugeeKillsPerHour == 3.5f &&
	          walkers::SetLinkValue(rise, replace, 150, 50.0) && rise.camps.lossPercentPerHour == 50 &&
	          walkers::SetLinkValue(rise, replace, 151, 30.0) && rise.camps.returnChancePercent == 30,
	      "each of the camps' fifteen set from the menu");
	const int campCount = IndexOf("ini_camps_count");
	Check(campCount == 152 && walkers::LinkValue(rise, replace, campCount) == 64.0 &&
	          kLinkSettings[campCount].min == 1 && kLinkSettings[campCount].max == 64 &&
	          kLinkSettings[campCount].effect == walkers::LinkEffect::Live &&
	          walkers::SetLinkValue(rise, replace, campCount, 20.0) && rise.camps.campCount == 20,
	      "the camps' count, 152: 64 by default, 1..64, live; 20 set from the menu");
	const int shock = IndexOf("ini_grab_shock_sound");
	Check(shock == 153 && walkers::LinkValue(rise, replace, shock) == 1.0 && kLinkSettings[shock].min == 0 &&
	          kLinkSettings[shock].max == 3 && kLinkSettings[shock].effect == walkers::LinkEffect::Live &&
	          walkers::SetLinkValue(rise, replace, shock, 3.0) && rise.grab.shockSound == 3,
	      "the grab's shock sound, 153: the first by default, 0..3, live; the third set from the menu");
	const int slow = IndexOf("ini_slow_aggression");
	const int slowLevel = IndexOf("ini_slow_aggression_level");
	const int slowMin = IndexOf("ini_slow_aggression_seconds_min");
	const int slowMax = IndexOf("ini_slow_aggression_seconds_max");
	const int slowUnits = IndexOf("ini_slow_aggression_units");
	Check(slow == 154 && slowLevel == 155 && slowMin == 156 && slowMax == 157 && slowUnits == 158 &&
	          walkers::LinkValue(rise, replace, slowLevel) == 1.0 && kLinkSettings[slowLevel].min == 0 &&
	          kLinkSettings[slowLevel].max == 3 && kLinkSettings[slowLevel].effect == walkers::LinkEffect::Live &&
	          IndexOf("ini_slow_aggression_seconds") < 0 && walkers::LinkValue(rise, replace, slow) == 1.0 &&
	          walkers::LinkValue(rise, replace, slowMin) == 5.0 && walkers::LinkValue(rise, replace, slowMax) == 10.0 &&
	          walkers::LinkValue(rise, replace, slowUnits) == 1000.0 &&
	          kLinkSettings[slow].effect == walkers::LinkEffect::Live &&
	          kLinkSettings[slowMin].effect == walkers::LinkEffect::Live &&
	          kLinkSettings[slowMax].effect == walkers::LinkEffect::Live &&
	          kLinkSettings[slow].kind == walkers::LinkKind::Toggle,
	      "the slow aggression last, 154..158: on, medium, own seconds 5 to 10, 1000 units by default, live");
	Check(walkers::SetLinkValue(rise, replace, slowLevel, 2.0) &&
	          rise.slowAggression.level == walkers::SlowAggressionLevel::High &&
	          walkers::SetLinkValue(rise, replace, slowLevel, 0.0) &&
	          rise.slowAggression.level == walkers::SlowAggressionLevel::Low,
	      "the level set from the menu: high, then low");
	Check(walkers::SetLinkValue(rise, replace, slow, 0.0) && !rise.slowAggression.enabled &&
	          walkers::SetLinkValue(rise, replace, slowMin, 3.0) && rise.slowAggression.secondsMin == 3.0f &&
	          walkers::SetLinkValue(rise, replace, slowMax, 12.0) && rise.slowAggression.secondsMax == 12.0f &&
	          walkers::SetLinkValue(rise, replace, slowUnits, 2000.0) && rise.slowAggression.units == 2000.0f,
	      "off, 3 to 12 s and 2000 units set from the menu");
	const int questLists = IndexOf("ini_keep_quest_lists");
	Check(questLists == 159 && walkers::LinkValue(rise, replace, questLists) == 1.0 &&
	          kLinkSettings[questLists].kind == walkers::LinkKind::Toggle &&
	          kLinkSettings[questLists].effect == walkers::LinkEffect::Spawns &&
	          walkers::SetLinkValue(rise, replace, questLists, 0.0) && !replace.keepQuestLists,
	      "KeepQuestLists, 159: on by default, the spawns redone when switched; off from the menu");
	const int things = IndexOf("ini_camps_things");
	const int escort = IndexOf("ini_camps_escort");
	const int escortFame = IndexOf("ini_camps_escort_fame");
	const int escortGold = IndexOf("ini_camps_escort_gold");
	const int escortBehind = IndexOf("ini_camps_escort_behind");
	const int escortDays = IndexOf("ini_camps_escort_days");
	Check(things == 160 && escort == 161 && escortFame == 162 && escortGold == 163 && escortBehind == 164 &&
	          escortDays == 165 && walkers::LinkValue(rise, replace, things) == 1.0 &&
	          walkers::LinkValue(rise, replace, escort) == 1.0 && walkers::LinkValue(rise, replace, escortFame) == 2.0 &&
	          walkers::LinkValue(rise, replace, escortGold) == 300.0 &&
	          walkers::LinkValue(rise, replace, escortBehind) == 5000.0 &&
	          walkers::LinkValue(rise, replace, escortDays) == 7.0 && kLinkSettings[escort].effect == walkers::LinkEffect::Live,
	      "the camps' things and the escort last, 160..165: on, on, fame 2, 300 gold, 5000 units, 7 days, live");
	Check(walkers::SetLinkValue(rise, replace, things, 0.0) && !rise.camps.rewardThings &&
	          walkers::SetLinkValue(rise, replace, escort, 0.0) && !rise.camps.escort &&
	          walkers::SetLinkValue(rise, replace, escortFame, 4.0) && rise.camps.escortFame == 4 &&
	          walkers::SetLinkValue(rise, replace, escortGold, 500.0) && rise.camps.escortGold == 500 &&
	          walkers::SetLinkValue(rise, replace, escortBehind, 8000.0) && rise.camps.escortBehindUnits == 8000.0f &&
	          walkers::SetLinkValue(rise, replace, escortDays, 3.0) && rise.camps.escortStayDays == 3.0f,
	      "each set from the menu");
	const int others = IndexOf("ini_others_end_percent");
	Check(others == 166 && walkers::LinkValue(rise, replace, others) == 100.0 && kLinkSettings[others].percent &&
	          walkers::SetLinkValue(rise, replace, others, 40.0) && rise.end.othersEndPercent == 40,
	      "OthersEndPercent, 166: 100 by default, a percent, set from the menu");
	const int disguise = IndexOf("ini_disguise_enabled");
	const int disguiseSeconds = IndexOf("ini_disguise_seconds");
	Check(disguise == 167 && disguiseSeconds == 168 && walkers::LinkValue(rise, replace, disguise) == 1.0 &&
	          walkers::LinkValue(rise, replace, disguiseSeconds) == 180.0 &&
	          walkers::SetLinkValue(rise, replace, disguise, 0.0) && !rise.disguise.enabled &&
	          walkers::SetLinkValue(rise, replace, disguiseSeconds, 60.0) && rise.disguise.seconds == 60.0f,
	      "the disguise, 167..168: on, 180 real seconds; set from the menu");
	const int intoCity = IndexOf("ini_camps_escort_into_city");
	Check(intoCity == 169 && walkers::LinkValue(rise, replace, intoCity) == 1.0 &&
	          walkers::SetLinkValue(rise, replace, intoCity, 0.0) && !rise.camps.escortIntoCity,
	      "EscortIntoCity, 169: on by default, off from the menu");
	const int gateMost = IndexOf("ini_horde_gate_hordes_most");
	const int gateNear = IndexOf("ini_horde_gate_near_units");
	const int grid = IndexOf("ini_horde_loaded_grid");
	Check(gateMost == 170 && gateNear == 171 && grid == 172 && walkers::LinkValue(rise, replace, gateMost) == 1.0 &&
	          walkers::LinkValue(rise, replace, gateNear) == 8000.0 && walkers::LinkValue(rise, replace, grid) == 5.0 &&
	          kLinkSettings[gateMost].effect == walkers::LinkEffect::Horde &&
	          kLinkSettings[gateNear].effect == walkers::LinkEffect::Horde &&
	          kLinkSettings[grid].effect == walkers::LinkEffect::Horde,
	      "the gates' waiting last, 170..172 (4.11c): one group a gate, 8000 units, a grid of 5; configured anew with "
	      "the horde");
	Check(walkers::SetLinkValue(rise, replace, gateMost, 0.0) && rise.horde.gateHordesMost == 0 &&
	          walkers::SetLinkValue(rise, replace, gateNear, 12000.0) && rise.horde.gateNearUnits == 12000.0f &&
	          walkers::SetLinkValue(rise, replace, grid, 7.0) && rise.horde.loadedGrid == 7,
	      "each set from the menu");
	const int calmTime = IndexOf("ini_slow_aggression_calm_seconds");
	Check(calmTime == 173 && walkers::LinkValue(rise, replace, calmTime) == 10.0 &&
	          kLinkSettings[calmTime].effect == walkers::LinkEffect::Live &&
	          walkers::SetLinkValue(rise, replace, calmTime, 30.0) && rise.slowAggression.calmSeconds == 30.0f,
	      "the slow aggression's calm time, 173 (2026-11-11): 10 s, live, set from the menu");
	const int onlyChosen = IndexOf("ini_dungeons_only_chosen");
	Check(onlyChosen == 174 && walkers::LinkValue(rise, replace, onlyChosen) == 0.0 &&
	          kLinkSettings[onlyChosen].kind == walkers::LinkKind::Toggle &&
	          kLinkSettings[onlyChosen].effect == walkers::LinkEffect::Live &&
	          walkers::SetLinkValue(rise, replace, onlyChosen, 1.0) && rise.dungeonsOnlyChosen,
	      "the dungeons' OnlyChosen, 174 (2026-11-13): off (all candidates), live, set from the menu");
	{
		// The held dungeons' sixteen, 175..190 (2026-11-13): each the
		// DungeonSiteSettings default, live, and set from the menu.
		const char* vars[] = {"ini_dungeons_enabled", "ini_dungeons_active_min", "ini_dungeons_active_max",
		                      "ini_dungeons_weight_refuge", "ini_dungeons_weight_besieged",
		                      "ini_dungeons_weight_to_clear", "ini_dungeons_weight_walker", "ini_dungeons_spacing",
		                      "ini_dungeons_people_min", "ini_dungeons_people_max", "ini_dungeons_attack_chance",
		                      "ini_dungeons_walkers_min", "ini_dungeons_walkers_max", "ini_dungeons_kills",
		                      "ini_dungeons_loss", "ini_dungeons_leave_days"};
		const double defaults[] = {1, 3, 5, 25, 25, 25, 25, 15000, 3, 6, 15, 8, 16, 2, 25, 7};
		const double set[] = {0, 2, 6, 10, 40, 0, 50, 20000, 2, 10, 30, 5, 30, 3.5, 40, 14};
		bool ok = true;
		for (int k = 0; k < 16; ++k) {
			const int at = IndexOf(vars[k]);
			ok = ok && at == 175 + k && walkers::LinkValue(rise, replace, at) == defaults[k] &&
			     kLinkSettings[at].effect == walkers::LinkEffect::Live &&
			     walkers::SetLinkValue(rise, replace, at, set[k]) && walkers::LinkValue(rise, replace, at) == set[k];
		}
		Check(ok, "the held dungeons' sixteen, 175..190 (2026-11-13): the defaults, live, each set from the menu");
		const int atOnce = IndexOf("ini_dungeons_walkers_at_once");
		Check(atOnce == 191 && walkers::LinkValue(rise, replace, atOnce) == 6.0 &&
		          walkers::SetLinkValue(rise, replace, atOnce, 9.0) && rise.dungeons.walkersAtOnce == 9,
		      "WalkersAtOnce, 191: six, set from the menu");
		const int journal = IndexOf("ini_dungeons_journal");
		Check(journal == 192 && walkers::LinkValue(rise, replace, journal) == 1.0 &&
		          kLinkSettings[journal].kind == walkers::LinkKind::Toggle &&
		          walkers::SetLinkValue(rise, replace, journal, 0.0) && !rise.dungeons.journal,
		      "Journal, 192: on, a toggle, turned off from the menu");
		const int rumors = IndexOf("ini_dungeons_rumors");
		Check(rumors == 193 && walkers::LinkValue(rise, replace, rumors) == 1.0 &&
		          kLinkSettings[rumors].kind == walkers::LinkKind::Toggle &&
		          walkers::SetLinkValue(rise, replace, rumors, 0.0) && !rise.dungeons.rumors,
		      "Rumors, 193: on, a toggle, turned off from the menu");
		const int runner = IndexOf("ini_dungeons_messenger_hours");
		Check(runner == 194 && walkers::LinkValue(rise, replace, runner) == 24.0 &&
		          walkers::SetLinkValue(rise, replace, runner, 48.0) && rise.dungeons.messengerHours == 48.0f,
		      "MessengerHours, 194: a day, set from the menu");
		const int beds = IndexOf("ini_dungeons_beds");
		Check(beds == 195 && walkers::LinkValue(rise, replace, beds) == 3.0 && kLinkSettings[beds].max == 4 &&
		          walkers::SetLinkValue(rise, replace, beds, 1.0) && rise.dungeons.beds == 1,
		      "Beds last, 195: three, four at most, set from the menu");
		const int outside = IndexOf("ini_dungeons_outside");
		Check(outside == 196 && walkers::LinkValue(rise, replace, outside) == 50.0 &&
		          walkers::SetLinkValue(rise, replace, outside, 0.0) && rise.dungeons.walkersOutsidePercent == 0 &&
		          walkers::SetLinkValue(rise, replace, outside, 250.0) && rise.dungeons.walkersOutsidePercent == 100,
		      "a siege's walkers before the door last: 50 percent by default, 0 from the menu, held to 100");
		Check(!rise.dungeons.enabled && rise.dungeons.activeMin == 2 && rise.dungeons.activeMax == 6 &&
		          rise.dungeons.spacingUnits == 20000.0f && rise.dungeons.refugeeKillsPerHour == 3.5f &&
		          rise.dungeons.leaveAfterDays == 14.0f,
		      "and they land in RiseSettings::dungeons");
	}
	const int pull = IndexOf("ini_horde_city_pull");
	const int match = IndexOf("ini_rise_match_corpse");
	const int rename = IndexOf("ini_rename_to_walker");
	Check(pull >= 0 && walkers::LinkValue(rise, replace, pull) == 50.0 && walkers::SetLinkValue(rise, replace, pull, 25.0) && rise.horde.cityPull == 0.25f &&
	          match >= 0 && walkers::SetLinkValue(rise, replace, match, 1.0) && rise.matchCorpse == 1 &&
	          kLinkSettings[rename].effect == walkers::LinkEffect::NextStart &&
	          kLinkSettings[pull].effect == walkers::LinkEffect::Horde,
	      "an advanced one each way: the city pull (configured anew with the horde), the corpse match; the rename at "
	      "the next start");
	const int skeletons = IndexOf("ini_cat_skeletons");
	const int bandits = IndexOf("ini_cat_bandits");
	const UInt32 skeletonIndex = static_cast<UInt32>(skeletons) - walkers::kLinkCategoryFirst;
	const UInt32 banditIndex = static_cast<UInt32>(bandits) - walkers::kLinkCategoryFirst;
	Check(skeletons >= 0 && bandits >= 0 && walkers::LinkValue(rise, replace, skeletons) == 1.0 &&
	          walkers::LinkValue(rise, replace, bandits) == 0.0,
	      "the categories read off the settings: Skeletons on, Bandits off - the defaults");
	Check(walkers::SetLinkValue(rise, replace, skeletons, 0.0) && !replace.categories[skeletonIndex] &&
	          walkers::SetLinkValue(rise, replace, bandits, 1.0) && replace.categories[banditIndex] &&
	          !walkers::SetLinkValue(rise, replace, bandits, 1.0),
	      "a category switched from the menu, the same again no change");
	Check(!walkers::SetLinkValue(rise, replace, kLinkSettingCount, 1.0) &&
	          walkers::LinkValue(rise, replace, kLinkSettingCount) == 0.0,
	      "no such setting: nothing");
	bool roundTrip = true;
	walkers::RiseSettings other;
	walkers::ReplaceSettings otherReplace;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		walkers::SetLinkValue(other, otherReplace, i, walkers::LinkValue(rise, replace, i));
		roundTrip = roundTrip && walkers::LinkValue(other, otherReplace, i) == walkers::LinkValue(rise, replace, i);
	}
	Check(roundTrip, "every setting read and set again comes back the same");
}

void TestEffects() {
	std::printf("What a change in the menu does\n");
	using walkers::LinkEffect;
	Check(kLinkSettings[IndexOf("ini_health_percent")].effect == LinkEffect::WalkerRecords &&
	          kLinkSettings[IndexOf("ini_speed_multiplier")].effect == LinkEffect::WalkerRecords,
	      "health and pace: written on the walker records anew");
	Check(kLinkSettings[IndexOf("ini_min_count")].effect == LinkEffect::SpawnCounts &&
	          kLinkSettings[IndexOf("ini_max_count")].effect == LinkEffect::SpawnCounts,
	      "the counts: the variant list's slots anew");
	Check(kLinkSettings[IndexOf("ini_replace_enabled")].effect == LinkEffect::Spawns &&
	          kLinkSettings[IndexOf("ini_cat_skeletons")].effect == LinkEffect::Spawns &&
	          kLinkSettings[IndexOf("ini_cat_bandits")].effect == LinkEffect::Spawns,
	      "the replacement and its categories: the lists' entries pointed anew at once (Nadi, 2026-10-29: \"eig will "
	      "ich sofort\")");
	Check(kLinkSettings[IndexOf("ini_extra_percent")].effect == LinkEffect::NextStart,
	      "the extra spawns: at the next start (entries added once a session)");
	bool counted = true;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		counted = counted && static_cast<UInt32>(kLinkSettings[i].effect) < walkers::kLinkEffectCount;
	}
	Check(counted && walkers::kLinkEffectCount == 6, "six effects, each setting's among them");
	Check(kLinkSettings[IndexOf("ini_horde_enabled")].effect == LinkEffect::Horde &&
	          kLinkSettings[IndexOf("ini_guards_enabled")].effect == LinkEffect::Horde &&
	          kLinkSettings[IndexOf("ini_courier")].effect == LinkEffect::Horde,
	      "horde, guards and news: configured anew");
	Check(kLinkSettings[IndexOf("ini_rise_enabled")].effect == LinkEffect::Live &&
	          kLinkSettings[IndexOf("ini_no_skill_gain")].effect == LinkEffect::Live &&
	          kLinkSettings[IndexOf("ini_grab_enabled")].effect == LinkEffect::Live &&
	          kLinkSettings[IndexOf("ini_grab_bites")].effect == LinkEffect::Live,
	      "the rise, the skills and the grab: read where they are used");
}

void TestStart() {
	std::printf("A game load\n");
	using walkers::LinkStart;
	Check(walkers::StartOf(false, 1.0) == LinkStart::WriteIni && walkers::StartOf(false, 0.0) == LinkStart::WriteIni,
	      "no LINK: the INI's values into the variables, every load - the INI decides");
	Check(walkers::StartOf(true, 0.0) == LinkStart::WriteIni,
	      "LINK, a save without the variables (or a new game): the INI's values, once");
	Check(walkers::StartOf(true, walkers::kLinkVersion) == LinkStart::ReadLink,
	      "LINK and the variables set: LINK's values (the save's) decide");
	Check(walkers::StartOf(true, walkers::kLinkVersion + 1) == LinkStart::WriteIni,
	      "a version not this one: the INI's values again");
}

// 2026-11-11 (Nadi's Windows log, OBVR's find): two loads read version 32
// and every setting 0 - every slider dropped to its least. A save whose
// settings with a least above 0 all read 0 holds no LINK values worth
// taking: the INI's values go in instead (a guard; the cause is open).
void TestEmpty() {
	std::printf("A save with the version but no values\n");
	using walkers::kLinkSettingCount;
	using walkers::kLinkSettings;
	static double values[kLinkSettingCount];
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		values[i] = walkers::LinkValue(rise, replace, i);
	}
	Check(!walkers::LinkLooksEmpty(values, kLinkSettingCount), "the INI's values: not empty");
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		values[i] = 0.0;
	}
	Check(walkers::LinkLooksEmpty(values, kLinkSettingCount), "every value 0: empty");
	UInt32 least = 0;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		if (kLinkSettings[i].min > 0.0f) {
			least = i;
			break;
		}
	}
	values[least] = kLinkSettings[least].min;
	Check(!walkers::LinkLooksEmpty(values, kLinkSettingCount),
	      "one setting with a least above 0 at its least: a value taken - not empty");
	Check(walkers::StartOf(true, walkers::kLinkVersion, true) == walkers::LinkStart::WriteIni &&
	          walkers::StartOf(true, walkers::kLinkVersion, false) == walkers::LinkStart::ReadLink,
	      "this version but empty: the INI's values; this version with values: LINK's");
}

void TestFiles() {
	std::printf("The files LINK reads\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	static char text[1 << 18];
	const UInt32 ini = walkers::LinkIniText(rise, replace, text, sizeof(text));
	const std::string iniText(text, ini);
	Check(ini > 0 && iniText.find("set Walkers.ini_health_percent to 15\r\n") != std::string::npos &&
	          iniText.find("set Walkers.ini_speed_multiplier to 100\r\n") != std::string::npos &&
	          iniText.find("set Walkers.ini_night_speed to 130\r\n") != std::string::npos,
	      "the INI: a set line per setting, the plugin INI's values (LINK's defaults button)");
	Check(iniText.find("set Walkers.ini_version to 57\r\n") != std::string::npos, "and the version last");
	const UInt32 cfg = walkers::LinkCfgText(text, sizeof(text));
	const std::string cfgText(text, cfg);
	Check(cfg > 0 && cfgText.find("set LINK.cfg_setting_name to sv_Construct \"Walkers.ini_health_percent\"") !=
	                     std::string::npos,
	      "the CFG: each setting by its variable");
	Check(cfgText.find("set LINK.cfg_setting_type to 0\r\nSetStage LINK 10") != std::string::npos &&
	          cfgText.find("set LINK.cfg_setting_type to 1\r\n") != std::string::npos &&
	          cfgText.find("set LINK.cfg_setting_type to 2\r\n") != std::string::npos,
	      "headers, toggles and sliders, each closed by SetStage LINK 10");
	Check(cfgText.find("\"Walkers.ini_version\"") == std::string::npos, "the version is not in the menu");
	Check(walkers::LinkCfgText(text, 16) == 0 && walkers::LinkIniText(rise, replace, text, 16) == 0,
	      "too small a buffer: nothing written");
}

// LINK 1.4's slider, as its own scripts have it (read off LINK.esp,
// 2026-11-14). LINKUpdateSliderMarkerFromSettingKeyFunctionScript: "let
// slidervalue := ( currentvalue - LINK.settingsmin[settingkey] ) /
// LINK.settingsstep[settingkey]", slidervalue a short - the position, cut
// off. LINKUpdateSliderValueStringFromSettingKeyFunctionScript: "( slidervalue
// * LINK.settingsstep[settingkey] ) + LINK.settingsmin[settingkey]", cut to
// the setting's decimals through a short, and written back as the setting's
// value; the menu calls it for every slider of a page it shows. So a value
// that is not exactly a position of its slider is another one once the page
// was open (Nadi's Windows log, 2026-11-13: 66, 40, 120 and 1.30 became 65,
// 36, 116 and 1.25). Least and step are what the CFG's text gives LINK. At
// the precision T: whether the game's FPU runs at 24 or 53 bits there is not
// known, so both are asked.
template <typename T>
double AfterLink(const LinkSetting& s, double value) {
	char text[32];
	std::snprintf(text, sizeof(text), "%.*f", static_cast<int>(s.decimals), s.min);
	const T least = static_cast<T>(std::strtod(text, nullptr));
	std::snprintf(text, sizeof(text), "%.*f", static_cast<int>(s.decimals), s.step);
	const T step = static_cast<T>(std::strtod(text, nullptr));
	if (!(step > 0)) {
		return -1.0e9;
	}
	const T position = std::floor((static_cast<T>(value) - least) / step);
	T scale = 1;
	for (UInt8 d = 0; d < s.decimals; ++d) {
		scale *= 10;
	}
	return static_cast<double>(std::floor((position * step + least) * scale) / scale);
}

void TestSliders() {
	std::printf("LINK's sliders keep what they are given\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	bool whole = true;
	bool positions = true;
	bool defaults = true;
	for (UInt32 i = 0; i < kLinkSettingCount; ++i) {
		const LinkSetting& s = kLinkSettings[i];
		if (s.kind != walkers::LinkKind::Slider) {
			continue;
		}
		const double steps = (static_cast<double>(s.max) - s.min) / s.step;
		if (!(s.step > 0.0f) || steps != std::floor(steps)) {
			std::printf("        %s: its range is no whole number of steps\n", s.var);
			whole = false;
			continue;
		}
		for (double k = 0.0; k <= steps; k += 1.0) {
			const double value = s.min + k * static_cast<double>(s.step);
			if (AfterLink<float>(s, value) != value || AfterLink<double>(s, value) != value) {
				std::printf("        %s: %.3f comes back as %.3f (24 bits) and %.3f (53 bits)\n", s.var, value,
				            AfterLink<float>(s, value), AfterLink<double>(s, value));
				positions = false;
				break;
			}
		}
		const double value = walkers::LinkValue(rise, replace, i);
		if (AfterLink<float>(s, value) != value || AfterLink<double>(s, value) != value) {
			std::printf("        %s: the default %.3f comes back as %.3f (24 bits) and %.3f (53 bits)\n", s.var, value,
			            AfterLink<float>(s, value), AfterLink<double>(s, value));
			defaults = false;
		}
	}
	Check(whole, "every slider's range is a whole number of its steps");
	Check(positions, "every position of every slider comes back from LINK as it went in, at 24 and at 53 bits");
	Check(defaults, "every default is a position of its slider: a page shown changes nothing");
	const LinkSetting& chance = kLinkSettings[IndexOf("ini_grab_chance")];
	const LinkSetting& health = kLinkSettings[IndexOf("ini_guards_health_factor")];
	Check(AfterLink<double>(chance, 66.0) == 66.0 && AfterLink<double>(health, 5.0) == 5.0 &&
	          AfterLink<double>(health, 5.2) == 5.0,
	      "the grab's 66 stays 66; a value between two positions is cut to the lower one (LINK's own way)");
}

void TestHeadshotsCorpsesLeash() {
	std::printf("The headshots, the corpses and the camps' leash in LINK (2026-11-15)\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	const int arrows = IndexOf("ini_headshot_arrows");
	const int percent = IndexOf("ini_headshot_overkill_percent");
	const int fireSeconds = IndexOf("ini_headshot_fire_seconds");
	const int corpses = IndexOf("ini_corpses_enabled");
	const int units = IndexOf("ini_corpses_units");
	const int leash = IndexOf("ini_camps_leash");
	Check(arrows == 197 && IndexOf("ini_headshot_bolts") == 198 && IndexOf("ini_headshot_radius") == 199 &&
	          IndexOf("ini_headshot_overkill") == 200 && percent == 201 && IndexOf("ini_headshot_fire") == 202 &&
	          fireSeconds == 203 && corpses == 204 && units == 205 && IndexOf("ini_corpses_loot_units") == 206 &&
	          leash == 207,
	      "eleven new at the table's end, 197 to 207, so a save's older variables keep their places");
	Check(walkers::LinkValue(rise, replace, arrows) == 1.0 && walkers::LinkValue(rise, replace, 199) == 30.0 &&
	          walkers::LinkValue(rise, replace, percent) == 100.0 && walkers::LinkValue(rise, replace, fireSeconds) == 6.0 &&
	          walkers::LinkValue(rise, replace, corpses) == 1.0 && walkers::LinkValue(rise, replace, units) == 4000.0 &&
	          walkers::LinkValue(rise, replace, 206) == 8000.0 && walkers::LinkValue(rise, replace, leash) == 1500.0,
	      "read off the INI's defaults: on, radius 30, overkill 100 %, fire 6 s, bodies at 4000 and 8000, leash 1500");
	Check(walkers::SetLinkValue(rise, replace, arrows, 0.0) && !rise.headshots.arrows &&
	          walkers::SetLinkValue(rise, replace, percent, 200.0) && rise.headshots.overkillPercent == 200.0f &&
	          walkers::SetLinkValue(rise, replace, fireSeconds, 10.0) && rise.headshots.fireSeconds == 10.0f &&
	          walkers::SetLinkValue(rise, replace, corpses, 0.0) && !rise.corpses.enabled &&
	          walkers::SetLinkValue(rise, replace, units, 6000.0) && rise.corpses.units == 6000.0f &&
	          walkers::SetLinkValue(rise, replace, leash, 0.0) && rise.camps.leashUnits == 0.0f,
	      "set from the menu: arrows off, overkill 200 %, fire 10 s, bodies kept, taken at 6000, the leash off");
	Check(walkers::SetLinkValue(rise, replace, percent, 5.0) && rise.headshots.overkillPercent == 10.0f &&
	          walkers::SetLinkValue(rise, replace, percent, 900.0) && rise.headshots.overkillPercent == 500.0f,
	      "the overkill held to 10..500 - never every hit");
	Check(walkers::kLinkVersion >= 41.0, "the version 41 or later: a save of 40 takes the INI's values again");
	bool live = true;
	for (UInt32 i = 197; i <= 207; ++i) {  // the invaders' after them: Spawns
		live = live && kLinkSettings[i].effect == walkers::LinkEffect::Live;
	}
	Check(live, "all read where they are used: live");
}

void TestOnboarding() {
	std::printf("The onboarding in LINK (4.24a, 2026-11-20)\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	const int show = IndexOf("ini_onboarding_show");
	Check(show == 231, "231 - no index before it moved (the necromancers' fourteen came after it)");
	Check(kLinkSettings[show].kind == walkers::LinkKind::Toggle && kLinkSettings[show].effect == walkers::LinkEffect::Live,
	      "a toggle read where it is used");
	Check(walkers::LinkValue(rise, replace, show) == 1.0, "the INI's default: on");
	Check(walkers::SetLinkValue(rise, replace, show, 0.0) && !rise.onboarding.show &&
	          walkers::LinkValue(rise, replace, show) == 0.0,
	      "off from the menu, read back as 0");
	Check(walkers::SetLinkValue(rise, replace, show, 1.0) && rise.onboarding.show, "on again: the chain comes at the next quiet frame");
	Check(!walkers::SetLinkValue(rise, replace, show, 1.0), "the same value: no change");
	bool header = false;
	for (const walkers::LinkHeader& h : walkers::kLinkHeaders) {
		header = header || (std::strcmp(h.title, "Onboarding") == 0 && h.before == 231);
	}
	Check(header, "a header \"Onboarding\" before it");
	Check(walkers::LinkIndexOf("ini_onboarding_show") == 231 && walkers::LinkIndexOf("ini_walkers_mode") == 208 &&
	          walkers::LinkIndexOf("ini_daedra_mode") == 209 && walkers::LinkIndexOf("ini_nothing") == -1,
	      "LinkIndexOf finds a variable by name, -1 for none");
}

void TestGrabbedTogether() {
	std::printf("Grabbed together in LINK (4.25, 2026-12-01)\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	const int people = IndexOf("ini_grab_people");
	const int holders = IndexOf("ini_grab_max_holders");
	const int holdMode = IndexOf("ini_grab_hold_mode");
	const int most = IndexOf("ini_walkers_most_at_once");
	const int lying = IndexOf("ini_corpses_most_lying");
	Check(people == 247 && holders == 248 && holdMode == 249 && most == 250 && lying == 251 &&
	          static_cast<UInt32>(lying) == kLinkSettingCount - 1,
	      "247 to 251 at the table's end - no index before them moved");
	{
		walkers::RiseSettings lyingRise;
		walkers::ReplaceSettings lyingReplace;
		Check(kLinkSettings[lying].kind == walkers::LinkKind::Slider && kLinkSettings[lying].min == 0 &&
		          kLinkSettings[lying].max == 200 && kLinkSettings[lying].effect == walkers::LinkEffect::Live &&
		          walkers::LinkValue(lyingRise, lyingReplace, lying) == 0.0 &&
		          walkers::SetLinkValue(lyingRise, lyingReplace, lying, 30.0) && lyingRise.corpses.mostLying == 30,
		      "MostLying a slider 0 to 200, 0 (no limit) by default, set from the menu, read live");
	}
	{
		walkers::RiseSettings capRise;
		walkers::ReplaceSettings capReplace;
		bool capHeader = false;
		for (const walkers::LinkHeader& h : walkers::kLinkHeaders) {
			capHeader = capHeader || (std::strcmp(h.title, "Walkers - how many at once") == 0 && h.before == 250);
		}
		Check(capHeader && kLinkSettings[most].kind == walkers::LinkKind::Slider && kLinkSettings[most].min == 0 &&
		          kLinkSettings[most].max == 250 && kLinkSettings[most].effect == walkers::LinkEffect::Live &&
		          walkers::LinkValue(capRise, capReplace, most) == 100.0 &&
		          walkers::SetLinkValue(capRise, capReplace, most, 60.0) && capRise.cap.most == 60 &&
		          walkers::SetLinkValue(capRise, capReplace, most, 0.0) && capRise.cap.most == 0,
		      "MostAtOnce under its own header: a slider 0 to 250, 100 by default, set from the menu, 0 no limit, read live");
	}
	Check(kLinkSettings[holdMode].kind == walkers::LinkKind::Slider && kLinkSettings[holdMode].min == 0 &&
	          kLinkSettings[holdMode].max == 2 && kLinkSettings[holdMode].effect == walkers::LinkEffect::Live &&
	          walkers::LinkValue(rise, replace, holdMode) == 1.0 && walkers::SetLinkValue(rise, replace, holdMode, 2.0) &&
	          rise.grab.holdMode == 2,
	      "HoldMode a slider 0 to 2, 1 by default, set from the menu, read live (4.31)");
	bool header = false;
	for (const walkers::LinkHeader& h : walkers::kLinkHeaders) {
		header = header || (std::strcmp(h.title, "Grabbed - people and crowds") == 0 && h.before == 247);
	}
	Check(header, "a header \"Grabbed - people and crowds\" before them");
	Check(kLinkSettings[people].kind == walkers::LinkKind::Toggle && kLinkSettings[holders].kind == walkers::LinkKind::Slider &&
	          kLinkSettings[holders].min == 1 && kLinkSettings[holders].max == 4,
	      "People a toggle, MaxHolders a slider 1 to 4");
	Check(walkers::LinkValue(rise, replace, people) == 1.0 && walkers::LinkValue(rise, replace, holders) == 4.0,
	      "both read: on and 4 by default");
	Check(walkers::SetLinkValue(rise, replace, people, 0.0) && !rise.grab.people &&
	          walkers::SetLinkValue(rise, replace, holders, 2.0) && rise.grab.maxHolders == 2,
	      "each set from the menu");
	Check(kLinkSettings[people].effect == walkers::LinkEffect::Live &&
	          kLinkSettings[holders].effect == walkers::LinkEffect::Live,
	      "both read live");
}

void TestNecromancers() {
	std::printf("The necromancers in LINK (4.23 B, 2026-11-20)\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	const int mode = IndexOf("ini_necro_mode");
	const int within = IndexOf("ini_necro_rise_within");
	const int join = IndexOf("ini_necro_siege_join");
	Check(mode == 232 && within == 245 && join == 246,
	      "232 to 246 where they were - no index before them moved");
	bool header = false;
	for (const walkers::LinkHeader& h : walkers::kLinkHeaders) {
		header = header || (std::strcmp(h.title, "Necromancers") == 0 && h.before == 232);
	}
	Check(header, "a header \"Necromancers\" before them");
	bool live = true;
	for (int i = mode + 1; i <= join; ++i) {
		live = live && kLinkSettings[i].effect == walkers::LinkEffect::Live;
	}
	Check(live, "the other fourteen read where they are used");
	Check(kLinkSettings[mode].effect == walkers::LinkEffect::Spawns,
	      "Mode as the other two switches: the walkers' alliance with Daedra 2 set anew (KindLogic.h WalkersAllied)");
	Check(walkers::LinkValue(rise, replace, mode) == 0.0, "Mode: off by default");
	Check(walkers::SetLinkValue(rise, replace, mode, 1.0) && rise.invaders.necromancers, "on from the menu");
	const int bands = IndexOf("ini_necro_bands_per_day");
	Check(walkers::LinkValue(rise, replace, bands) == 100.0, "bands a day 1.0 held as 100");
	Check(walkers::SetLinkValue(rise, replace, bands, 250.0) && std::fabs(rise.necro.bandsPerDay - 2.5f) < 1e-5f,
	      "250 from the menu: 2.5 a day");
	const int bossesMin = IndexOf("ini_necro_bosses_min");
	Check(walkers::SetLinkValue(rise, replace, bossesMin, 9.0) && rise.necro.bossesMin == 5, "9 from a script: 5, the slider's end");
	const int pace = IndexOf("ini_necro_pace_by_living");
	Check(walkers::SetLinkValue(rise, replace, pace, 0.0) && !rise.necro.paceByLiving, "the pace by the living off");
	Check(walkers::SetLinkValue(rise, replace, within, 12000.0) && rise.necro.riseWithin == 12000.0f, "RiseWithin 12000");
	Check(walkers::LinkValue(rise, replace, join) == 50.0, "SiegeJoinPercent 50 by default (decided 13)");
	Check(walkers::SetLinkValue(rise, replace, join, 100.0) && rise.necro.siegeJoinPercent == 100 &&
	          walkers::SetLinkValue(rise, replace, join, 0.0) && rise.necro.siegeJoinPercent == 0,
	      "allies join always, or never");
}

void TestInvaders() {
	std::printf("Who comes in LINK (4.22 step 1, 4.24; 2026-11-20)\n");
	walkers::RiseSettings rise;
	walkers::ReplaceSettings replace;
	const int walkersMode = IndexOf("ini_walkers_mode");
	const int daedraMode = IndexOf("ini_daedra_mode");
	const int share = IndexOf("ini_daedra_share_percent");
	const int summons = IndexOf("ini_daedra_summons");
	Check(walkersMode == 208 && daedraMode == 209 && share == 210 && summons == 211,
	      "the Walkers switch before the Daedra's three, 208 to 211");
	Check(IndexOf("ini_daedra_only_from_oblivion_gates") < 0, "OnlyFromOblivionGates is gone (the Daedra come only out of the gates)");
	Check(walkers::LinkValue(rise, replace, walkersMode) == 1.0 && walkers::LinkValue(rise, replace, daedraMode) == 0.0 &&
	          walkers::LinkValue(rise, replace, share) == 50.0 && walkers::LinkValue(rise, replace, summons) == 0.0,
	      "the INI's defaults: Walkers 1, Daedra 0, SharePercent 50, Summons 0");
	Check(walkers::SetLinkValue(rise, replace, walkersMode, 2.0) && rise.invaders.walkers == walkers::WalkersMode::Apocalypse &&
	          walkers::LinkValue(rise, replace, walkersMode) == 2.0,
	      "Walkers 2 from the menu: the apocalypse, read back as 2");
	Check(walkers::SetLinkValue(rise, replace, walkersMode, 0.0) && rise.invaders.walkers == walkers::WalkersMode::Off &&
	          walkers::SetLinkValue(rise, replace, walkersMode, 7.0) && rise.invaders.walkers == walkers::WalkersMode::Apocalypse,
	      "Walkers 0 off; above the slider: held to 2");
	Check(walkers::SetLinkValue(rise, replace, daedraMode, 1.0) && rise.invaders.daedra == walkers::DaedraMode::Enemies &&
	          walkers::LinkValue(rise, replace, daedraMode) == 1.0,
	      "Daedra 1 from the menu: enemies, read back as 1");
	Check(walkers::SetLinkValue(rise, replace, daedraMode, 7.0) && rise.invaders.daedra == walkers::DaedraMode::Allies,
	      "above the slider: held to 2, the allies");
	Check(walkers::SetLinkValue(rise, replace, share, 30.0) && rise.invaders.daedraPercent == 30 &&
	          walkers::SetLinkValue(rise, replace, summons, 1.0) && rise.invaders.summons,
	      "the share and the summons set");
	Check(kLinkSettings[walkersMode].effect == walkers::LinkEffect::Spawns &&
	          kLinkSettings[daedraMode].effect == walkers::LinkEffect::Spawns &&
	          kLinkSettings[share].effect == walkers::LinkEffect::Spawns &&
	          kLinkSettings[summons].effect == walkers::LinkEffect::Spawns,
	      "all four change the spawns: the lists written anew");
	Check(kLinkSettings[walkersMode].kind == walkers::LinkKind::Slider && kLinkSettings[walkersMode].min == 0.0f &&
	          kLinkSettings[walkersMode].max == 2.0f && kLinkSettings[daedraMode].min == 0.0f &&
	          kLinkSettings[daedraMode].max == 2.0f,
	      "both switches are sliders 0 to 2");
	const int until = IndexOf("ini_daedra_everywhere_until_gates");
	const int hours = IndexOf("ini_daedra_band_hours");
	const int smallest = IndexOf("ini_daedra_band_min");
	const int largest = IndexOf("ini_daedra_band_max");
	Check(until == 212 && hours == 213 && smallest == 214 && largest == 215,
	      "the gates' four after them, 212 to 215 (the indices from here on did not move)");
	Check(walkers::LinkValue(rise, replace, until) == 0.0 &&
	          walkers::LinkValue(rise, replace, hours) == 12.0 && walkers::LinkValue(rise, replace, smallest) == 4.0 &&
	          walkers::LinkValue(rise, replace, largest) == 9.0,
	      "the defaults: no fallback, 12 hours, 4 to 9");
	Check(walkers::SetLinkValue(rise, replace, until, 1.0) && rise.bands.everywhereUntilGatesOpen &&
	          walkers::SetLinkValue(rise, replace, hours, 6.0) && rise.bands.everyHours == 6.0f,
	      "everywhere until a gate opens, every 6 hours, from the menu");
	Check(kLinkSettings[hours].effect == walkers::LinkEffect::Live,
	      "the bands' numbers are read live");
	{
		const walkers::LinkHeader* who = nullptr;
		const walkers::LinkHeader* daedraHeader = nullptr;
		for (const walkers::LinkHeader& h : walkers::kLinkHeaders) {
			who = std::strcmp(h.title, "Who comes") == 0 ? &h : who;
			daedraHeader = std::strcmp(h.title, "Daedra from Oblivion") == 0 ? &h : daedraHeader;
		}
		Check(who != nullptr && who->before == 208 && daedraHeader != nullptr && daedraHeader->before == 210,
		      "a header \"Who comes\" before the two switches, \"Daedra from Oblivion\" before the share");
	}
	const int bosses = IndexOf("ini_replace_keep_bosses");
	const int hard = IndexOf("ini_replace_keep_hard");
	const int high = IndexOf("ini_replace_keep_high");
	Check(bosses == 216 && hard == 217 && high == 218, "the boss guard's three after them, 216 to 218");
	Check(walkers::LinkValue(rise, replace, bosses) == 1.0 && walkers::LinkValue(rise, replace, hard) == 0.0 &&
	          walkers::LinkValue(rise, replace, high) == 0.0,
	      "the defaults: bosses stay, Hard and High not (Nadi, 2026-11-16)");
	Check(walkers::SetLinkValue(rise, replace, hard, 1.0) && replace.bosses.keepHard &&
	          walkers::SetLinkValue(rise, replace, bosses, 0.0) && !replace.bosses.keepBosses,
	      "set from the menu");
	Check(kLinkSettings[bosses].effect == walkers::LinkEffect::Spawns && kLinkSettings[high].effect == walkers::LinkEffect::Spawns,
	      "each rewrites the lists at once");
	const int within = IndexOf("ini_dungeons_new_within");
	Check(within == 219 && walkers::LinkValue(rise, replace, within) == 60000.0 &&
	          walkers::SetLinkValue(rise, replace, within, 20000.0) && rise.dungeons.newPlacesWithin == 20000.0f,
	      "NewPlacesWithin at 219, 60000 by default, set from the menu");
	const int legion = IndexOf("ini_guards_legion_distance");
	const int daedric = IndexOf("ini_disguise_daedric");
	const int nearer = IndexOf("ini_disguise_daedric_near");
	const int forget = IndexOf("ini_disguise_daedric_forget");
	const int march = IndexOf("ini_daedra_march_weather");
	const int marchUnits = IndexOf("ini_daedra_march_weather_distance");
	Check(legion == 225 && daedric == 226 && nearer == 227 && forget == 228 && march == 229 && marchUnits == 230,
	      "4.22 ideas 10, 7 and 9 after them, 225 to 230");
	Check(walkers::LinkValue(rise, replace, legion) == 16000.0 && walkers::LinkValue(rise, replace, daedric) == 1.0 &&
	          walkers::LinkValue(rise, replace, nearer) == 200.0 && walkers::LinkValue(rise, replace, forget) == 60.0 &&
	          walkers::LinkValue(rise, replace, march) == 0.0 && walkers::LinkValue(rise, replace, marchUnits) == 12000.0,
	      "the defaults: the Legion at 16000, the disguise on at 200 and 60 s, the weather off at 12000");
	Check(walkers::SetLinkValue(rise, replace, legion, 8000.0) && rise.guards.legionUnits == 8000.0f &&
	          walkers::SetLinkValue(rise, replace, daedric, 0.0) && !rise.daedric.enabled &&
	          walkers::SetLinkValue(rise, replace, nearer, 300.0) && rise.daedric.nearUnits == 300.0f &&
	          walkers::SetLinkValue(rise, replace, forget, 30.0) && rise.daedric.forgetSeconds == 30.0f &&
	          walkers::SetLinkValue(rise, replace, march, 1.0) && rise.march.enabled &&
	          walkers::SetLinkValue(rise, replace, marchUnits, 6000.0) && rise.march.units == 6000.0f,
	      "each set from the menu");
	bool live = true;
	for (int i = legion; i <= marchUnits; ++i) {
		live = live && kLinkSettings[i].effect == walkers::LinkEffect::Live;
	}
	Check(live, "all six read live");
	Check(walkers::kLinkVersion == 57.0, "the version 57 (MostLying 0 by default, 2026-12-18)");
}

void TestPageTest() {
	std::printf("The test switch that opens LINK's page\n");
	using walkers::LinkPageDoes;
	using walkers::LinkPageTest;
	Check(LinkPageTest(0.0f, 0.0f, 100.0f) == LinkPageDoes::Nothing && LinkPageTest(-1.0f, 0.0f, 100.0f) == LinkPageDoes::Nothing,
	      "TestLinkPage 0 (the default): never");
	Check(LinkPageTest(20.0f, 18.0f, 19.0f) == LinkPageDoes::Nothing, "before its second: nothing");
	Check(LinkPageTest(20.0f, 19.0f, 20.0f) == LinkPageDoes::Show, "at its second: the page is shown");
	Check(LinkPageTest(20.0f, 20.0f, 21.0f) == LinkPageDoes::Nothing, "shown once");
	Check(LinkPageTest(20.0f, 24.0f, 20.0f + walkers::kLinkPageOpenSeconds) == LinkPageDoes::Return,
	      "five seconds on: its Return button's script");
	Check(LinkPageTest(20.0f, 25.0f, 26.0f) == LinkPageDoes::Nothing && LinkPageTest(20.0f, 100.0f, 101.0f) == LinkPageDoes::Nothing,
	      "then nothing more");
	Check(walkers::kLinkShowPageLocalId == 0x000832 && walkers::kLinkPageReturnLocalId == 0x012DA0,
	      "the two scripts of LINK.esp by their IDs (LINK++ as installed, read 2026-11-14)");
}

}  // namespace

int main() {
	TestTable();
	TestValues();
	TestEffects();
	TestStart();
	TestEmpty();
	TestFiles();
	TestSliders();
	TestPageTest();
	TestHeadshotsCorpsesLeash();
	TestInvaders();
	TestOnboarding();
	TestNecromancers();
	TestGrabbedTogether();
	if (g_failures != 0) {
		std::printf("%d failed\n", g_failures);
		return 1;
	}
	std::printf("all passed\n");
	return 0;
}
