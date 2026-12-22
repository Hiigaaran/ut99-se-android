//=============================================================================
// DTMutator: fires fixed projectiles and traces at a still target and logs what
// each one did, so two engines can be compared on the same cases.
//=============================================================================
class DTMutator extends Mutator;

var DTTarget Target;
var vector Spot, Fwd, Side;
var int CaseIndex, Phase;
var float Wait;
var class<Projectile> ProjClasses[8];
var float Dists[5];
var float Lats[3];
var float Verts[3];
var Projectile LastProj;
var int NumCases;

function PostBeginPlay()
{
	Super.PostBeginPlay();
	ProjClasses[0] = class'Botpack.UTChunk1';
	ProjClasses[1] = class'Botpack.FlakSlug';
	ProjClasses[2] = class'Botpack.RocketMk2';
	ProjClasses[3] = class'Botpack.ShockProj';
	ProjClasses[4] = class'Botpack.Razor2';
	ProjClasses[5] = class'Botpack.PlasmaSphere';
	ProjClasses[6] = class'Botpack.UT_BioGel';
	ProjClasses[7] = class'Botpack.Razor2Alt';
	Dists[0] = 0; Dists[1] = 25; Dists[2] = 60; Dists[3] = 150; Dists[4] = 400;
	Lats[0] = 0; Lats[1] = 12; Lats[2] = 22;
	Verts[0] = 0; Verts[1] = 30; Verts[2] = -30;
	NumCases = 9 * 5 * 3 * 3; // 8 projectiles + 1 trace, 5 distances, 3 lateral, 3 vertical
	Phase = 0;
	Wait = 3.0;
	Enable('Tick');
}

function bool FindSpot()
{
	local NavigationPoint N;
	local vector V, HitLocation, HitNormal;
	local int i;
	local float Yaw;

	for ( N = Level.NavigationPointList; N != None; N = N.nextNavigationPoint )
	{
		if ( !N.IsA('PlayerStart') )
			continue;
		for ( i = 0; i < 16; i++ )
		{
			Yaw = i * 4096;
			V.X = cos(Yaw * 3.14159265 / 32768);
			V.Y = sin(Yaw * 3.14159265 / 32768);
			V.Z = 0;
			if ( FastTrace(N.Location + V * 120, N.Location) && FastTrace(N.Location - V * 450, N.Location) )
			{
				Spot = N.Location;
				Fwd = V;
				Side.X = -V.Y; Side.Y = V.X; Side.Z = 0;
				return true;
			}
		}
	}
	return false;
}

function vector CaseStart(int c, out int Kind, out float D, out float L, out float H)
{
	local int k;
	k = c;
	H = Verts[k % 3]; k = k / 3;
	L = Lats[k % 3]; k = k / 3;
	D = Dists[k % 5]; k = k / 5;
	Kind = k;
	// D = 0 starts 10 units inside the target, the others D units in front of its surface
	if ( D == 0 )
		return Spot - Fwd * 10 + Side * L + vect(0,0,1) * H;
	return Spot - Fwd * (Target.CollisionRadius + D + 2) + Side * L + vect(0,0,1) * H;
}

function Tick(float DeltaTime)
{
	local int Kind;
	local float D, L, H, Speed;
	local vector Start, HitLocation, HitNormal;
	local actor HitActor;
	local Projectile P;
	local Pawn Other;

	// Only the target may stand in the line of fire: no bots, and the local player
	// (when there is one) is out of the way and does not collide
	if ( DeathMatchPlus(Level.Game) != None )
		DeathMatchPlus(Level.Game).MinPlayers = 0;
	ForEach AllActors(class'Pawn', Other)
	{
		if ( Other == Target )
			continue;
		if ( Other.IsA('Bot') )
			Other.Destroy();
		else if ( Other.bCollideActors || VSize(Other.Location - Spot) < 600 )
		{
			Other.SetCollision(false, false, false);
			Other.bCollideWorld = false;
			Other.SetPhysics(PHYS_None);
			Other.SetLocation(Spot + vect(0,0,2000));
		}
	}
	if ( Target != None )
	{
		Target.Velocity = vect(0,0,0);
		if ( VSize(Target.Location - Spot) > 0.5 )
			Target.SetLocation(Spot);
		Target.Health = 1000;
	}

	Wait -= DeltaTime;
	if ( Wait > 0 )
		return;

	if ( Phase == 0 )
	{
		if ( !FindSpot() )
		{
			Log("DTEST no spot");
			Phase = 3;
			return;
		}
		Target = Spawn(class'DTTarget',,, Spot);
		if ( Target == None )
			Target = Spawn(class'DTTarget',,, Spot + vect(0,0,20));
		if ( Target == None )
		{
			Log("DTEST no target");
			Phase = 3;
			return;
		}
		Target.SetPhysics(PHYS_None);
		Log("DTEST start "$Level.EngineVersion$" spot="$Spot$" fwd="$Fwd);
		Phase = 1;
		CaseIndex = 0;
		Wait = 0.5;
		return;
	}

	if ( Phase == 1 )
	{
		if ( CaseIndex >= NumCases )
		{
			Log("DTEST done");
			Phase = 3;
			return;
		}
		Target.DamageTaken = 0;
		Target.Hits = 0;
		Start = CaseStart(CaseIndex, Kind, D, L, H);
		if ( Kind == 8 )
		{
			HitActor = Trace(HitLocation, HitNormal, Start + Fwd * 1000, Start, true);
			Log("DTEST case="$CaseIndex$" kind=trace D="$int(D)$" L="$int(L)$" H="$int(H)$" hit="$(HitActor == Target)$" actor="$HitActor$" at="$int(VSize(HitLocation - Start)));
			CaseIndex++;
			Wait = 0.0;
			return;
		}
		P = Spawn(ProjClasses[Kind],,, Start, rotator(Fwd));
		if ( P != None && !P.bDeleteMe )
		{
			Speed = FMax(P.Default.Speed, 600);
			P.Velocity = Fwd * Speed;
			if ( P.IsA('UT_BioGel') )
				P.SetPhysics(PHYS_Projectile);
		}
		LastProj = P;
		Phase = 2;
		Wait = 0.6;
		return;
	}

	if ( Phase == 2 )
	{
		CaseStart(CaseIndex, Kind, D, L, H);
		Log("DTEST case="$CaseIndex$" kind="$ProjClasses[Kind].Name$" D="$int(D)$" L="$int(L)$" H="$int(H)$" dmg="$Target.DamageTaken$" hits="$Target.Hits$" projAlive="$(LastProj != None && !LastProj.bDeleteMe));
		ForEach AllActors(class'Projectile', P)
			P.Destroy();
		CaseIndex++;
		Phase = 1;
		Wait = 0.15;
	}
}
