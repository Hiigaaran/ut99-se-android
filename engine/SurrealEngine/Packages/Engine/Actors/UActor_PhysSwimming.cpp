
#include "Precomp.h"
#include "UActor.h"
#include "VM/ScriptCall.h"
#include "Packages/Engine/Actors/Decoration/UDecoration.h"
#include "Packages/Engine/Actors/Info/ULevelInfo.h"
#include "Packages/Engine/Actors/Brush/UMover.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include "Engine.h"

bool UActor::IsWaterAt(const vec3& point)
{
	PointRegion region = XLevel()->Model->FindRegion(point, Level());
	return region.Zone && region.Zone->bWaterZone();
}

void UActor::TickSwimming(float elapsed)
{
	// Only pawns can swim!
	UPawn* pawn = PreparePawnMovementTick();
	if (!pawn)
		return;

	// Update the actor velocity based on the acceleration and zone

	UZoneInfo* zone = Region().Zone;
	// UDecoration* decor = UObject::TryCast<UDecoration>(this);
	UPlayerPawn* player = UObject::TryCast<UPlayerPawn>(this);

	float maxSpeed = player ? player->WaterSpeed() : pawn->WaterSpeed() * pawn->DesiredSpeed();
	ApplyMovementAcceleration(elapsed, pawn->AccelRate() * 0.3f, zone->ZoneFluidFriction(), maxSpeed);

	//float gravityDirection = zone->ZoneGravity().z > 0.0f ? 1.0f : -1.0f;

	float timeLeft = elapsed;
	vec3 vel = Velocity() + zone->ZoneVelocity() * elapsed * 25.0f;

	if (Mass() > 0.0f)
		vel.z += zone->ZoneGravity().z * (1.0f - Buoyancy() / Mass()) * elapsed;

	//required for "stepping out of water"
	float gravityDirection = zone->ZoneGravity().z > 0.0f ? 1.0f : -1.0f;
	vec3 stepUpDelta(0.0f, 0.0f, -gravityDirection * pawn->MaxStepHeight());

	//same as tick walking, having any velosity at all should probably enable this branch
	if (length(vel))
	{
		for (int iteration = 0; timeLeft > 0.0f && iteration < 5; iteration++)
		{
			if (ShouldAbortMovementTick(PHYS_Swimming))
				break;

			vec3 moveDelta = vel * timeLeft;

			// A bot swims along the surface instead of popping out of the water. It only leaves
			// the water against a wall (see below), where UT's script makes it jump out
			// (ZoneChange and CheckWaterJump). Rising out anywhere set it falling back in, over
			// and over, until it got to the edge; in the slime of DM-Deck16][ that killed it.
			if (!player && moveDelta.z > 0.0f && Region().Zone->bWaterZone() && !IsWaterAt(Location() + moveDelta))
			{
				float inside = 0.0f, outside = 1.0f;
				for (int i = 0; i < 8; i++)
				{
					float mid = (inside + outside) * 0.5f;
					if (IsWaterAt(Location() + vec3(moveDelta.x, moveDelta.y, moveDelta.z * mid)))
						inside = mid;
					else
						outside = mid;
				}
				moveDelta.z *= inside;
				vel.z = 0.0f;
				Velocity().z = 0.0f;
			}

			CollisionHit hit = TryMove(moveDelta);
			timeLeft -= timeLeft * hit.Fraction;
			moveDelta = vel * timeLeft;

			if (hit.Fraction < 1.0f)
			{
				if (player && UObject::IsType<UDecoration>(hit.Actor) && UObject::Cast<UDecoration>(hit.Actor)->bPushable() && dot(hit.Normal, moveDelta) < -0.9f)
				{
					// We hit a pushable decoration that is facing our movement direction

					//same question as with tick walk -> why set teleport flag on decoration?
					bJustTeleported() = true;
					if (Mass() > 0.0f)
						Velocity() = Velocity() * Mass() / (Mass() + hit.Actor->Mass());
					else
						Velocity() = vec3(0.0f);
					FireHitWall(hit);
					timeLeft = 0.0f;
				}
				else
				{
					// We hit a wall
					FireHitWall(hit);

					// Step out of the water onto a ledge, if one no higher than a step is there.
					// Test it first: stepping up changes the zone (ZoneChange runs) even when the
					// ledge is too high to get onto. At the surface by a high ledge that put the
					// pawn half out of the water, too high for UT's own jump out (CheckWaterJump
					// finds no wall ahead there), and set it falling back in: bots bobbed there
					// until the slime of DM-Deck16][ killed them.
					bool canStepOut = false;
					{
						TraceFlags flags;
						flags.world = true;
						flags.movers = true;
						vec3 extents(CollisionRadius(), CollisionRadius(), CollisionHeight());
						vec3 from = Location();
						CollisionHit up = XLevel()->Collision.TraceFirstHit(from, from + stepUpDelta, this, extents, flags);
						vec3 upPos = from + stepUpDelta * up.Fraction;
						CollisionHit fwd = XLevel()->Collision.TraceFirstHit(upPos, upPos + moveDelta, this, extents, flags);
						canStepOut = up.Fraction > 0.5f && fwd.Fraction > 0.0f;
					}
					if (canStepOut)
					{
						TryMove(stepUpDelta);
						if (!Region().Zone->bWaterZone())
						{
							TryMove(moveDelta);
							bJustTeleported() = true;
							if (Physics() == PHYS_Swimming)
								SetPhysics(PHYS_Falling);
							break;
						}
						TryMove(-stepUpDelta);
					}
					else if (!player && pawn->Acceleration().z > 0.0f && Region().Zone->bWaterZone())
					{
						// Against a wall, going up: rise through the surface. The zone change
						// lets the script jump out of the water if the wall can be climbed.
						vec3 surfaceUp(0.0f, 0.0f, 4.0f);
						if (!IsWaterAt(Location() + surfaceUp))
						{
							TryMove(surfaceUp);
							if (ShouldAbortMovementTick(PHYS_Swimming))
								break;
						}
					}

					//removed the second scaling, that caused the "exiting the water is difficult" bug
					//it appears to not fix it completely, but it helps
					vec3 alignedDelta = moveDelta - hit.Normal * dot(moveDelta, hit.Normal);

					if (dot(moveDelta, alignedDelta) >= 0.0f) // Don't end up going backwards
					{
						hit = TryMove(alignedDelta);
						timeLeft -= timeLeft * hit.Fraction;
						if (hit.Fraction < 1.0f)
						{
							FireHitWall(hit);
						}
					}
					else
					{
						timeLeft = 0.0f;
					}
				}
			}
		}
	}

	RecomputeVelocityFromDisplacement(elapsed);

	if (!Region().Zone->bWaterZone())
	{
		if (Physics() == PHYS_Swimming)
			SetPhysics(PHYS_Falling);
	}
}
