
#include "Precomp.h"
#include "UPawn.h"
#include "Packages/Engine/Actors/Info/UZoneInfo.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include "Utils/Logger.h"

bool UPawn::ReachableSwimming(UActor* anActor)
{
	// The test swims straight at the goal, but only through water. Where it would come out
	// (at the surface), the goal counts as reached only if it is low enough to get onto by
	// jumping out of the water. Without this a swimmer "reached" anything it could see from the
	// water, even 250 units up in the air: a bot in the slime of DM-Deck16][ was sent to a path
	// node on the walkway above it and stayed under it, pushing up, until the slime killed it.

	vec3 oldLocation = Location();
	bool reached = false;
	for (int iteration = 0; iteration < 5; iteration++)
	{
		vec3 moveDelta = anActor->Location() - Location();
		float goalDist2 = dot(moveDelta, moveDelta);
		if (goalDist2 <= 1.0f)
		{
			reached = true;
			break;
		}

		if (IsWaterAt(Location()) && !IsWaterAt(Location() + moveDelta))
		{
			float inside = 0.0f, outside = 1.0f;
			for (int i = 0; i < 10; i++)
			{
				float mid = (inside + outside) * 0.5f;
				if (IsWaterAt(Location() + moveDelta * mid))
					inside = mid;
				else
					outside = mid;
			}
			if (moveDelta.z > 0.0f && length(moveDelta * inside) < 2.0f)
			{
				// At the surface: jump out to the goal, or give up
				vec3 surface = Location() + moveDelta * inside;
				reached = bCanWalk() && anActor->Location().z < surface.z + CollisionHeight() + MaxStepHeight();
				break;
			}
			moveDelta *= inside;
		}

		CollisionHit hit = TryMove(moveDelta, true);
		vec3 actuallyMoved = moveDelta * hit.Fraction;
		Location() += actuallyMoved;

		if (hit.Fraction < 1.0f)
		{
			moveDelta = anActor->Location() - Location();
			vec3 alignedDelta = (moveDelta - hit.Normal * dot(moveDelta, hit.Normal)) * (1.0f - hit.Fraction);
			if (dot(moveDelta, alignedDelta) >= 0.0f) // Don't end up going backwards
			{
				hit = TryMove(alignedDelta, true);
				actuallyMoved = moveDelta * hit.Fraction;
				Location() += actuallyMoved;
			}
			else
			{
				break;
			}
		}

		float moveDist2 = dot(actuallyMoved, actuallyMoved);
		if (moveDist2 <= 1.0f)
			break;
	}

	Location() = oldLocation;
	return reached;
}
