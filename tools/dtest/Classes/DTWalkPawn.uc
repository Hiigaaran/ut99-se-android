// A pawn with no AI that walks to Dest with MoveTo, like a bot following a path.
class DTWalkPawn extends Pawn;

var vector Dest;
var actor DestActor;
var float MoveEndTime;
var bool bGo;

auto state Walking
{
Begin:
	WaitForLanding();
	Sleep(0.5);
	bGo = true;
	if ( DestActor != None )
		MoveToward(DestActor);
	else
		MoveTo(Dest);
	bGo = false;
	MoveEndTime = Level.TimeSeconds;
}

defaultproperties
{
	bHidden=True
	GroundSpeed=400
	AccelRate=2048
	MaxStepHeight=25
	RotationRate=(Pitch=3072,Yaw=30000,Roll=2048)
	CollisionRadius=17
	CollisionHeight=39
	bCollideActors=False
	bCollideWorld=True
	bBlockActors=False
	bBlockPlayers=False
	bCanWalk=True
	bCanJump=True
}
