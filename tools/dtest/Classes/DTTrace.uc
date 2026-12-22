// Runs the same box traces Bot.TacticalMove.PickRegDestination uses
// (a sideways move check, then a floor check below the end point)
// from every navigation point, so both engines can be compared point by point.
class DTTrace extends Mutator;

var bool bDone;

function string Probe(vector Start, float MinDist)
{
	local int i;
	local vector Dir, MinDest, HitLocation, HitNormal, Ext, Ext2;
	local actor A;
	local string S1, S2;

	Ext.X = 17; Ext.Y = 17; Ext.Z = 21;
	Ext2.X = 8.5; Ext2.Y = 8.5; Ext2.Z = 21;
	for ( i = 0; i < 8; i++ )
	{
		Dir.X = cos(i * 0.785398);
		Dir.Y = sin(i * 0.785398);
		Dir.Z = 0;
		MinDest = Start + MinDist * Dir;
		A = Trace(HitLocation, HitNormal, MinDest, Start, false, Ext);
		if ( A != None )
		{
			S1 = S1$"1";
			S2 = S2$"-";
		}
		else
		{
			S1 = S1$"0";
			A = Trace(HitLocation, HitNormal, MinDest - (18 + 25) * vect(0,0,1), MinDest, false, Ext2);
			if ( A != None )
				S2 = S2$"1";
			else
				S2 = S2$"0";
		}
	}
	return "wall="$S1$" floor="$S2;
}

function Tick(float DeltaTime)
{
	local NavigationPoint N;
	local int i;
	local vector Start, HitLocation, HitNormal;
	local actor A;

	if ( bDone )
		return;
	bDone = true;
	Log("DTTRACE begin");
	for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
	{
		i++;
		if ( !N.IsA('PathNode') && !N.IsA('PlayerStart') && !N.IsA('InventorySpot') )
			continue;
		// stand a pawn on the floor under the point: floor + 39
		A = Trace(HitLocation, HitNormal, N.Location - vect(0,0,200), N.Location, false, vect(17,17,1));
		if ( A == None )
			continue;
		Start = HitLocation + vect(0,0,38);
		Log("DTTRACE "$N.Name$" "$Probe(Start, 51)$" far "$Probe(Start, 160));
	}
	Log("DTTRACE end");
}
