// Reproducible weapon damage test for UT (Android debug tool).
//
// Runs only when the game's System folder holds a file named SE-DamageTest.txt. It holds one bot
// in place in front of the player and fires every UT weapon at it, at several distances and aim
// points, logging (logcat tag "DamageTest") per shot: the damage the bot took, how many times its
// TakeDamage ran, and the projectile touches and wall hits around it. Everything here goes through
// the game's own UnrealScript: exec commands for the player, and the bot's own Health.
//
// Lines of SE-DamageTest.txt, all optional:
//   shots=N        shots per case (default 3)
//   weapons=a,b    only these weapons (substring of the class name, e.g. flak,enforcer)
//   dists=100,250  distances in unreal units (default 120,300,600)
//   strafe=60      the bot runs side to side 60 units around its spot (aim follows it)
//   watch=1        no test: god mode and collision debug view, the bots play normally

#include "Precomp.h"
#include "Engine.h"
#include "Package/PackageManager.h"
#include "Packages/Core/UClass.h"
#include "Packages/Engine/Actors/UActor.h"
#include "Packages/Engine/Actors/Pawn/UPawn.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Actors/Inventory/UWeapon.h"
#include "Packages/Engine/Actors/Info/ULevelInfo.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "Packages/Engine/UViewport.h"
#include "VM/Frame.h"
#include "VM/ScriptCall.h"
#include <android/log.h>
#include <fstream>
#include <sstream>

#define DTLOG(...) __android_log_print(ANDROID_LOG_INFO, "DamageTest", __VA_ARGS__)

namespace
{
	struct WeaponCase { const char* cls; int group; bool alt; const char* label; float wait; };

	const WeaponCase AllWeapons[] =
	{
		{ "ImpactHammer", 1, false, "hammer", 1.6f },
		{ "enforcer", 2, false, "enforcer", 0.9f },
		{ "ut_biorifle", 3, false, "bio", 1.6f },
		{ "ut_biorifle", 3, true, "bio-alt", 2.4f },
		{ "ShockRifle", 4, false, "shock", 1.2f },
		{ "ShockRifle", 4, true, "shock-alt", 1.6f },
		{ "PulseGun", 5, false, "pulse-ball", 1.2f },
		{ "PulseGun", 5, true, "pulse-beam", 1.2f },
		{ "ripper", 6, false, "ripper", 1.4f },
		{ "ripper", 6, true, "ripper-alt", 1.4f },
		{ "minigun2", 7, false, "minigun", 1.4f },
		{ "ut_flakcannon", 8, false, "flak", 1.4f },
		{ "ut_flakcannon", 8, true, "flak-alt", 1.8f },
		{ "ut_eightball", 9, false, "rocket", 2.0f },
		{ "SniperRifle", 10, false, "sniper", 1.4f },
	};

	// Aim point on the target, as a fraction of its collision height above its center, and a sideways
	// offset as a fraction of its radius.
	struct AimCase { float up; float side; const char* label; };
	const AimCase Aims[] =
	{
		{ 0.0f, 0.0f, "center" },
		{ 0.6f, 0.0f, "chest" },
		{ -0.6f, 0.0f, "legs" },
		{ 0.0f, 0.6f, "side" },
	};

	enum class Phase { Off, Wait, Setup, Switch, Aim, Fired, Done };

	struct State
	{
		Phase phase = Phase::Wait;
		float timer = 0.0f;
		bool checkedFile = false;
		int shots = 3;
		bool watch = false;
		float strafe = 0.0f; // side to side range of the bot, 0 = holds still
		float strafeDir = 1.0f;
		std::vector<float> dists = { 120.0f, 300.0f, 600.0f };
		std::vector<std::string> weaponFilter;

		std::vector<WeaponCase> weapons;
		size_t weaponIndex = 0, distIndex = 0, aimIndex = 0;
		int shot = 0;

		UPawn* bot = nullptr;
		vec3 forward;
		vec3 botSpot;
		vec3 playerSpot;

		// Per shot
		int takeDamageCalls = 0;
		int takeDamageSum = 0;
		int touches = 0;
		int processTouches = 0;
		int hitWalls = 0;
		int adjustCalls = 0;
		int projectiles = 0;
		std::vector<UActor*> projList;
		std::vector<float> projMin2D, projMinZ;
		std::vector<int> projTouched;
		int traceHits = 0;
		int healthBefore = 0;

		// Totals for the summary line of each case
		int caseDamage = 0;
		int caseZero = 0;
	} S;

	std::string Lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

	bool IsBot(UActor* a) { return a && !a->bDeleteMe() && a->IsA("Bot"); }

	void Exec(const std::string& cmd)
	{
		Array<std::string> args;
		std::istringstream in(cmd);
		std::string a;
		while (in >> a) args.push_back(a);
		if (!engine->ExecCommand(args))
			DTLOG("exec failed: %s", cmd.c_str());
	}

	UPawn* FindBot()
	{
		for (UActor* a : engine->Level->Actors)
			if (IsBot(a))
				return static_cast<UPawn*>(a);
		return nullptr;
	}

	void InstallTraces()
	{
		Frame::AddTrace("TakeDamage", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>& args) {
			if (S.bot && instance == S.bot && args.size() > 0)
			{
				S.takeDamageCalls++;
				S.takeDamageSum += args[0].ToInt();
			}
		});
		Frame::AddTrace("ProcessTouch", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>& args) {
			if (S.bot && args.size() > 0 && args[0].ToObject() == S.bot)
			{
				S.processTouches++;
				for (size_t i = 0; i < S.projList.size(); i++)
					if (S.projList[i] == instance) S.projTouched[i] = 1;
			}
		});
		Frame::AddTrace("Touch", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>& args) {
			if (S.bot && args.size() > 0 && args[0].ToObject() == S.bot && UObject::TryCast<UActor>(instance) && static_cast<UActor*>(instance)->IsA("Projectile"))
				S.touches++;
		});
		Frame::AddTrace("HitWall", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>&) {
			UActor* a = UObject::TryCast<UActor>(instance);
			if (S.bot && a && a->IsA("Projectile") && length(a->Location() - S.bot->Location()) < 120.0f)
				S.hitWalls++;
		});
		Frame::AddTrace("PostBeginPlay", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>&) {
			UActor* a = UObject::TryCast<UActor>(instance);
			if (S.bot && a && a->IsA("Projectile") && a->Instigator() != S.bot)
			{
				S.projectiles++;
				S.projList.push_back(a);
				S.projMin2D.push_back(1e9f);
				S.projMinZ.push_back(1e9f);
				S.projTouched.push_back(0);
			}
		});
		Frame::AddTrace("ProcessTraceHit", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>& args) {
			UActor* a = UObject::TryCast<UActor>(instance);
			if (S.bot && a && a->Owner() != S.bot)
				S.traceHits += (args.size() > 0 && args[0].ToObject() == S.bot) ? 100 : 1;
		});
		Frame::AddTrace("AdjustHitLocation", [](UFunction*, UObject* instance, const ArrayView<ExpressionValue>&) {
			if (S.bot && instance == S.bot)
				S.adjustCalls++;
		});
	}

	void ReadConfig(const std::string& path)
	{
		std::ifstream f(path);
		std::string line;
		while (std::getline(f, line))
		{
			if (!line.empty() && line.back() == '\r') line.pop_back();
			auto eq = line.find('=');
			if (eq == std::string::npos) continue;
			std::string key = Lower(line.substr(0, eq)), value = line.substr(eq + 1);
			std::vector<std::string> items;
			std::stringstream ss(value);
			std::string item;
			while (std::getline(ss, item, ',')) if (!item.empty()) items.push_back(item);
			if (key == "watch") S.watch = value == "1";
			else if (key == "strafe") S.strafe = (float)std::atof(value.c_str());
			else if (key == "shots" && !items.empty()) S.shots = std::max(1, std::atoi(items[0].c_str()));
			else if (key == "weapons") for (auto& i : items) S.weaponFilter.push_back(Lower(i));
			else if (key == "dists") { S.dists.clear(); for (auto& i : items) S.dists.push_back((float)std::atof(i.c_str())); }
		}
		for (const WeaponCase& w : AllWeapons)
		{
			bool use = S.weaponFilter.empty();
			for (auto& f : S.weaponFilter) if (Lower(w.label).find(f) != std::string::npos || Lower(w.cls).find(f) != std::string::npos) use = true;
			if (use) S.weapons.push_back(w);
		}
	}

	bool FloorAt(UPlayerPawn* player, const vec3& spot)
	{
		vec3 hitLoc, hitNormal;
		UObject* hit = player->Trace(hitLoc, hitNormal, spot - vec3(0.0f, 0.0f, player->CollisionHeight() + 12.0f), spot, false, vec3(0.0f));
		return hit != nullptr;
	}

	// The direction from the player with the longest open floor; distances beyond it are dropped
	bool PickDirection(UPlayerPawn* player)
	{
		vec3 start = player->Location();
		float best = 0.0f;
		for (int i = 0; i < 32; i++)
		{
			float yaw = i * (2.0f * 3.14159265f / 32.0f);
			vec3 dir(std::cos(yaw), std::sin(yaw), 0.0f);
			float clear = 0.0f;
			for (float d = 60.0f; d <= 1200.0f; d += 30.0f)
			{
				if (!player->FastTrace(start + dir * (d + 40.0f), start) || !FloorAt(player, start + dir * d))
					break;
				clear = d;
			}
			if (i % 8 == 0)
				DTLOG("dir %d: fast60=%d floor60=%d clear=%d at (%.0f %.0f %.0f) physics=%d", i, (int)player->FastTrace(start + dir * 100.0f, start), (int)FloorAt(player, start + dir * 60.0f), (int)clear, start.x, start.y, start.z, (int)player->Physics());
			if (clear > best)
			{
				best = clear;
				S.forward = dir;
			}
		}
		DTLOG("open floor: %d units", (int)best);
		std::vector<float> dists;
		for (float d : S.dists) if (d <= best) dists.push_back(d);
		if (dists.empty())
			return false;
		S.dists = dists;
		S.playerSpot = start;
		return true;
	}

	void HoldPlayer(UPlayerPawn* player)
	{
		player->ReducedDamageType() = NameString("All");
		player->Velocity() = vec3(0.0f);
		player->Acceleration() = vec3(0.0f);
		if (length(player->Location() - S.playerSpot) > 1.0f)
			player->SetLocation(S.playerSpot);
	}

	void HoldBot(float elapsed)
	{
		if (!S.bot) return;
		if (S.strafe > 0.0f && S.phase != Phase::Switch)
		{
			// Run side to side across the line of fire at the bots' ground speed, through the
			// engine's own movement code (MoveSmooth), as a dodging bot does
			vec3 side(-S.forward.y, S.forward.x, 0.0f);
			vec3 rel = S.bot->Location() - S.botSpot;
			float along = rel.x * side.x + rel.y * side.y;
			if (along > S.strafe) S.strafeDir = -1.0f;
			else if (along < -S.strafe) S.strafeDir = 1.0f;
			vec3 delta = side * (400.0f * elapsed * S.strafeDir);
			S.bot->Velocity() = side * (400.0f * S.strafeDir);
			S.bot->Acceleration() = vec3(0.0f);
			S.bot->MoveSmooth(delta);
			if (std::abs(S.bot->Location().z - S.botSpot.z) > 4.0f || length(rel) > S.strafe + 60.0f)
				S.bot->SetLocation(S.botSpot);
			return;
		}
		S.bot->Velocity() = vec3(0.0f);
		S.bot->Acceleration() = vec3(0.0f);
		if (length(S.bot->Location() - S.botSpot) > 1.0f)
			S.bot->SetLocation(S.botSpot);
	}

	void AimAt(UPlayerPawn* player, const AimCase& aim)
	{
		vec3 eye = player->Location() + vec3(0.0f, 0.0f, player->EyeHeight());
		vec3 side(-S.forward.y, S.forward.x, 0.0f);
		vec3 target = S.bot->Location() + vec3(0.0f, 0.0f, aim.up * S.bot->CollisionHeight()) + side * (aim.side * S.bot->CollisionRadius());
		Rotator rot = Rotator::FromVector(target - eye);
		player->ViewRotation() = rot;
		Rotator body = rot;
		body.Pitch = 0;
		player->Rotation() = body;
	}

	std::string WeaponName(UPawn* p)
	{
		return (p && p->Weapon()) ? Lower(p->Weapon()->Class->Name.ToString()) : std::string("none");
	}
}

void AndroidDamageTestTick(float elapsed)
{
	if (S.phase == Phase::Off || S.phase == Phase::Done)
		return;

	if (!S.checkedFile)
	{
		S.checkedFile = true;
		std::string path = engine->LaunchInfo.gameRootFolder + "/System/SE-DamageTest.txt";
		if (!std::ifstream(path))
		{
			S.phase = Phase::Off;
			return;
		}
		ReadConfig(path);
		InstallTraces();
		DTLOG("damage test: %d weapons, %d distances, %d aims, %d shots", (int)S.weapons.size(), (int)S.dists.size(), (int)(sizeof(Aims) / sizeof(Aims[0])), S.shots);
	}

	UPlayerPawn* player = engine->viewport ? UObject::TryCast<UPlayerPawn>(engine->viewport->Actor()) : nullptr;
	if (!player || !engine->Level || !engine->LevelInfo)
		return;

	S.timer += elapsed;
	if (S.phase != Phase::Wait)
	{
		HoldPlayer(player);
		if (!IsBot(S.bot))
		{
			S.bot = FindBot();
			if (S.bot) DTLOG("new bot %s", S.bot->Name.ToString().c_str());
		}
		HoldBot(elapsed);
	}

	switch (S.phase)
	{
	case Phase::Wait:
		if (S.timer < 6.0f || player->Health() <= 0)
			return;
		if (player->Physics() != PHYS_Walking)
		{
			// Waiting for the match to start: "fire" starts it, like pressing fire
			if (S.timer > 8.0f)
			{
				Exec("fire");
				S.timer = 6.0f;
			}
			return;
		}
		player->bCheatsEnabled() = true;
		if (S.watch)
		{
			// Only look: collision cylinders drawn, the player can't be hurt, bots play as usual
			uint32_t foundBits = 0;
			BitfieldBool found = { &foundBits, 1 };
			engine->ConsoleCommand(nullptr, "collisiondebug 1", found);
			player->ReducedDamageType() = NameString("All");
			DTLOG("watch mode");
			S.phase = Phase::Done;
			return;
		}
		if (!PickDirection(player))
		{
			DTLOG("no open direction from the start spot, giving up");
			S.phase = Phase::Done;
			return;
		}
		Exec("loaded");
		S.bot = FindBot();
		if (!S.bot)
			Exec("addbots 1");
		S.phase = Phase::Setup;
		S.timer = 0.0f;
		return;

	case Phase::Setup:
		if (!S.bot)
		{
			if (S.timer > 5.0f) { DTLOG("no bot"); S.phase = Phase::Done; }
			return;
		}
		if (S.timer < 1.0f)
			return;
		{
			// Only the one bot: others would walk into the line of fire
			for (UActor* a : engine->Level->Actors)
				if (IsBot(a) && a != S.bot)
					a->Destroy();
		}
		S.phase = Phase::Switch;
		S.timer = 0.0f;
		Exec("switchweapon " + std::to_string(S.weapons[S.weaponIndex].group));
		return;

	case Phase::Switch:
	{
		const WeaponCase& w = S.weapons[S.weaponIndex];
		if (WeaponName(player) != Lower(w.cls))
		{
			if (S.timer > 4.0f)
			{
				DTLOG("could not switch to %s (have %s), skipping", w.cls, WeaponName(player).c_str());
				S.weaponIndex++;
				S.distIndex = S.aimIndex = 0;
				S.shot = 0;
				if (S.weaponIndex >= S.weapons.size()) { S.phase = Phase::Done; DTLOG("damage test done"); return; }
				S.timer = 0.0f;
				Exec("switchweapon " + std::to_string(S.weapons[S.weaponIndex].group));
			}
			return;
		}
		if (S.timer < 1.0f)
			return;
		S.botSpot = S.playerSpot + S.forward * S.dists[S.distIndex];
		S.bot->SetLocation(S.botSpot);
		S.phase = Phase::Aim;
		S.timer = 0.0f;
		return;
	}

	case Phase::Aim:
		AimAt(player, Aims[S.aimIndex]);
		if (S.timer < 0.25f)
			return;
		Exec("allammo");
		S.bot->Health() = 1000;
		S.healthBefore = S.bot->Health();
		S.takeDamageCalls = S.takeDamageSum = S.touches = S.processTouches = S.hitWalls = S.adjustCalls = S.projectiles = S.traceHits = 0;
		S.projList.clear(); S.projMin2D.clear(); S.projMinZ.clear(); S.projTouched.clear();
		Exec(S.weapons[S.weaponIndex].alt ? "altfire" : "fire");
		S.phase = Phase::Fired;
		S.timer = 0.0f;
		return;

	case Phase::Fired:
	{
		AimAt(player, Aims[S.aimIndex]);
		// Closest approach of each projectile to the bot's axis: inside radius+radius and
		// height+height it must have touched the bot
		for (size_t i = 0; i < S.projList.size(); i++)
		{
			UActor* a = S.projList[i];
			if (!a || a->bDeleteMe()) { S.projList[i] = nullptr; continue; }
			// Closest point of this tick's path (OldLocation to Location) to the bot's axis
			vec3 p0 = a->OldLocation(), p1 = a->Location(), c = S.bot->Location();
			vec3 seg = p1 - p0;
			float segLen2 = seg.x * seg.x + seg.y * seg.y;
			float t = segLen2 > 0.0001f ? std::clamp(((c.x - p0.x) * seg.x + (c.y - p0.y) * seg.y) / segLen2, 0.0f, 1.0f) : 1.0f;
			vec3 d = (p0 + seg * t) - c;
			float d2 = std::sqrt(d.x * d.x + d.y * d.y) - a->CollisionRadius() - S.bot->CollisionRadius();
			float dz = std::abs(d.z) - a->CollisionHeight() - S.bot->CollisionHeight();
			if (std::max(d2, dz) < std::max(S.projMin2D[i], S.projMinZ[i])) { S.projMin2D[i] = d2; S.projMinZ[i] = dz; }
		}
		const WeaponCase& w = S.weapons[S.weaponIndex];
		if (S.timer < w.wait)
			return;
		int damage = IsBot(S.bot) ? S.healthBefore - S.bot->Health() : -1;
		DTLOG("%-10s dist=%4d aim=%-6s shot=%d damage=%4d takeDamage=%d(sum %d) touch=%d processTouch=%d hitWall=%d adjustHit=%d proj=%d trace=%d/%d botEye=%.1f/%.1f",
			w.label, (int)S.dists[S.distIndex], Aims[S.aimIndex].label, S.shot + 1, damage,
			S.takeDamageCalls, S.takeDamageSum, S.touches, S.processTouches, S.hitWalls, S.adjustCalls, S.projectiles, S.traceHits / 100, S.traceHits % 100,
			S.bot ? S.bot->BaseEyeHeight() : 0.0f, S.bot ? S.bot->EyeHeight() : 0.0f);
		{
			std::string pl;
			for (size_t i = 0; i < S.projMin2D.size(); i++)
			{
				char buf[64];
				snprintf(buf, sizeof(buf), " [%s%.0f/%.0f]", S.projTouched[i] ? "T " : "", S.projMin2D[i], S.projMinZ[i]);
				pl += buf;
			}
			if (!pl.empty()) DTLOG("   projectile gaps (side/height, <0 = overlapped the bot):%s", pl.c_str());
		}
		S.caseDamage += std::max(damage, 0);
		if (damage <= 0) S.caseZero++;
		if (IsBot(S.bot)) S.bot->Health() = 1000;

		S.timer = 0.0f;
		S.phase = Phase::Aim;
		if (++S.shot < S.shots)
			return;
		DTLOG("== %s dist=%d aim=%s: total %d, %d of %d shots without damage", w.label, (int)S.dists[S.distIndex], Aims[S.aimIndex].label, S.caseDamage, S.caseZero, S.shots);
		S.shot = 0;
		S.caseDamage = S.caseZero = 0;
		if (++S.aimIndex < sizeof(Aims) / sizeof(Aims[0]))
			return;
		S.aimIndex = 0;
		if (++S.distIndex < S.dists.size())
		{
			S.botSpot = S.playerSpot + S.forward * S.dists[S.distIndex];
			S.bot->SetLocation(S.botSpot);
			return;
		}
		S.distIndex = 0;
		if (++S.weaponIndex >= S.weapons.size())
		{
			DTLOG("damage test done");
			S.phase = Phase::Done;
			return;
		}
		S.phase = Phase::Switch;
		Exec("switchweapon " + std::to_string(S.weapons[S.weaponIndex].group));
		return;
	}

	default:
		return;
	}
}
