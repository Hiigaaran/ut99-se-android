// A pawn with no AI: only the engine turns it toward DesiredRotation
class DTPitchPawn extends Pawn;

defaultproperties
{
	bHidden=True
	RotationRate=(Pitch=3072,Yaw=30000,Roll=2048)
	CollisionRadius=17
	CollisionHeight=39
	bCollideActors=False
	bCollideWorld=False
	bBlockActors=False
	bBlockPlayers=False
}
