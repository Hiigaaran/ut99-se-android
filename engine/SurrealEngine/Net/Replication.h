#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

class UClass;
class UField;
class UProperty;
class UFunction;
class UActor;

// Replication data of a class, built from the replication blocks compiled into its script.
//
// Every replicated property and replicated function gets a RepIndex, the number that names it
// in an actor bunch. Walking the class hierarchy from the root down, each class adds its own
// replicated fields sorted by their position in its package's export table. A static array is
// one record (the element index is sent with the value). See docs/multiplayer.md.
struct NetRepRecord
{
	UField* Field = nullptr;       // UProperty or UFunction
	UClass* DeclaringClass = nullptr; // class whose script holds the condition
	uint16_t ConditionOffset = 0;
	int ArrayIndex = 0;            // element of a static array property
	bool IsFunction = false;
};

class NetClassInfo
{
public:
	static NetClassInfo* Get(UClass* cls);

	const std::vector<NetRepRecord>& Records() const { return records; }
	int FindPropertyIndex(UProperty* prop, int arrayIndex = 0) const;
	int FindFunctionIndex(UFunction* func) const;

	// Evaluates the replication condition of a record with the actor as Self.
	// Returns false (and logs once) if the condition cannot be evaluated.
	static bool EvalCondition(const NetRepRecord& record, UActor* actor);

private:
	void Build(UClass* cls);

	std::vector<NetRepRecord> records;
	std::unordered_map<UField*, int> firstIndex;
};
