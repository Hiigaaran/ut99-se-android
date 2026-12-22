// Logs what happens to bots around the start of a standalone match
// (warm-up in Dying/WaitingForStart, then StartMatch), where bots
// were seen dying in slime seconds after the start.
class DTStart extends Mutator;

var float T, StartT, NextLog;
var bool bStarted, bDamageReg;

function string Z(ZoneInfo Zn)
{
	if ( Zn == None )
		return "None";
	return string(Zn.Name)$"("$Zn.bPainZone$")";
}

function string Snap(Pawn P)
{
	return P.PlayerReplicationInfo.PlayerName$" st="$P.GetStateName()$" hid="$P.bHidden
		$" col="$P.bCollideActors$" phys="$P.Physics$" hp="$P.Health
		$" at="$int(P.Location.X)$","$int(P.Location.Y)$","$int(P.Location.Z)
		$" vel="$int(P.Velocity.X)$","$int(P.Velocity.Y)$","$int(P.Velocity.Z)
		$" zone="$Z(P.Region.Zone)$" foot="$Z(P.FootRegion.Zone)$" head="$Z(P.HeadRegion.Zone)
		$" pain="$P.PainTime;
}

function MutatorTakeDamage( out int ActualDamage, Pawn Victim, Pawn InstigatedBy, out Vector HitLocation, out Vector Momentum, name DamageType)
{
	if ( Victim.IsA('Bot') )
		Log("DTSTART dmg t="$(T - StartT)$" type="$DamageType$" dmg="$ActualDamage$" inst="$InstigatedBy$" "$Snap(Victim));
	if ( NextDamageMutator != None )
		NextDamageMutator.MutatorTakeDamage( ActualDamage, Victim, InstigatedBy, HitLocation, Momentum, DamageType );
}

function Tick(float DeltaTime)
{
	local Pawn P;
	local DeathMatchPlus G;
	local bool bAnyAlive;

	T += DeltaTime;
	G = DeathMatchPlus(Level.Game);
	if ( !bDamageReg )
	{
		bDamageReg = true;
		Level.Game.RegisterDamageMutator(self);
		if ( G != None && G.RemainingBots + G.NumBots < 4 )
			G.RemainingBots = 4 - G.NumBots;
		Log("DTSTART begin req="$G.bRequireReady$" cd="$G.CountDown$" bots="$G.RemainingBots);
	}

	// press "ready" for the local player after a few seconds of warm-up
	if ( T > 6 && !bStarted )
		for ( P = Level.PawnList; P != None; P = P.NextPawn )
			if ( P.IsA('PlayerPawn') )
				PlayerPawn(P).bReadyToPlay = true;

	for ( P = Level.PawnList; P != None; P = P.NextPawn )
		if ( P.IsA('Bot') && !P.IsInState('Dying') )
			bAnyAlive = true;
	if ( bAnyAlive && !bStarted )
	{
		bStarted = true;
		StartT = T;
		NextLog = T;
		Log("DTSTART started t="$T);
	}

	if ( T >= NextLog && (!bStarted || T - StartT < 15) )
	{
		NextLog = T + 0.25;
		if ( !bStarted )
			NextLog = T + 2;
		for ( P = Level.PawnList; P != None; P = P.NextPawn )
			if ( P.IsA('Bot') )
				Log("DTSTART snap t="$(T - StartT)$" "$Snap(P));
	}
}
