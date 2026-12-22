
#include "Precomp.h"
#include "NativeFunc.h"
#include "Packages/Core/UFunction.h"
#include "Utils/Logger.h"

Array<UFunction*> NativeFunctions::FuncByIndex;
Array<NativeFuncHandler> NativeFunctions::NativeByIndex;
std::map<std::pair<NameString, NameString>, NativeFuncHandler> NativeFunctions::NativeByName;
Array<LatentRunState> NativeFunctions::LatentActionByIndex;
std::map<LatentRunState, int> NativeFunctions::IndexForLatentAction;
Array<std::pair<NameString, NameString>> NativeFunctions::NameByIndex;
std::map<std::pair<NameString, NameString>, NativeFuncHandler> NativeFunctions::IndexedByName;

void NativeFunctions::RegisterHandler(const NameString& className, const NameString& funcName, int nativeIndex, NativeFuncHandler handler)
{
	if (nativeIndex != 0)
	{
		if (nativeIndex == 2054 && funcName == "GetSoundLength") // DeusEx got two native functions with same intrinsic value!
			return;

		if (NativeByIndex.size() <= (size_t)nativeIndex) NativeByIndex.resize((size_t)nativeIndex + 1);

		if (NativeByIndex[nativeIndex] != nullptr)
			Exception::Throw("Attempted to assign native index "
				+ std::to_string(nativeIndex) + " to " + className.ToString() + "." + funcName.ToString()
				+ ", which was already assigned to a different native function.");

		NativeByIndex[nativeIndex] = handler;

		if (NameByIndex.size() <= (size_t)nativeIndex) NameByIndex.resize((size_t)nativeIndex + 1);
		NameByIndex[nativeIndex] = { className, funcName };
		IndexedByName[{ funcName, className }] = handler;
	}
	else
	{
		NativeByName[{ funcName, className }] = handler;
	}
}

void NativeFunctions::RegisterNativeFunc(UFunction* func)
{
	int nativeIndex = func->NativeFuncIndex;
	
	if (nativeIndex != 0)
	{
		if (nativeIndex == 2054 && func->Name == "GetSoundLength") // DeusEx got two native functions with same intrinsic value!
			return;

		if (FuncByIndex.size() <= (size_t)nativeIndex) FuncByIndex.resize((size_t)nativeIndex + 1);

		if (FuncByIndex[nativeIndex] != nullptr)
			Exception::Throw("Attempted to assign native index "
				+ std::to_string(nativeIndex) + " to " + UObject::GetUClassFullName(func).ToString()
				+ ", which was already assigned to a different native function.");

		FuncByIndex[nativeIndex] = func;

		// The package gives this function a native index that the engine registered for another
		// function: call the handler registered under this function's own name instead.
		if ((size_t)nativeIndex < NameByIndex.size() && !NameByIndex[nativeIndex].second.IsNone() && NameByIndex[nativeIndex].second != func->Name)
		{
			auto it = IndexedByName.find({ func->Name, func->NativeStruct->Name });
			LogMessage("Native index " + std::to_string(nativeIndex) + " is " + UObject::GetUClassFullName(func).ToString() +
				" in this game, the engine has " + NameByIndex[nativeIndex].first.ToString() + "." + NameByIndex[nativeIndex].second.ToString() +
				(it != IndexedByName.end() ? " (calling it by name)" : " (no handler for it)"));
			if (it != IndexedByName.end())
			{
				NativeByName[{ func->Name, func->NativeStruct->Name }] = it->second;
				func->NativeFuncIndex = 0;
			}
		}
	}
}

void RegisterLatentAction(int nativeIndex, LatentRunState latentAction)
{
	if (NativeFunctions::LatentActionByIndex.size() <= (size_t)nativeIndex) NativeFunctions::LatentActionByIndex.resize((size_t)nativeIndex + 1);
	NativeFunctions::LatentActionByIndex[nativeIndex] = latentAction;
	NativeFunctions::IndexForLatentAction[latentAction] = nativeIndex;
}
