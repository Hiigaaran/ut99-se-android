//=============================================================================
// DTBots: adds bots and measures how well they get around (bot route test).
// Every second it samples each bot; a bot that moved less than 64 units in the
// last 4 seconds while alive counts as a stuck second. Logs a summary.
//=============================================================================
class DTBots extends Mutator;

var float Elapsed, NextSample, Duration;
var int DamageEvents, DamageTotal, PBPCount, LosSamples, FireSamples, WeaponFiringSamples;
var bool bDamageRegistered, bDumpedNav;
var int PickupQueries;
var string Snap0[16], Snap1[16];
var float SnapTime[16];
var EPhysics LastPhys[16];
var float LastHurt[16];
var int RoamSamples, RoamStuck, MaxBots;
var int NumBotsWanted, Samples, StuckSamples, Pickups, Kills, FallDeaths;
var vector OldLoc[64];
var Bot Bots[16];
var float Traveled;
var bool bStarted;
var Bot TrkBot[16];
var float TrkFall[16];
var int TrkLines[16];
var int TrkTotal;
var Pawn LastEnemyOf[16];
var name LastStateOf[16];
var string FallInfo[16];
var int Falls;

function PostBeginPlay()
{
	Super.PostBeginPlay();
	NumBotsWanted = 4;
	Duration = 240;
	Enable('Tick');
	PBPCount++;
	log("DTBOTS postbeginplay "$PBPCount);
	if ( !bDamageRegistered )
	{
		bDamageRegistered = true;
		Level.Game.RegisterDamageMutator(self);
	}
}

function MutatorTakeDamage( out int ActualDamage, Pawn Victim, Pawn InstigatedBy, out Vector HitLocation, out Vector Momentum, name DamageType)
{
	if ( Bot(Victim) != None && SlotOf(Bot(Victim)) >= 0 && InstigatedBy != None )
		LastHurt[SlotOf(Bot(Victim))] = Level.TimeSeconds;
	if ( Bot(Victim) != None && Bot(InstigatedBy) != None && Victim != InstigatedBy && bStarted && Duration > 0 )
	{
		DamageEvents++;
		DamageTotal += ActualDamage;
		Log("DTBOTS dmg type="$DamageType$" amt="$ActualDamage$" dist="$int(VSize(Victim.Location - InstigatedBy.Location))$" wpn="$InstigatedBy.Weapon.Class.Name);
	}
	if ( Bot(Victim) != None && (InstigatedBy == None || InstigatedBy == Victim) && bStarted )
		Log("DTBOTS selfdmg "$Victim.PlayerReplicationInfo.PlayerName$" type="$DamageType$" amt="$ActualDamage$" instig="$InstigatedBy$" hp="$Victim.Health$" zone="$Victim.Region.Zone$" wpn="$Victim.Weapon);
	if ( NextDamageMutator != None )
		NextDamageMutator.MutatorTakeDamage(ActualDamage, Victim, InstigatedBy, HitLocation, Momentum, DamageType);
}

function bool HandlePickupQuery(Pawn Other, Inventory item, out byte bAllowPickup)
{
	PickupQueries++;
	if ( PickupQueries % 500 == 0 )
		Log("DTBOTS pickupquery "$PickupQueries$" "$Other$" "$item$" state="$item.GetStateName()$" otherState="$Other.GetStateName());
	if ( Other.IsA('Bot') )
		Pickups++;
	return Super.HandlePickupQuery(Other, item, bAllowPickup);
}

function ScoreKill(Pawn Killer, Pawn Other)
{
	if ( Killer != None && Killer != Other )
		Kills++;
	else if ( Other != None && Other.IsA('Bot') )
	{
		FallDeaths++;
		Log("DTBOTS suicide "$Other.PlayerReplicationInfo.PlayerName$" killer="$Killer$" at="$int(Other.Location.X)$","$int(Other.Location.Y)$","$int(Other.Location.Z)$" zone="$Other.Region.Zone$" phys="$Other.Physics$" vel="$int(Other.Velocity.Z)$" state="$Other.GetStateName()$" wpn="$Other.Weapon);
	}
	Super.ScoreKill(Killer, Other);
}

function LogLeaveWater(Bot B)
{
	local vector WallN, Dir, AccDir, HitLocation, HitNormal, Extent, Start;
	local actor A1, A2, A3;
	local float d1, d2;
	local bool bCan;

	bCan = B.CheckWaterJump(WallN);
	Dir = vector(B.Rotation);
	Dir.Z = 0;
	Dir = Normal(Dir);
	AccDir = B.Acceleration;
	AccDir.Z = 0;
	AccDir = Normal(AccDir);
	A1 = B.Trace(HitLocation, HitNormal, B.Location + 200 * Dir, B.Location, false);
	d1 = VSize(HitLocation - B.Location);
	if ( A1 == None ) d1 = 999;
	Extent = B.CollisionRadius * vect(1,1,0);
	Extent.Z = B.CollisionHeight;
	A2 = B.Trace(HitLocation, HitNormal, B.Location + 200 * Dir, B.Location, false, Extent);
	d2 = VSize(HitLocation - B.Location);
	if ( A2 == None ) d2 = 999;
	Start = B.Location;
	Start.Z += 1.1 * B.MaxStepHeight;
	A3 = B.Trace(HitLocation, HitNormal, Start + 2 * B.CollisionRadius * Dir, Start, true);
	Log("DTBOTS leavewater "$B.PlayerReplicationInfo.PlayerName$" can="$bCan$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" wallDist0="$int(d1)$" wallDistExt="$int(d2)$" n="$HitNormal$" up="$A3$" faceVsAcc="$(Dir dot AccDir)$" acc="$int(VSize(B.Acceleration))$" destDz="$int(B.Destination.Z - B.Location.Z)$" vel="$int(B.Velocity.Z)$" state="$B.GetStateName()$" upAndOut="$B.bUpAndOut);
}

function string SnapOf(Bot B)
{
	return B.GetStateName()$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" phys="$B.Physics$" vel="$int(B.Velocity.X)$","$int(B.Velocity.Y)$","$int(B.Velocity.Z)$" acc="$int(B.Acceleration.X)$","$int(B.Acceleration.Y)$" mt="$B.MoveTarget$" dest="$int(B.Destination.X)$","$int(B.Destination.Y)$","$int(B.Destination.Z)$" cj="$B.bCanJump$" enemy="$(B.Enemy != None)$" anim="$B.AnimSequence;
}

function TrackSlime()
{
	local Pawn P;
	local Bot B;
	local int i;

	if ( !bStarted )
		return;
	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		B = Bot(P);
		if ( B == None )
			continue;
		i = SlotOf(B);
		if ( i < 0 )
			continue;
		if ( B.Physics == PHYS_Swimming )
			Log("DTBOTS sw "$B.PlayerReplicationInfo.PlayerName$" t="$int(10 * Level.TimeSeconds)$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" d="$int(B.Destination.X - B.Location.X)$","$int(B.Destination.Y - B.Location.Y)$","$int(B.Destination.Z - B.Location.Z)$" v="$int(B.Velocity.X)$","$int(B.Velocity.Y)$","$int(B.Velocity.Z)$" a="$int(VSize(B.Acceleration))$" mt="$B.MoveTarget$" mtimer="$B.MoveTimer$" st="$B.GetStateName()$" fw="$B.bFromWall$" hp="$B.Health);
		if ( B.Physics == PHYS_Swimming && LastPhys[i] != PHYS_Swimming && B.Region.Zone.bPainZone )
		{
			Log("DTBOTS enterslime "$B.PlayerReplicationInfo.PlayerName$" now: "$SnapOf(B)$" hurtAgo="$(Level.TimeSeconds - LastHurt[i]));
			Log("DTBOTS enterslime   last: "$Snap0[i]);
			Log("DTBOTS enterslime   0.3s: "$Snap1[i]);
		}
		if ( B.Physics == PHYS_Falling && LastPhys[i] == PHYS_Walking )
		{
			FallInfo[i] = "t="$int(10 * Level.TimeSeconds)$" st="$B.GetStateName()$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" vel="$int(B.Velocity.X)$","$int(B.Velocity.Y)$","$int(B.Velocity.Z)$" dest="$int(B.Destination.X)$","$int(B.Destination.Y)$","$int(B.Destination.Z)$" mt="$B.MoveTarget$" hurtAgo="$int(10 * (Level.TimeSeconds - LastHurt[i]));
			Falls++;
			Log("DTBOTS fall "$B.PlayerReplicationInfo.PlayerName$" "$FallInfo[i]$" jumpz="$int(B.Velocity.Z)$" cj="$B.bCanJump);
		}
		if ( B.Physics == PHYS_Swimming && LastPhys[i] == PHYS_Falling && B.Region.Zone.bPainZone && (FallInfo[i] != "") )
		{
			Log("DTBOTS slimefall "$B.PlayerReplicationInfo.PlayerName$" t="$int(10 * Level.TimeSeconds)$" from "$FallInfo[i]);
			FallInfo[i] = "";
		}
		if ( B.Physics == PHYS_Walking && LastPhys[i] == PHYS_Falling )
			Log("DTBOTS land "$B.PlayerReplicationInfo.PlayerName$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" st="$B.GetStateName());
		if ( B.Physics == PHYS_Walking )
			FallInfo[i] = "";
		if ( B.Physics == PHYS_Falling && LastPhys[i] == PHYS_Walking && B.Location.X > -1150 && B.Location.X < -600 && B.Location.Y > -2300 && B.Location.Y < -1600 )
			Log("DTBOTS fallstart "$B.PlayerReplicationInfo.PlayerName$" now: "$SnapOf(B)$" last: "$Snap0[i]);
		if ( B.Physics == PHYS_Falling && LastPhys[i] == PHYS_Swimming )
			LogLeaveWater(B);
		LastPhys[i] = B.Physics;
		if ( B.Physics != PHYS_Swimming )
		{
			if ( Level.TimeSeconds - SnapTime[i] > 0.3 )
			{
				Snap1[i] = Snap0[i];
				SnapTime[i] = Level.TimeSeconds;
			}
			Snap0[i] = SnapOf(B);
		}
	}
}

function ProbeFloor(vector P)
{
	local vector HitLocation, HitNormal, Extent;
	local actor A, A0;
	local vector HL0, HN0;

	Extent = vect(17,17,39);
	A = Trace(HitLocation, HitNormal, P - vect(0,0,32.5), P, false, Extent);
	A0 = Trace(HL0, HN0, P - vect(0,0,200), P, false);
	Log("DTBOTS floor at "$int(P.X)$","$int(P.Y)$","$int(P.Z)$" ext: "$A$" dz="$(HitLocation.Z - P.Z)$" n="$HitNormal$" | point: "$A0$" dz="$(HL0.Z - P.Z)$" n="$HN0);
}

function ProbeSurface(vector XY)
{
	local Actor Probe;
	local int z;
	local ZoneInfo Last;
	local string S;
	local vector P;

	Probe = Spawn(class'DTProbe',,, XY + vect(0,0,-1200));
	if ( Probe == None )
	{
		Log("DTBOTS probe failed");
		return;
	}
	Last = None;
	for ( z = -1340; z <= -1200; z += 1 )
	{
		P = XY;
		P.Z = z;
		Probe.SetLocation(P);
		if ( Probe.Region.Zone != Last )
		{
			S = S$" z="$z$":"$Probe.Region.Zone.Name$"/water="$Probe.Region.Zone.bWaterZone;
			Last = Probe.Region.Zone;
		}
	}
	Log("DTBOTS surface at "$int(XY.X)$","$int(XY.Y)$S);
	Probe.Destroy();
}

function DumpPainNav()
{
	local NavigationPoint N;
	local int i, NumUp;
	local actor Start, End;
	local int Dist, Flags, Radius, Height;
	local string S;

	for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
		if ( N.Region.Zone.bPainZone || N.Region.Zone.bWaterZone || N.Location.Z < -1200 || N.bSpecialCost || (N.Location.X > -1150 && N.Location.X < -600 && N.Location.Y > -2300 && N.Location.Y < -1600) )
		{
			S = "";
			NumUp = 0;
			for ( i = 0; i < 16; i++ )
			{
				if ( N.UpstreamPaths[i] == -1 )
					break;
				NumUp++;
			}
			for ( i = 0; i < 16; i++ )
			{
				if ( N.Paths[i] == -1 )
					break;
				N.DescribeSpec(N.Paths[i], Start, End, Flags, Dist);
				S = S$" "$End.Name$"/f"$Flags;
			}
			Log("DTBOTS painnav "$N.Name$" class="$N.Class.Name$" at="$int(N.Location.X)$","$int(N.Location.Y)$","$int(N.Location.Z)$" zone="$N.Region.Zone$" pain="$N.Region.Zone.bPainZone$" special="$N.bSpecialCost$" extra="$N.ExtraCost$" upstream="$NumUp$" out:"$S);
		}
}

function LogSwim(Bot B)
{
	local vector WallN, Dir, CheckPoint, Extent, HitLocation, HitNormal, Start;
	local actor HitActor, HitActor2;
	local bool bCan;

	bCan = B.CheckWaterJump(WallN);
	Dir = vector(B.Rotation);
	Dir.Z = 0;
	Dir = Normal(Dir);
	CheckPoint = B.Location + B.CollisionRadius * Dir;
	Extent = B.CollisionRadius * vect(1,1,0);
	Extent.Z = B.CollisionHeight;
	HitActor = Trace(HitLocation, HitNormal, CheckPoint, B.Location, true, Extent);
	Start = B.Location;
	Start.Z += 1.1 * B.MaxStepHeight;
	HitActor2 = Trace(HitLocation, HitNormal, Start + 2 * B.CollisionRadius * Dir, Start, true);
	Log("DTBOTS swim "$B.PlayerReplicationInfo.PlayerName$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" state="$B.GetStateName()$" can="$bCan$" hit1="$HitActor$" hit2="$HitActor2$" foot="$B.FootRegion.Zone.bWaterZone$" head="$B.HeadRegion.Zone.bWaterZone$" vel="$int(B.Velocity.X)$","$int(B.Velocity.Y)$","$int(B.Velocity.Z)$" acc="$int(B.Acceleration.X)$","$int(B.Acceleration.Y)$","$int(B.Acceleration.Z)$" dest="$int(B.Destination.Z - B.Location.Z)$" mt="$B.MoveTarget$" hp="$B.Health);
}

function string NearInfo(Bot B)
{
	local NavigationPoint N, Best;
	local Mover M, BestM;
	local Inventory I, BestI;
	local float D, BestD, BestMD;
	local string S;

	BestD = 100000;
	for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
	{
		D = VSize(N.Location - B.Location);
		if ( D < BestD )
		{
			BestD = D;
			Best = N;
		}
	}
	if ( Best != None )
		S = Best.Name$"/"$int(BestD);
	BestMD = 100000;
	ForEach AllActors(class'Mover', M)
	{
		D = VSize(M.Location - B.Location);
		if ( D < BestMD )
		{
			BestMD = D;
			BestM = M;
		}
	}
	BestD = 150;
	ForEach RadiusActors(class'Inventory', I, 150, B.Location)
	{
		if ( I.Owner == None && VSize(I.Location - B.Location) < BestD )
		{
			BestD = VSize(I.Location - B.Location);
			BestI = I;
		}
	}
	if ( BestI != None )
		S = S$" item="$BestI.Name$"/"$int(BestD)$"/"$BestI.GetStateName()$"/hidden="$BestI.bHidden$"/desire="$BestI.BotDesireability(B)$"/coll="$BestI.bCollideActors;
	if ( BestM != None && BestMD < 600 )
		S = S$" mover="$BestM.Name$"/"$int(BestMD)$"/"$BestM.GetStateName()$"/key"$BestM.KeyNum$"/base="$(B.Base == BestM);
	return S;
}

function int SlotOf(Bot B)
{
	local int i;
	for ( i = 0; i < 16; i++ )
		if ( Bots[i] == B )
			return i;
	for ( i = 0; i < 16; i++ )
		if ( Bots[i] == None )
		{
			Bots[i] = B;
			OldLoc[i*4+0] = B.Location; OldLoc[i*4+1] = B.Location; OldLoc[i*4+2] = B.Location; OldLoc[i*4+3] = B.Location;
			return i;
		}
	return -1;
}


function int YawDiff(int A, int B)
{
	local int D;
	D = (A - B) & 65535;
	if ( D > 32768 )
		D -= 65536;
	return D;
}

function ProbePickup(Bot B)
{
	local Inventory Inv;
	local Pawn P;
	local bool bTouching;

	Inv = Inventory(B.MoveTarget);
	if ( Inv == None || VSize(Inv.Location - B.Location) > 60 )
		return;
	foreach Inv.TouchingActors(class'Pawn', P)
		if ( P == B )
			bTouching = true;
	Log("DTBOTS pickprobe "$B.PlayerReplicationInfo.PlayerName$" item="$Inv.Name$" st="$Inv.GetStateName()$" iat="$int(Inv.Location.X)$","$int(Inv.Location.Y)$","$int(Inv.Location.Z)$" ir="$Inv.CollisionRadius$" ih="$Inv.CollisionHeight$" coll="$Inv.bCollideActors$" bat="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" touching="$bTouching$" phys="$B.Physics$" bst="$B.GetStateName()$" desire="$Inv.BotDesireability(B)$" sleeptouch="$Inv.bSleepTouch$" have="$HaveInfo(B, Inv));
}

function string HaveInfo(Bot B, Inventory Inv)
{
	local Inventory Own;

	Own = B.FindInventoryType(Inv.Class);
	if ( Own == None && Ammo(Inv) != None )
		Own = B.FindInventoryType(Ammo(Inv).ParentAmmo);
	if ( Own == None )
		return "none";
	if ( Ammo(Own) != None )
		return Own.Name$"/"$Ammo(Own).AmmoAmount$"/"$Ammo(Own).MaxAmmo;
	return string(Own.Name);
}

function TrackHang(float DeltaTime)
{
	local Pawn P;
	local Bot B;
	local int i, Free;

	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		B = Bot(P);
		if ( B == None || B.Health <= 0 )
			continue;
		Free = -1;
		for ( i = 0; i < 16; i++ )
		{
			if ( TrkBot[i] == B )
				break;
			if ( Free < 0 && TrkBot[i] == None )
				Free = i;
		}
		if ( i == 16 )
		{
			if ( Free < 0 )
				continue;
			i = Free;
			TrkBot[i] = B;
		}
		if ( B.Physics != PHYS_Falling )
		{
			TrkFall[i] = 0;
			TrkLines[i] = 0;
			continue;
		}
		TrkFall[i] += DeltaTime;
		if ( TrkLines[i] < 80 && TrkTotal < 4000 && B.Location.X > 600 && B.Location.X < 900 && B.Location.Y > -400 && B.Location.Y < -100 )
		{
			TrkLines[i]++;
			TrkTotal++;
			Log("DTBOTS hang "$B.PlayerReplicationInfo.PlayerName$" t="$TrkFall[i]$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" vel="$int(B.Velocity.X)$","$int(B.Velocity.Y)$","$int(B.Velocity.Z)$" acc="$int(B.Acceleration.X)$","$int(B.Acceleration.Y)$","$int(B.Acceleration.Z)$" st="$B.GetStateName()$" mt="$B.MoveTarget$" dest="$int(B.Destination.X)$","$int(B.Destination.Y)$","$int(B.Destination.Z)$" base="$B.Base$" zone="$B.Region.Zone.Name$" label="$B.LatentFloat$" cj="$B.bCanJump$" jop="$B.bJumpOffPawn$" bj="$B.bBigJump);
		}
	}
}

function GhostCheck()
{
	local Pawn P;
	local int n, ghosts;

	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		n++;
		if ( P.bDeleteMe )
			ghosts++;
		if ( (Bot(P) != None) && (P.Enemy != None) && P.Enemy.bDeleteMe )
			Log("DTBOTS ghostenemy "$P.Name$" enemy="$P.Enemy.Name$" st="$P.GetStateName());
	}
	if ( int(Elapsed) % 20 == 0 )
		Log("DTBOTS pawnlist n="$n$" ghosts="$ghosts);
}

function Tick(float DeltaTime)
{
	local DeathMatchPlus G;
	local Pawn P;
	local Bot B;
	local int i, k;
	local string Where;

	G = DeathMatchPlus(Level.Game);
	Elapsed += DeltaTime;
	if ( G == None )
		return;

	// Keep a human player (Android) out of the game: no collision, not visible
	for ( P = Level.PawnList; P != None; P = P.NextPawn )
		if ( P.IsA('PlayerPawn') )
		{
			P.SetCollision(false, false, false);
			P.bHidden = true;
			P.Visibility = 0;
			P.ReducedDamageType = 'All';
			// Bots ignore pawns with no health (SetEnemy) and only hunt players (bIsPlayer)
			P.Health = 0;
			P.bIsPlayer = false;
		}

	// The local player (Android) is out of the game: bots must not chase or shoot it
	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		B = Bot(P);
		if ( B == None )
			continue;
		if ( PlayerPawn(B.Enemy) != None )
		{
			B.Enemy = None;
			if ( B.OldEnemy == None || PlayerPawn(B.OldEnemy) != None )
				B.OldEnemy = None;
			B.Target = None;
		}
		if ( PlayerPawn(B.OldEnemy) != None )
			B.OldEnemy = None;
		if ( PlayerPawn(B.Target) != None )
			B.Target = None;
	}

	TrackSlime();
	TrackHang(DeltaTime);
	if ( !bDumpedNav )
	{
		bDumpedNav = true;
		DumpPainNav();
		ProbeFloor(vect(-980,-1902,-739));
		ProbeFloor(vect(-978,-1906,-739));
		ProbeFloor(vect(-975,-1910,-739));
		ProbeFloor(vect(-970,-1917,-739));
		ProbeFloor(vect(-960,-1931,-739));
		ProbeSurface(vect(1100,-1190,0));
		ProbeSurface(vect(650,-60,0));
		ProbeSurface(vect(700,-220,0));
	}

	if ( !bStarted )
	{
		// Only our own bots: none from the game's settings (single player adds them)
		G.RemainingBots = 0;
		G.InitialBots = 0;
		if ( Elapsed < 2 )
			return;
		for ( P = Level.PawnList; P != None; P = P.NextPawn )
			if ( P.IsA('Bot') )
				P.Destroy();
		G.bNetReady = false;
		G.bRequireReady = false;
		G.MinPlayers = NumBotsWanted;
		G.TimeLimit = 0;
		G.FragLimit = 0;
		// Same bots on both engines: the user's ini can hold another difficulty
		// (practice menus), auto-adjust or a random roster
		G.BotConfig.Difficulty = 1;
		G.BotConfig.bAdjustSkill = false;
		G.BotConfig.bRandomOrder = false;
		for ( i = 0; i < NumBotsWanted; i++ )
			G.AddBot();
		for ( P = Level.PawnList; P != None; P = P.NextPawn )
			if ( P.IsA('Bot') )
				Log("DTBOTS bot "$P.PlayerReplicationInfo.PlayerName$" skill="$Bot(P).Skill$" novice="$Bot(P).bNovice$" rr="$P.RotationRate.Yaw$" acc="$Bot(P).Accuracy$" style="$Bot(P).CombatStyle);
		G.StartMatch();
		bStarted = true;
		NextSample = Elapsed + 5;
		Log("DTBOTS start "$Level.EngineVersion$" map="$Level.Title);
		return;
	}

	// Exactly NumBotsWanted bots, as in the original's dedicated server run
	k = 0;
	for ( P = Level.PawnList; P != None; P = P.NextPawn )
		if ( P.IsA('Bot') )
		{
			k++;
			if ( k > NumBotsWanted )
			{
				G.MinPlayers = NumBotsWanted;
				P.Destroy();
				break;
			}
		}

	if ( Elapsed < NextSample )
		return;
	NextSample += 1.0;
	GhostCheck();

	if ( Elapsed > Duration + 5 )
	{
		if ( Duration > 0 )
		{
			Log("DTBOTS summary samples="$Samples$" stuck="$StuckSamples$" stuckPct="$(100.0 * StuckSamples / Max(Samples,1))$" traveledPerBotSec="$(Traveled / Max(Samples,1))$" roam="$RoamSamples$" roamStuck="$RoamStuck$" roamStuckPct="$(100.0 * RoamStuck / Max(RoamSamples,1))$" pickups="$Pickups$" kills="$Kills$" dmgEvents="$DamageEvents$" dmgTotal="$DamageTotal$" enemySamples="$(Samples - RoamSamples)$" los="$LosSamples$" fireBtn="$FireSamples$" wpnFiring="$WeaponFiringSamples$" falls="$Falls$" suicides="$FallDeaths);
			Duration = 0;
		}
		return;
	}

	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		B = Bot(P);
		if ( B == None || B.Health <= 0 || B.IsInState('Dying') || B.IsInState('GameEnded') )
			continue;
		i = SlotOf(B);
		if ( i < 0 )
			continue;
		Samples++;
		if ( B.Physics == PHYS_Swimming && B.Region.Zone.bPainZone && bStarted )
			LogSwim(B);
		if ( B.Enemy != None && B.Enemy != LastEnemyOf[i] )
			Log("DTBOTS acquire "$B.PlayerReplicationInfo.PlayerName$" dist="$int(VSize(B.Enemy.Location - B.Location))$" los="$B.LineOfSightTo(B.Enemy)$" vis="$B.Enemy.Visibility$" sight="$int(B.SightRadius)$" pv="$B.PeripheralVision$" st="$B.GetStateName()$" enemy="$B.Enemy.Name$" ghost="$B.Enemy.bDeleteMe$" ehp="$B.Enemy.Health);
		LastEnemyOf[i] = B.Enemy;
		if ( B.GetStateName() != LastStateOf[i] )
		{
			if ( B.Enemy != None )
				Log("DTBOTS trans "$LastStateOf[i]$" "$B.GetStateName()$" dist="$int(VSize(B.Enemy.Location - B.Location))$" los="$B.LineOfSightTo(B.Enemy)$" phys="$B.Physics$" rdy="$B.bReadyToAttack);
			LastStateOf[i] = B.GetStateName();
		}
		ProbePickup(B);
		Traveled += VSize(B.Location - OldLoc[i*4+3]);
		if ( B.Enemy == None )
			RoamSamples++;
		else
		{
			if ( B.LineOfSightTo(B.Enemy) )
				LosSamples++;
			if ( B.bFire != 0 || B.bAltFire != 0 )
				FireSamples++;
			if ( B.Weapon != None && (B.Weapon.IsInState('NormalFire') || B.Weapon.IsInState('AltFiring')) )
			{
				WeaponFiringSamples++;
				Log("DTBOTS firing wpn="$B.Weapon.Class.Name$" edist="$int(VSize(B.Enemy.Location - B.Location))$" los="$B.LineOfSightTo(B.Enemy)$" st="$B.GetStateName()$" skill="$B.Skill$" dyaw="$YawDiff(rotator(B.Enemy.Location - B.Location).Yaw, B.Rotation.Yaw)$" dview="$YawDiff(B.ViewRotation.Yaw, B.Rotation.Yaw)$" ddes="$YawDiff(B.DesiredRotation.Yaw, B.Rotation.Yaw)$" rr="$B.RotationRate.Yaw$" phys="$B.Physics$" pitch="$B.Rotation.Pitch$" vpitch="$B.ViewRotation.Pitch$" epitch="$rotator(B.Enemy.Location - B.Location).Pitch$" dpitch="$B.DesiredRotation.Pitch);
			}
		}
		if ( VSize(B.Location - OldLoc[i*4+0]) < 64 && B.Enemy == None )
			RoamStuck++;
		if ( VSize(B.Location - OldLoc[i*4+0]) < 64 )
		{
			StuckSamples++;
			Where = string(B.GetStateName());
			if ( B.MoveTarget != None )
				Where = Where$" target="$B.MoveTarget.Name$" dist="$int(VSize(B.MoveTarget.Location - B.Location))$" dz="$int(B.MoveTarget.Location.Z - B.Location.Z)$" reach="$B.actorReachable(B.MoveTarget)$" fast="$FastTrace(B.MoveTarget.Location, B.Location);
			Where = Where$" vel="$int(VSize(B.Velocity))$" acc="$int(VSize(B.Acceleration))$" dest="$int(VSize(B.Destination - B.Location))$" special="$B.SpecialGoal$" "$B.MoveTimer$" cj="$B.bCanJump$" al="$B.bAvoidLedges$" wa="$B.bWallAdjust$" foc="$int(VSize(B.Focus - B.Location));
			if ( B.Enemy != None )
				Where = Where$" enemy edist="$int(VSize(B.Enemy.Location - B.Location))$" los="$B.LineOfSightTo(B.Enemy)$" ehp="$B.Enemy.Health$" wpn="$B.Weapon$" fire="$B.bFire$B.bAltFire$" anim="$B.AnimSequence$" target="$B.Target;
			Where = Where$" near="$NearInfo(B);
			Log("DTBOTS stuck "$B.PlayerReplicationInfo.PlayerName$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" "$Where$" phys="$B.Physics);
		}
		for ( k = 0; k < 3; k++ )
			OldLoc[i*4+k] = OldLoc[i*4+k+1];
		OldLoc[i*4+3] = B.Location;
	}
}
