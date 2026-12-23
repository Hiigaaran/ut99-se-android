// DTSlime: DTBots, and every 15 seconds one bot is dropped at full health into the slime of
// DM-Deck16][ at a fixed point. Logs how long it takes to get out, or that it died there.
//   DTSLIME drop <n> bot=<name> at=<point>
//   DTSLIME out <n> bot=<name> secs=<time in the slime> hp=<health left> at=<where it got out>
//   DTSLIME died <n> bot=<name> secs=<time>
class DTSlime extends DTBots;

var vector Points[7];
var int NextPoint, Drops, Outs, Deaths;
var float NextDrop, DropTime;
var Bot Dropped;
var bool bWaiting;

function Tick(float DeltaTime)
{
	local Pawn P;
	local Bot B;
	local int i;
	local NavigationPoint N;
	local Actor First;
	local int k;

	Super.Tick(DeltaTime);
	if ( !bStarted || Elapsed < 20 )
		return;

	if ( bWaiting )
	{
		if ( (Dropped == None) || Dropped.bDeleteMe || (Dropped.Health <= 0) )
		{
			Deaths++;
			Log("DTSLIME died "$Drops$" secs="$(Level.TimeSeconds - DropTime));
			bWaiting = false;
		}
		else if ( !Dropped.Region.Zone.bWaterZone && !Dropped.FootRegion.Zone.bWaterZone
			&& (Dropped.Physics == PHYS_Walking) )
		{
			Outs++;
			Log("DTSLIME out "$Drops$" bot="$Dropped.PlayerReplicationInfo.PlayerName$" secs="$(Level.TimeSeconds - DropTime)$" hp="$Dropped.Health$" at="$int(Dropped.Location.X)$","$int(Dropped.Location.Y)$","$int(Dropped.Location.Z));
			bWaiting = false;
		}
		else if ( Level.TimeSeconds - DropTime > 30 )
		{
			Log("DTSLIME timeout "$Drops);
			bWaiting = false;
		}
		if ( bWaiting )
			return;
		NextDrop = Elapsed + 3;
	}

	if ( Elapsed < NextDrop )
		return;
	if ( Drops >= 14 )
	{
		if ( Drops == 14 )
		{
			Log("DTSLIME summary drops="$Drops$" outs="$Outs$" deaths="$Deaths);
			Drops++;
		}
		return;
	}

	// The bot whose turn it is, alive and walking
	i = 0;
	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		B = Bot(P);
		if ( (B != None) && (B.Health > 0) && (B.Physics == PHYS_Walking) )
		{
			if ( i == Drops % 4 )
				break;
			i++;
		}
		B = None;
	}
	if ( B == None )
		return;

	Drops++;
	B.Health = 100;
	B.SetLocation(Points[NextPoint]);
	B.Velocity = vect(0,0,0);
	B.Acceleration = vect(0,0,0);
	B.SetPhysics(PHYS_Swimming);
	Log("DTSLIME drop "$Drops$" bot="$B.PlayerReplicationInfo.PlayerName$" point="$NextPoint$" zone="$B.Region.Zone);
	if ( Drops <= 7 )
		for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
			if ( VSize(N.Location - B.Location) < 700 )
				Log("DTSLIME reach point="$NextPoint$" node="$N.Name$" dist="$int(VSize(N.Location - B.Location))$" dz="$int(N.Location.Z - B.Location.Z)$" r="$B.actorReachable(N));
	if ( Drops <= 7 )
	{
		k = 0;
		for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
		{
			k++;
			if ( k % 9 != 0 )
				continue;
			First = B.FindPathToward(N);
			if ( First != None )
				Log("DTSLIME path point="$NextPoint$" goal="$N.Name$" first="$First.Name$" fdist="$int(VSize(First.Location - B.Location))$" fdz="$int(First.Location.Z - B.Location.Z));
			else
				Log("DTSLIME path point="$NextPoint$" goal="$N.Name$" first=None");
		}
	}
	NextPoint = (NextPoint + 1) % 7;
	Dropped = B;
	DropTime = Level.TimeSeconds;
	bWaiting = true;
}

defaultproperties
{
	Points(0)=(X=700,Y=0,Z=-1300)
	Points(1)=(X=850,Y=-400,Z=-1300)
	Points(2)=(X=1040,Y=300,Z=-1300)
	Points(3)=(X=600,Y=200,Z=-1300)
	Points(4)=(X=750,Y=-1000,Z=-1300)
	Points(5)=(X=1980,Y=1530,Z=-740)
	Points(6)=(X=-1280,Y=-1300,Z=-915)
}
