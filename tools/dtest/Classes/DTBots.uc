//=============================================================================
// DTBots: adds bots and measures how well they get around (bot route test).
// Every second it samples each bot; a bot that moved less than 64 units in the
// last 4 seconds while alive counts as a stuck second. Logs a summary.
//=============================================================================
class DTBots extends Mutator;

var float Elapsed, NextSample, Duration;
var int RoamSamples, RoamStuck, MaxBots;
var int NumBotsWanted, Samples, StuckSamples, Pickups, Kills, FallDeaths;
var vector OldLoc[64];
var Bot Bots[16];
var float Traveled;
var bool bStarted;

function PostBeginPlay()
{
	Super.PostBeginPlay();
	NumBotsWanted = 4;
	Duration = 240;
	Enable('Tick');
}

function bool HandlePickupQuery(Pawn Other, Inventory item, out byte bAllowPickup)
{
	if ( Other.IsA('Bot') )
		Pickups++;
	return Super.HandlePickupQuery(Other, item, bAllowPickup);
}

function ScoreKill(Pawn Killer, Pawn Other)
{
	if ( Killer != None && Killer != Other )
		Kills++;
	else if ( Other != None && Other.IsA('Bot') )
		FallDeaths++;
	Super.ScoreKill(Killer, Other);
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
		for ( i = 0; i < NumBotsWanted; i++ )
			G.AddBot();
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

	if ( Elapsed > Duration + 5 )
	{
		if ( Duration > 0 )
		{
			Log("DTBOTS summary samples="$Samples$" stuck="$StuckSamples$" stuckPct="$(100.0 * StuckSamples / Max(Samples,1))$" traveledPerBotSec="$(Traveled / Max(Samples,1))$" roam="$RoamSamples$" roamStuck="$RoamStuck$" roamStuckPct="$(100.0 * RoamStuck / Max(RoamSamples,1))$" pickups="$Pickups$" kills="$Kills$" suicides="$FallDeaths);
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
		Traveled += VSize(B.Location - OldLoc[i*4+3]);
		if ( B.Enemy == None )
			RoamSamples++;
		if ( VSize(B.Location - OldLoc[i*4+0]) < 64 && B.Enemy == None )
			RoamStuck++;
		if ( VSize(B.Location - OldLoc[i*4+0]) < 64 )
		{
			StuckSamples++;
			Where = string(B.GetStateName());
			if ( B.MoveTarget != None )
				Where = Where$" target="$B.MoveTarget.Name$" dist="$int(VSize(B.MoveTarget.Location - B.Location))$" dz="$int(B.MoveTarget.Location.Z - B.Location.Z)$" reach="$B.actorReachable(B.MoveTarget)$" fast="$FastTrace(B.MoveTarget.Location, B.Location);
			Where = Where$" vel="$int(VSize(B.Velocity))$" acc="$int(VSize(B.Acceleration))$" dest="$int(VSize(B.Destination - B.Location))$" special="$B.SpecialGoal$" "$B.MoveTimer;
			if ( B.Enemy != None )
				Where = Where$" enemy edist="$int(VSize(B.Enemy.Location - B.Location))$" los="$B.LineOfSightTo(B.Enemy)$" ehp="$B.Enemy.Health$" wpn="$B.Weapon$" fire="$B.bFire$B.bAltFire$" anim="$B.AnimSequence$" target="$B.Target;
			Log("DTBOTS stuck "$B.PlayerReplicationInfo.PlayerName$" at="$int(B.Location.X)$","$int(B.Location.Y)$","$int(B.Location.Z)$" "$Where$" phys="$B.Physics);
		}
		for ( k = 0; k < 3; k++ )
			OldLoc[i*4+k] = OldLoc[i*4+k+1];
		OldLoc[i*4+3] = B.Location;
	}
}
