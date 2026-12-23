// DTPitch: how the engine turns a pawn's pitch toward DesiredRotation.
// Log lines: DTPITCH want=<desired pitch> got=<rotation pitch after 1 s> rate=<RotationRate.Pitch>
class DTPitch extends Mutator;

var DTPitchPawn P;
var float Elapsed, NextStep;
var int Step;
var int Wanted[10];
var int Rates[2];
var float YawStart;
var int YawFrom;

function Tick(float DeltaTime)
{
	local NavigationPoint N;
	local rotator R;

	Elapsed += DeltaTime;
	if ( P == None )
	{
		if ( Elapsed < 3 )
			return;
		for ( N = Level.NavigationPointList; N != None; N = N.NextNavigationPoint )
			if ( N.IsA('PlayerStart') )
				break;
		Level.Game.bNoMonsters = false;
		P = Spawn(class'DTPitchPawn',,, N.Location);
		if ( P == None ) return;
		P.SetPhysics(PHYS_Flying);
		NextStep = Elapsed + 1;
		Log("DTPITCH start "$Level.EngineVersion$" pawn="$P);
		return;
	}
	if ( YawStart > 0 )
	{
		if ( Elapsed - YawStart < 1.2 )
			Log("DTPITCH yaw t="$int(1000 * (Elapsed - YawStart))$" turned="$((P.Rotation.Yaw - YawFrom) & 65535)$" rate="$P.RotationRate.Yaw);
		return;
	}
	if ( Elapsed < NextStep )
		return;
	NextStep = Elapsed + 1;
	if ( Step > 0 )
		Log("DTPITCH want="$Wanted[(Step - 1) % 10]$" got="$P.Rotation.Pitch$" rate="$P.RotationRate.Pitch$" phys="$P.Physics);
	if ( Step >= 20 )
	{
		R = P.Rotation;
		R.Pitch = 0;
		YawFrom = R.Yaw;
		R.Yaw += 24000;
		P.RotationRate.Yaw = 30000;
		P.DesiredRotation = R;
		YawStart = Elapsed;
		return;
	}
	P.RotationRate.Pitch = Rates[Step / 10];
	R = P.Rotation;
	R.Pitch = Wanted[Step % 10];
	P.DesiredRotation = R;
	Step++;
}

defaultproperties
{
	Wanted(0)=0
	Wanted(1)=500
	Wanted(2)=2000
	Wanted(3)=5000
	Wanted(4)=12000
	Wanted(5)=0
	Wanted(6)=-500
	Wanted(7)=-2000
	Wanted(8)=-5000
	Wanted(9)=-12000
	Rates(0)=3072
	Rates(1)=20000
}
