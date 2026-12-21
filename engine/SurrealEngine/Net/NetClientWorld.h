#pragma once

#include "BitStream.h"
#include "Math/vec.h"
#include "Package/NameString.h"
#include "Utils/Array.h"
#include <functional>
#include <unordered_map>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

class Package;
class UObject;
class UActor;
class UClass;
class UProperty;
class UFunction;
class NetClassInfo;
class ExpressionValue;

// One package of the server's USES list. Objects and names of all packages are numbered one after
// the other, in USES order, with the counts of the generation the server announced.
struct NetPackageMapEntry
{
	Package* Pkg = nullptr;
	std::string Name;
	uint32_t ObjectBase = 0;
	uint32_t ObjectCount = 0;
	uint32_t NameBase = 0;
	uint32_t NameCount = 0;
};

// Client side of actor replication: creates the actors the server replicates, applies the
// property updates and runs the functions the server calls on them. The wire format was worked
// out from captures, see docs/multiplayer.md.
class NetClientWorld
{
public:
	NetClientWorld(std::vector<NetPackageMapEntry> packageMap);

	void ChannelOpened(uint32_t channel, uint32_t objectIndex);
	void ChannelClosed(uint32_t channel);
	void ReceiveBunch(uint32_t channel, BitReader& reader);

	// The pawn the server gave to this client (AutonomousProxy), once it has arrived.
	UActor* GetLocalPawn() const { return localPawn; }

	std::string ObjectName(uint32_t objectIndex);
	UObject* ResolveObject(uint32_t objectIndex);

	const std::vector<NetPackageMapEntry>& GetPackageMap() const { return packageMap; }

	// Sends a call of a replicated function to the server when its replication condition says it
	// runs there (ServerMove and friends, called by the game's own script). False: run it here.
	std::string SentSummary();

	// Moves the pawns that only simulate here by their replicated velocity between updates:
	// the server does not send Physics for them.
	void PredictSimulatedPawns(float elapsed);
	bool TrySendFunction(UFunction* func, UObject* instance, const ArrayView<ExpressionValue>& args);

	// Set by the engine: queues a bunch for an actor channel.
	std::function<void(uint32_t channel, const BitWriter& data, bool reliable)> SendBunch;

private:
	struct Channel
	{
		UObject* Object = nullptr;  // class to spawn, or the map actor
		UActor* Actor = nullptr;
		bool NeedsSpawn = false;
		bool Broken = false;        // could not decode a bunch: ignore the rest of the channel
	};

	UActor* SpawnReplicatedActor(UClass* cls, const vec3& location);
	bool ReadProperty(UActor* actor, NetClassInfo* info, BitReader& reader, std::string& error);
	bool ReadValue(UProperty* prop, void* data, BitReader& reader, std::string& error);
	bool CallFunction(UActor* actor, UFunction* func, BitReader& reader, std::string& error);
	UObject* ReadObject(BitReader& reader);
	NameString ReadName(BitReader& reader);
	void AfterPropertyChange(UActor* actor, UProperty* prop);
	bool WriteValue(UProperty* prop, const ExpressionValue& value, BitWriter& writer);
	void WriteObject(UObject* obj, BitWriter& writer);

	std::vector<NetPackageMapEntry> packageMap;
	uint32_t objectCount = 0;
	uint32_t nameCount = 0;
	std::map<uint32_t, Channel> channels;
	std::unordered_map<UActor*, uint32_t> actorChannels;
	std::map<std::string, int> sentCounts;

	// A reference to an actor whose channel is not open yet: filled in when it opens.
	struct PendingReference { UActor* Actor; UProperty* Prop; int Element; };
	std::multimap<uint32_t, PendingReference> pendingReferences;
	uint32_t unresolvedChannel = 0; // set by ReadObject
	void ResolvePendingReferences(uint32_t channel, UActor* target);
	std::map<std::pair<UClass*, UFunction*>, int> functionRecords; // -1: not replicated
	UActor* localPawn = nullptr;
	std::set<std::string> reported;
};
