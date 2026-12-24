// DTWalk: walks an AI-less pawn from one navigation point to another (DM-Turbine PlayerStart6 to
// PathNode81, where bots got stuck) and logs the floor along the line and the walk, so both engines
// can be compared. Log lines start with DTWALK.
class DTWalk extends Mutator;

var DTWalkPawn P;
var float Elapsed, NextLog, WalkStart;
var NavigationPoint From, To;
var int Run;

function NavigationPoint FindNav(string NavName)
{
	local NavigationPoint N;
	for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
		if ( string(N.Name) ~= NavName )
			return N;
	return None;
}

function Floors()
{
	local vector A, HitLocation, HitNormal;
	local actor Hit;
	local int i;

	for ( i = 0; i <= 24; i++ )
	{
		A = From.Location + (To.Location - From.Location) * (i / 24.0);
		A.Z = To.Location.Z + 40;
		Hit = Trace(HitLocation, HitNormal, A - vect(0,0,300), A, false);
		Log("DTWALK floor i="$i$" at="$int(A.X)$","$int(A.Y)$" z="$HitLocation.Z$" n="$HitNormal$" hit="$Hit);
		Hit = Trace(HitLocation, HitNormal, A - vect(0,0,300), A, false, vect(17,17,39));
		Log("DTWALK boxfloor i="$i$" z="$HitLocation.Z$" n="$HitNormal$" hit="$Hit);
	}
}

function Tick(float DeltaTime)
{
	Elapsed += DeltaTime;
	if ( From == None )
	{
		if ( Elapsed < 2 )
			return;
		From = FindNav("PlayerStart6");
		To = FindNav("PathNode81");
		if ( From == None || To == None )
		{
			Log("DTWALK nodes not found");
			Disable('Tick');
			return;
		}
		Log("DTWALK from "$From.Location$" to "$To.Location);
		Floors();
	}
	if ( P == None )
	{
		if ( Run >= 2 )
			return;
		Run++;
		Level.Game.bNoMonsters = false;
		P = Spawn(class'DTWalkPawn',,, From.Location);
		if ( P == None )
		{
			Log("DTWALK spawn failed");
			Run = 99;
			return;
		}
		P.Dest = To.Location;
		if ( Run == 2 )
			P.DestActor = To; // second run: MoveToward the point
		P.SetPhysics(PHYS_Falling);
		WalkStart = Elapsed;
		NextLog = Elapsed;
		Log("DTWALK run "$Run$" spawned at "$P.Location);
		return;
	}
	if ( Elapsed >= NextLog || (P.bGo && Elapsed - WalkStart > 0.7) || (P.MoveEndTime > 0 && Level.TimeSeconds - P.MoveEndTime < 0.3) )
	{
		NextLog = Elapsed + 0.1;
		Log("DTWALK run="$Run$" t="$int(1000 * (Elapsed - WalkStart))$" at="$P.Location$" vel="$P.Velocity$" phys="$P.Physics$" go="$P.bGo$" left="$VSize(P.Location - P.Dest)$" accel="$P.Acceleration$" mt="$P.MoveTimer$" ended="$P.MoveEndTime);
	}
	if ( Elapsed - WalkStart > 4 )
	{
		P.Destroy();
		P = None;
	}
}
