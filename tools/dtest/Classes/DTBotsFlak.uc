// DTBots with every bot holding only the Flak Cannon: measures how often its shots hit.
class DTBotsFlak extends DTBots;

function bool HandlePickupQuery(Pawn Other, Inventory item, out byte bAllowPickup)
{
	if ( Bot(Other) != None && Weapon(item) != None && UT_FlakCannon(item) == None )
	{
		bAllowPickup = 0;
		return true;
	}
	return Super.HandlePickupQuery(Other, item, bAllowPickup);
}

function Tick(float DeltaTime)
{
	local Pawn P;
	local Bot B;
	local Inventory Inv;
	local Weapon W;

	Super.Tick(DeltaTime);
	if ( DeathMatchPlus(Level.Game) == None )
		return;
	for ( P = Level.PawnList; P != None; P = P.NextPawn )
	{
		B = Bot(P);
		if ( B == None || B.Health <= 0 )
			continue;
		Inv = B.FindInventoryType(class'UT_FlakCannon');
		if ( Inv == None )
		{
			DeathMatchPlus(Level.Game).GiveWeapon(B, "Botpack.UT_FlakCannon");
			Inv = B.FindInventoryType(class'UT_FlakCannon');
		}
		W = Weapon(Inv);
		if ( W == None )
			continue;
		if ( W.AmmoType != None && W.AmmoType.AmmoAmount < 20 )
			W.AmmoType.AmmoAmount = 50;
		if ( B.Weapon != W && B.PendingWeapon != W )
		{
			B.PendingWeapon = W;
			if ( B.Weapon != None )
				B.Weapon.PutDown();
			else
				B.ChangedWeapon();
		}
	}
}
