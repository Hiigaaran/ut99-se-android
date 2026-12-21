//=============================================================================
// NetProbeActor: replicates known values, one change per timer step, so the
// wire format can be read from a capture. Test tool for ut99-se-android.
//=============================================================================
class NetProbeActor extends Actor;

var byte PByte;
var int PInt;
var float PFloat;
var vector PVec;
var rotator PRot;
var name PName;
var string PStr;
var Actor PObj;
var bool PBool1;
var bool PBool2;
var int PArr[3];
var int Step;

replication
{
	reliable if (Role == ROLE_Authority)
		PInt, PByte, PFloat;
	unreliable if (Role == ROLE_Authority)
		PVec, PRot, PName, PStr, PObj, PBool1, PBool2, PArr, Step;
	reliable if (Role == ROLE_Authority)
		ClientProbe;
}

simulated function ClientProbe(int A, float B, string C, optional byte D, optional int E)
{
}

function PostBeginPlay()
{
	SetTimer(1.5, true);
}

function Timer()
{
	local PlayerPawn P;

	if (Owner == None)
		foreach AllActors(class'PlayerPawn', P)
			SetOwner(P);

	Step++;
	switch (Step % 14)
	{
		case 1: PByte = 90; break;
		case 2: PInt = 305419896; break;
		case 3: PFloat = 1.5; break;
		case 4: PVec = vect(100,200,-300); break;
		case 5: PRot.Pitch = 4096; PRot.Yaw = 16384; PRot.Roll = -8192; break;
		case 6: PName = 'Hello'; break;
		case 7: PStr = "abc"; break;
		case 8: PObj = Level; break;
		case 9: PBool1 = true; break;
		case 10: PBool2 = true; break;
		case 11: PArr[1] = 7; break;
		case 12: ClientProbe(17, 2.5, "xy", 3); break;
		case 13: SetLocation(Location + vect(1,2,3)); break;
		case 0:
			PByte = 0; PInt = 0; PFloat = 0; PVec = vect(0,0,0); PRot = rot(0,0,0);
			PName = ''; PStr = ""; PObj = None; PBool1 = false; PBool2 = false; PArr[1] = 0;
			break;
	}
}

defaultproperties
{
	RemoteRole=ROLE_SimulatedProxy
	bAlwaysRelevant=True
	bHidden=True
	NetPriority=3.0
}
