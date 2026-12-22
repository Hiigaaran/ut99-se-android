
#include "Precomp.h"
#include "UPawn.h"
#include "Packages/Engine/Actors/Info/ULevelInfo.h"
#include "Packages/Engine/Actors/NavigationPoint/UNavigationPoint.h"
#include "Packages/Engine/Actors/NavigationPoint/UInventorySpot.h"
#include "Packages/Engine/Actors/Inventory/UInventory.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "Packages/Engine/Resources/Level/UModel.h"
#include "VM/ScriptCall.h"
#include "Utils/Logger.h"
#include "Engine.h"
#include <queue>
#include <set>
#include <unordered_map>

UNavigationPoint* UPawn::SetRouteCache(const Array<UNavigationPoint*>& points)
{
	if (engine->LaunchInfo.ue1Version > 219)
	{
		auto cache = RouteCache();
		for (size_t i = 0; i < cache.size(); i++)
			cache[i] = (i < points.size()) ? points[i] : nullptr;
	}
	return !points.empty() ? points.front() : nullptr;
}

UActor* UPawn::PathSpecialHandling(const Array<UNavigationPoint*>& bestPath)
{
#if 0
	return SetRouteCache(bestPath);
#else
	IsInPathSpecialHandling = true;
	UActor* oldBestPoint = SetRouteCache(bestPath);
	if (!oldBestPoint)
	{
		IsInPathSpecialHandling = false;
		return nullptr;
	}

	UActor* bestPoint = oldBestPoint;

	if (oldBestPoint->IsEventEnabled(EventName::SpecialHandling))
	{
		bestPoint = UObject::Cast<UActor>(CallEvent(oldBestPoint, EventName::SpecialHandling, { ExpressionValue::ObjectValue(this) }).ToObject());
		if (!bCanDoSpecial())
			bestPoint = nullptr;
		SpecialGoal() = bestPoint;

		if (bestPoint && bestPoint != oldBestPoint)
		{
			if (!ActorReachable(bestPoint))
			{
				bestPoint = UObject::Cast<UActor>(FindPathToward(bestPoint, false));
			}
		}
	}
	else
	{
		if (SpecialGoal() == oldBestPoint)
			SpecialGoal() = nullptr;
	}

	IsInPathSpecialHandling = false;
	return bestPoint;
#endif
}

// Route finding over the level's reach specs (the paths the editor built between nav points).
//
// A search starts at the nav points this pawn can walk to directly, each at the cost of the walk
// there, and runs Dijkstra over the specs this pawn can use: every step costs the spec's length plus
// the cost of the nav point it reaches (ExtraCost, or what SpecialCost said in ClearPaths).
//
// This replaces a breadth-first walk from the goal that had three faults: it ignored the walk from
// the pawn to the first nav point and every nav point's cost, it stopped after 1000 steps, and when
// the goal could not be reached it still reported a route of length 0, which made
// FindBestInventoryPath pick an item there was no way to (the bot then stood and waited).

Array<UNavigationPoint*> UPawn::FindStartNavPoints(int maxPoints)
{
	// Nearest first, so the route starts where the pawn is rather than at whichever reachable nav
	// point comes first in the level's list
	std::vector<std::pair<float, UNavigationPoint*>> candidates;
	for (UNavigationPoint* navPoint = Level()->NavigationPointList(); navPoint; navPoint = navPoint->nextNavigationPoint())
	{
		if (navPoint->bPlayerOnly() && !bIsPlayer())
			continue;
		vec3 d = navPoint->Location() - Location();
		float distSqr = dot(d, d);
		if (distSqr > 1200.0f * 1200.0f)
			continue;
		candidates.push_back({ distSqr, navPoint });
	}
	std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

	Array<UNavigationPoint*> points;
	int tests = 0;
	for (auto& c : candidates)
	{
		if ((int)points.size() >= maxPoints || tests >= maxPoints * 3)
			break;
		tests++;
		if (ActorReachable(c.second))
			points.push_back(c.second);
	}
	return points;
}

bool UPawn::CanUseReachSpec(const LevelReachSpec& spec)
{
	if (spec.bPruned || !spec.startActor || !spec.endActor)
		return false;
	if (spec.collisionRadius < (int)CollisionRadius() || spec.collisionHeight < (int)CollisionHeight())
		return false;
	if (spec.endActor->bPlayerOnly() && !bIsPlayer())
		return false;

	// The spec says how it is travelled; the pawn must be able to do all of it
	int canDo = 0;
	if (bCanWalk()) canDo |= R_WALK;
	if (bCanFly()) canDo |= R_FLY;
	if (bCanSwim()) canDo |= R_SWIM;
	if (bCanJump()) canDo |= R_JUMP;
	if (bCanOpenDoors()) canDo |= R_DOOR;
	if (bCanDoSpecial()) canDo |= R_SPECIAL;
	if (bIsPlayer()) canDo |= R_PLAYERONLY;
	return (spec.reachFlags & ~canDo) == 0;
}

UPawn::PathSearchResult UPawn::SearchPaths(UNavigationPoint* goal)
{
	PathSearchResult result;
	const Array<LevelReachSpec>& reachSpecs = XLevel()->ReachSpecs;
	const int64_t maxCost = 10000000;

	typedef std::pair<int64_t, UNavigationPoint*> QueueItem;
	std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> queue;

	for (UNavigationPoint* navPoint : FindStartNavPoints(8))
	{
		int64_t cost = (int64_t)length(navPoint->Location() - Location()) + std::max(navPoint->cost(), 0);
		auto it = result.find(navPoint);
		if (it == result.end() || cost < it->second.cost)
		{
			result[navPoint] = { cost, nullptr };
			queue.push({ cost, navPoint });
		}
	}

	std::set<UNavigationPoint*> done;
	while (!queue.empty())
	{
		auto [cost, navPoint] = queue.top();
		queue.pop();
		if (!done.insert(navPoint).second)
			continue;
		if (navPoint == goal)
			break;

		for (int specIndex : navPoint->Paths())
		{
			if (specIndex < 0 || (size_t)specIndex >= reachSpecs.size())
				break;
			const LevelReachSpec& spec = reachSpecs[specIndex];
			if (spec.startActor != navPoint || !CanUseReachSpec(spec))
				continue;

			UNavigationPoint* next = spec.endActor;
			int64_t nextCost = cost + std::max(spec.distance, 1) + std::max(next->cost(), 0);
			if (nextCost >= maxCost)
				continue;
			auto it = result.find(next);
			if (it == result.end() || nextCost < it->second.cost)
			{
				result[next] = { nextCost, navPoint };
				queue.push({ nextCost, next });
			}
		}
	}
	return result;
}

Array<UNavigationPoint*> UPawn::ExtractPath(const PathSearchResult& search, UNavigationPoint* goal)
{
	Array<UNavigationPoint*> path;
	auto it = search.find(goal);
	if (it == search.end())
		return path;

	for (UNavigationPoint* p = goal; p; )
	{
		path.push_back(p);
		auto node = search.find(p);
		p = (node != search.end()) ? node->second.prev : nullptr;
		if (path.size() > 1000)
			return {};
	}
	std::reverse(path.begin(), path.end());

	// Skip the nav points the pawn is already standing on
	float radius = CollisionRadius();
	float height = CollisionHeight();
	size_t first = 0;
	for (size_t i = 0; i + 1 < path.size(); i++)
	{
		vec3 d = path[i]->Location() - Location();
		if (d.x * d.x + d.y * d.y < radius * radius && std::abs(d.z) < height)
			first = i + 1;
	}
	if (first > 0)
		path.erase(path.begin(), path.begin() + first);
	return path;
}

void UPawn::ClearPaths()
{
	for (UNavigationPoint* cur = Level()->NavigationPointList(); cur; cur = cur->nextNavigationPoint())
	{
		cur->bEndPoint() = false;
		if (!engine->LaunchInfo.IsKlingonHonorGuard())
		{
			if (cur->bSpecialCost())
				cur->cost() = CallEvent(cur, "SpecialCost", { ExpressionValue::ObjectValue(this) }).ToInt();
			else
				cur->cost() = cur->ExtraCost();
		}
	}
}

UObject* UPawn::FindRandomDest()
{
	// Find initial navpoints reachable from our location, nearest first
	std::vector<UNavigationPoint*> reachablePoints;
	for (UNavigationPoint* navPoint : FindStartNavPoints(8))
	{
		navPoint->bEndPoint() = true;
		reachablePoints.push_back(navPoint);
	}

	if (reachablePoints.empty())
		return nullptr;

	// Add all navpoints reachable via reachspecs from what we can already reached
	const Array<LevelReachSpec>& reachSpecs = XLevel()->ReachSpecs;
	for (size_t i = 0; i < reachablePoints.size(); i++)
	{
		UNavigationPoint* navPoint = reachablePoints[i];

		for (int specIndex : navPoint->Paths())
		{
			if (specIndex < 0 || (size_t)specIndex >= reachSpecs.size())
				break;
			const LevelReachSpec& reachSpec = reachSpecs[specIndex];

			if (reachSpec.endActor->bEndPoint())
				continue; // Already processed

			if (!CanUseReachSpec(reachSpec))
				continue; // Too narrow, player only, or travelled in a way we can't (fly, swim...)

			reachSpec.endActor->bEndPoint() = true;
			reachablePoints.push_back(reachSpec.endActor);
		}
	}

	// Pick a random point from our candidates
	float randomValue = rand() / (float)RAND_MAX;
	int index = (int)std::round(randomValue * (float)(reachablePoints.size() - 1));
	return reachablePoints[index];
}

UObject* UPawn::FindPathTo(const vec3& aPoint, bool bSinglePath)
{
	return FindPathToward(FindClosestNavPoint(aPoint), bSinglePath);
}

bool UPawn::MarkReachableNavEndPoints()
{
	for (UNavigationPoint* navPoint = Level()->NavigationPointList(); navPoint; navPoint = navPoint->nextNavigationPoint())
		navPoint->bEndPoint() = false;

	Array<UNavigationPoint*> points = FindStartNavPoints(8);
	for (UNavigationPoint* navPoint : points)
		navPoint->bEndPoint() = true;
	return !points.empty();
}

UObject* UPawn::FindPathToward(UObject* anActor, bool singlePath)
{
	if (auto aNavPoint = UObject::TryCast<UNavigationPoint>(anActor))
	{
		if (IsInPathSpecialHandling)
			return SetRouteCache({});
		return PathSpecialHandling(ExtractPath(SearchPaths(aNavPoint), aNavPoint));
	}
	else if (auto actor = UObject::TryCast<UActor>(anActor))
	{
		return FindPathToward(FindClosestNavPoint(actor->Location()), singlePath);
	}
	else
	{
		return SetRouteCache({});
	}
}

UNavigationPoint* UPawn::FindClosestNavPoint(vec3 location)
{
	// Order nav points by distance
	std::vector<std::pair<UNavigationPoint*, float>> navPoints;
	for (UNavigationPoint* navPoint = Level()->NavigationPointList(); navPoint; navPoint = navPoint->nextNavigationPoint())
	{
		if (navPoint->bPlayerOnly() && !bIsPlayer())
			continue; // Skip nav nodes only for the player if we aren't one

		float maxDist = 500;
		vec3 d = navPoint->Location() - location;
		float distsqr = dot(d, d);
		if (distsqr > maxDist * maxDist)
			continue; // Ignore things too far away

		navPoints.push_back({ navPoint, distsqr });
	}

	std::sort(navPoints.begin(), navPoints.end(), [](const auto& a, const auto& b) { return a.second < b.second; });

	size_t maxTraces = 4; // upper bound for how expensive this can get
	navPoints.resize(std::min(navPoints.size(), maxTraces));

	// Find the first reachable nav point
	for (auto& p : navPoints)
	{
		vec3 eyePos = p.first->Location();
		eyePos.z += BaseEyeHeight();
		if (FastTrace(location, eyePos))
			return p.first;
	}
	return nullptr;
}

UObject* UPawn::FindBestInventoryPath(bool predictRespawns, float& outBestWeight)
{
	// outBestWeight comes in as the least weight worth going for and goes out as the weight of the
	// item chosen. One search gives the route cost to every nav point.
	float minWeight = outBestWeight;
	ClearPaths();
	PathSearchResult search = SearchPaths(nullptr);

	float bestWeight = minWeight;
	UInventorySpot* bestSpot = nullptr;
	for (UNavigationPoint* navPoint = Level()->NavigationPointList(); navPoint; navPoint = navPoint->nextNavigationPoint())
	{
		auto invSpot = UObject::TryCast<UInventorySpot>(navPoint);
		if (!invSpot)
			continue;
		auto inv = invSpot->markedItem();
		if (!inv)
			continue;

		if (inv->GetStateName() != "PickUp")
			continue;

		auto node = search.find(invSpot);
		if (node == search.end())
			continue; // No way there

		float desire = CallEvent(inv, "BotDesireability", { ExpressionValue::ObjectValue(this) }).ToFloat();
		if (desire <= 0.0f)
			continue;

		float weight = desire / std::max((float)node->second.cost, 1.0f);
		if (weight > bestWeight)
		{
			bestSpot = invSpot;
			bestWeight = weight;
		}
	}

	if (bestSpot)
	{
		Array<UNavigationPoint*> path = ExtractPath(search, bestSpot);
		if (!path.empty())
		{
			outBestWeight = bestWeight;
			return PathSpecialHandling(path);
		}
	}
	return SetRouteCache({});
}
