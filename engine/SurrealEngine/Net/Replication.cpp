#include "Precomp.h"
#include "Replication.h"
#include "Packages/Core/UClass.h"
#include "Packages/Core/UFunction.h"
#include "Packages/Core/Properties/UProperty.h"
#include "Packages/Engine/Actors/UActor.h"
#include "VM/Bytecode.h"
#include "VM/ExpressionEvaluator.h"
#include "Utils/Logger.h"

#include <memory>
#include <map>
#include <set>
#include <string>

NetClassInfo* NetClassInfo::Get(UClass* cls)
{
	static std::unordered_map<UClass*, std::unique_ptr<NetClassInfo>> cache;
	auto& entry = cache[cls];
	if (!entry)
	{
		entry = std::make_unique<NetClassInfo>();
		entry->Build(cls);
	}
	return entry.get();
}

void NetClassInfo::Build(UClass* cls)
{
	std::map<std::string, int> functionByName; // lower case names
	std::vector<UStruct*> chain;
	for (UStruct* s = cls; s; s = s->BaseStruct)
		chain.push_back(s);

	for (auto it = chain.rbegin(); it != chain.rend(); ++it)
	{
		UClass* declaring = UObject::TryCast<UClass>(*it);
		if (!declaring)
			continue;

		for (UField* field = declaring->Children; field; field = field->Next)
		{
			if (UProperty* prop = UObject::TryCast<UProperty>(field))
			{
				if (!AnyFlags(prop->PropFlags, PropertyFlags::Net))
					continue;
				firstIndex[prop] = (int)records.size();
				for (int i = 0; i < prop->ArrayDimension; i++)
				{
					NetRepRecord rec;
					rec.Field = prop;
					rec.DeclaringClass = declaring;
					rec.ConditionOffset = prop->ReplicationOffset;
					rec.ArrayIndex = i;
					records.push_back(rec);
				}
			}
			else if (UFunction* func = UObject::TryCast<UFunction>(field))
			{
				if (!AnyFlags(func->FuncFlags, FunctionFlags::Net))
					continue;
				// A function that overrides a replicated one keeps the record (and the condition)
				// of the class that declared it first.
				std::string key = func->Name.ToString();
				for (char& c : key) c = (char)tolower((unsigned char)c);
				auto inherited = functionByName.find(key);
				if (inherited != functionByName.end())
				{
					firstIndex[func] = inherited->second;
					continue;
				}
				functionByName[key] = (int)records.size();
				firstIndex[func] = (int)records.size();
				NetRepRecord rec;
				rec.Field = func;
				rec.DeclaringClass = declaring;
				rec.ConditionOffset = func->ReplicationOffset;
				rec.IsFunction = true;
				records.push_back(rec);
			}
		}
	}
}

int NetClassInfo::FindPropertyIndex(UProperty* prop, int arrayIndex) const
{
	auto it = firstIndex.find(prop);
	return it != firstIndex.end() ? it->second + arrayIndex : -1;
}

int NetClassInfo::FindFunctionIndex(UFunction* func) const
{
	auto it = firstIndex.find(func);
	return it != firstIndex.end() ? it->second : -1;
}

bool NetClassInfo::EvalCondition(const NetRepRecord& record, UActor* actor)
{
	Expression* expr = record.DeclaringClass->Code ? record.DeclaringClass->Code->FindExpression(record.ConditionOffset) : nullptr;
	if (!expr)
	{
		static std::set<UField*> reported;
		if (reported.insert(record.Field).second)
			LogMessage("Net: no replication condition for " + record.DeclaringClass->Name.ToString() + "." + record.Field->Name.ToString());
		return false;
	}
	ExpressionEvalResult result = ExpressionEvaluator::Eval(expr, actor, actor, nullptr);
	return result.Value.ToBool();
}
