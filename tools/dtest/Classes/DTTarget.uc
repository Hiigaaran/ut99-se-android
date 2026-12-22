//=============================================================================
// DTTarget: a still pawn that records the damage it takes (damage test).
//=============================================================================
class DTTarget extends Botpack.TMale1;

var int DamageTaken;
var int Hits;

function TakeDamage( int Damage, Pawn InstigatedBy, Vector HitLocation, Vector Momentum, name DamageType)
{
	DamageTaken += Damage;
	Hits++;
}

function bool AdjustHitLocation(out vector HitLocation, vector TraceDir)
{
	return true;
}

defaultproperties
{
     Health=1000
     CollisionRadius=17.000000
     CollisionHeight=39.000000
     bProjTarget=True
     bCollideActors=True
     bBlockActors=True
     bBlockPlayers=True
     bCollideWorld=False
     Physics=PHYS_None
     BaseEyeHeight=23.000000
     EyeHeight=23.000000
}
