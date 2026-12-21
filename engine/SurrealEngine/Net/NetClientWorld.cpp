#include "Precomp.h"
#include "NetClientWorld.h"
#include "Replication.h"
#include "NetPacket.h"
#include "Engine.h"
#include "Package/Package.h"
#include "Packages/Core/UClass.h"
#include "Packages/Core/UEnum.h"
#include "Packages/Core/UFunction.h"
#include "Packages/Core/Properties/UProperty.h"
#include "Packages/Core/Properties/UBoolProperty.h"
#include "Packages/Core/Properties/UByteProperty.h"
#include "Packages/Core/Properties/UIntProperty.h"
#include "Packages/Core/Properties/UFloatProperty.h"
#include "Packages/Core/Properties/UNameProperty.h"
#include "Packages/Core/Properties/UObjectProperty.h"
#include "Packages/Core/Properties/UStrProperty.h"
#include "Packages/Core/Properties/UStringProperty.h"
#include "Packages/Core/Properties/UStructProperty.h"
#include "Packages/Engine/Actors/UActor.h"
#include "Packages/Engine/Actors/Info/ULevelInfo.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Resources/Level/ULevel.h"
#include "VM/ScriptCall.h"
#include "VM/ExpressionValue.h"
#include "Utils/Logger.h"

// Roles as the engine numbers them (ENetRole).
enum : uint8_t
{
	NetRole_None = 0,
	NetRole_DumbProxy = 1,
	NetRole_SimulatedProxy = 2,
	NetRole_AutonomousProxy = 3,
	NetRole_Authority = 4
};

NetClientWorld::NetClientWorld(std::vector<NetPackageMapEntry> map) : packageMap(std::move(map))
{
	for (const auto& entry : packageMap)
	{
		objectCount = std::max(objectCount, entry.ObjectBase + entry.ObjectCount);
		nameCount = std::max(nameCount, entry.NameBase + entry.NameCount);
	}
}

UObject* NetClientWorld::ResolveObject(uint32_t objectIndex)
{
	for (const auto& entry : packageMap)
	{
		if (objectIndex >= entry.ObjectBase && objectIndex < entry.ObjectBase + entry.ObjectCount)
		{
			Package* pkg = entry.Pkg;
			// The map objects must be the ones of the level that is loaded, not a second copy.
			if (engine->LevelPackage && engine->LevelPackage->GetPackageName() == NameString(entry.Name))
				pkg = engine->LevelPackage;
			if (!pkg)
				return nullptr;
			try
			{
				return pkg->GetUObject((int)(objectIndex - entry.ObjectBase) + 1);
			}
			catch (const std::exception& e)
			{
				LogMessage(std::string("Net: could not load object ") + std::to_string(objectIndex) + ": " + e.what());
				return nullptr;
			}
		}
	}
	return nullptr;
}

std::string NetClientWorld::ObjectName(uint32_t objectIndex)
{
	for (const auto& entry : packageMap)
	{
		if (objectIndex >= entry.ObjectBase && objectIndex < entry.ObjectBase + entry.ObjectCount && entry.Pkg)
			return entry.Name + "." + entry.Pkg->GetExportName((int)(objectIndex - entry.ObjectBase) + 1);
	}
	return "object " + std::to_string(objectIndex);
}

UObject* NetClientWorld::ReadObject(BitReader& reader)
{
	// 1 + channel for an actor that has a channel (channel 0 is None), 0 + package map index otherwise.
	if (reader.ReadBit())
	{
		uint32_t channel = reader.ReadInt(NetProtocol::MaxChannels);
		auto it = channels.find(channel);
		if (it == channels.end() || !it->second.Actor || it->second.Actor->bDeleteMe())
		{
			// The bunch that opens the channel can come after the one that refers to it.
			if (channel != 0 && (it == channels.end() || (!it->second.Actor && !it->second.Broken)))
				unresolvedChannel = channel;
			return nullptr;
		}
		return it->second.Actor;
	}
	return ResolveObject(reader.ReadInt(objectCount));
}

NameString NetClientWorld::ReadName(BitReader& reader)
{
	uint32_t index = reader.ReadInt(nameCount);
	for (const auto& entry : packageMap)
	{
		if (index >= entry.NameBase && index < entry.NameBase + entry.NameCount && entry.Pkg)
			return entry.Pkg->GetName((int)(index - entry.NameBase));
	}
	return NameString();
}

static int EnumBits(UEnum* enumType)
{
	int count = (int)enumType->ElementNames.size();
	int bits = 0;
	while ((1 << bits) < count)
		bits++;
	return std::max(bits, 1);
}

static vec3 ReadNetVector(BitReader& reader)
{
	int bits = (int)reader.ReadInt(16);
	uint32_t bias = 1u << (bits + 1);
	uint32_t max = 1u << (bits + 2);
	vec3 v;
	v.x = (float)((int)reader.ReadInt(max) - (int)bias);
	v.y = (float)((int)reader.ReadInt(max) - (int)bias);
	v.z = (float)((int)reader.ReadInt(max) - (int)bias);
	return v;
}

static Rotator ReadNetRotator(BitReader& reader)
{
	Rotator r(0, 0, 0);
	if (reader.ReadBit()) r.Pitch = reader.ReadByte() << 8;
	if (reader.ReadBit()) r.Yaw = reader.ReadByte() << 8;
	if (reader.ReadBit()) r.Roll = reader.ReadByte() << 8;
	return r;
}

bool NetClientWorld::ReadValue(UProperty* prop, void* data, BitReader& reader, std::string& error)
{
	if (auto boolProp = UObject::TryCast<UBoolProperty>(prop))
	{
		boolProp->SetBool(data, reader.ReadBit());
	}
	else if (auto byteProp = UObject::TryCast<UByteProperty>(prop))
	{
		*static_cast<uint8_t*>(data) = byteProp->EnumType ? (uint8_t)reader.ReadBits(EnumBits(byteProp->EnumType)) : reader.ReadByte();
	}
	else if (UObject::TryCast<UIntProperty>(prop))
	{
		*static_cast<int32_t*>(data) = reader.ReadInt32();
	}
	else if (UObject::TryCast<UFloatProperty>(prop))
	{
		*static_cast<float*>(data) = reader.ReadFloat();
	}
	else if (UObject::TryCast<UStrProperty>(prop) || UObject::TryCast<UStringProperty>(prop))
	{
		std::string value = reader.ReadString();
		*static_cast<std::string*>(data) = value;
	}
	else if (UObject::TryCast<UNameProperty>(prop))
	{
		*static_cast<NameString*>(data) = ReadName(reader);
	}
	else if (auto objProp = UObject::TryCast<UObjectProperty>(prop))
	{
		UObject* obj = ReadObject(reader);
		// A reference of the wrong kind (a stale channel, for example) becomes None.
		if (obj && objProp->ObjectClass && !obj->IsA(objProp->ObjectClass->Name))
			obj = nullptr;
		*static_cast<UObject**>(data) = obj;
	}
	else if (auto structProp = UObject::TryCast<UStructProperty>(prop))
	{
		std::string name = structProp->Struct ? structProp->Struct->Name.ToString() : std::string();
		if (name == "Vector")
		{
			*static_cast<vec3*>(data) = ReadNetVector(reader);
		}
		else if (name == "Rotator")
		{
			*static_cast<Rotator*>(data) = ReadNetRotator(reader);
		}
		else if (name == "Plane")
		{
			// Only SimAnim uses it: four 16 bit values (frame, rate, tween rate, last frame)
			float* plane = static_cast<float*>(data);
			for (int i = 0; i < 4; i++)
				plane[i] = (float)(int16_t)reader.ReadBits(16);
		}
		else
		{
			error = "struct " + name;
			return false;
		}
	}
	else
	{
		error = "property type " + prop->Class->Name.ToString();
		return false;
	}
	return !reader.IsError();
}

void NetClientWorld::AfterPropertyChange(UActor* actor, UProperty* prop)
{
	const NameString& name = prop->Name;
	if (name == NameString("SimAnim"))
	{
		// SimAnim holds frame * 10000, rate * 5000, tween rate * 1000 and last frame * 10000
		float* plane = static_cast<float*>(static_cast<void*>(static_cast<uint8_t*>(actor->PropertyData.Data) + prop->DataOffset.DataOffset));
		actor->AnimFrame() = plane[0] / 10000.0f;
		actor->AnimRate() = plane[1] / 5000.0f;
		actor->TweenRate() = plane[2] / 1000.0f;
		actor->AnimLast() = plane[3] / 10000.0f;
	}
}

bool NetClientWorld::ReadProperty(UActor* actor, NetClassInfo* info, BitReader& reader, std::string& error)
{
	const auto& records = info->Records();
	uint32_t index = reader.ReadInt((uint32_t)records.size());
	if (reader.IsError())
	{
		error = "truncated index";
		return false;
	}
	if (index >= records.size())
	{
		error = "index " + std::to_string(index) + " out of range";
		return false;
	}
	if (getenv("SURREAL_NETDEBUG") && strstr(getenv("SURREAL_NETDEBUG"), "props") && actor)
		LogMessage("Net: prop " + actor->Name.ToString() + "." + records[index].Field->Name.ToString());

	const NetRepRecord& record = records[index];
	if (record.IsFunction)
		return CallFunction(actor, static_cast<UFunction*>(record.Field), reader, error);

	UProperty* prop = static_cast<UProperty*>(record.Field);
	int element = 0;
	if (prop->ArrayDimension > 1)
	{
		element = reader.ReadByte();
		if (element >= prop->ArrayDimension)
		{
			error = prop->Name.ToString() + " element " + std::to_string(element);
			return false;
		}
	}

	if (prop->Name == NameString("Location") || prop->Name == NameString("Rotation"))
	{
		// Go through SetLocation/SetRotation so that collision and zones follow.
		uint8_t temp[sizeof(vec3) > sizeof(Rotator) ? sizeof(vec3) : sizeof(Rotator)] = {};
		if (!ReadValue(prop, temp, reader, error))
			return false;
		if (prop->Name == NameString("Location"))
			actor->SetLocation(*reinterpret_cast<vec3*>(temp));
		else
			actor->SetRotation(*reinterpret_cast<Rotator*>(temp));
		return true;
	}

	void* data = static_cast<uint8_t*>(actor->PropertyData.Data) + prop->DataOffset.DataOffset + element * prop->ElementPitch();
	unresolvedChannel = 0;
	if (!ReadValue(prop, data, reader, error))
	{
		error = prop->Name.ToString() + ": " + error;
		return false;
	}

	// A newer value replaces an older pending one for the same property.
	for (auto it = pendingReferences.begin(); it != pendingReferences.end();)
	{
		if (it->second.Actor == actor && it->second.Prop == prop && it->second.Element == element)
			it = pendingReferences.erase(it);
		else
			++it;
	}
	if (unresolvedChannel != 0 && UObject::TryCast<UObjectProperty>(prop))
		pendingReferences.insert({ unresolvedChannel, { actor, prop, element } });
	if (getenv("SURREAL_NETDEBUG") && strstr(getenv("SURREAL_NETDEBUG"), "refs") && UObject::TryCast<UObjectProperty>(prop))
	{
		UObject* value = *static_cast<UObject**>(data);
		LogMessage("Net: ref " + actor->Name.ToString() + "." + prop->Name.ToString() + " = " + (value ? value->Name.ToString() : std::string("None")) +
			(unresolvedChannel ? " (waiting for channel " + std::to_string(unresolvedChannel) + ")" : ""));
	}
	unresolvedChannel = 0;

	AfterPropertyChange(actor, prop);
	return true;
}

bool NetClientWorld::CallFunction(UActor* actor, UFunction* func, BitReader& reader, std::string& error)
{
	Array<ExpressionValue> args;
	for (UField* field = func->Children; field; field = field->Next)
	{
		UProperty* param = UObject::TryCast<UProperty>(field);
		if (!param || !AnyFlags(param->PropFlags, PropertyFlags::Parm) || AnyFlags(param->PropFlags, PropertyFlags::ReturnParm))
			continue;

		if (UObject::TryCast<UBoolProperty>(param))
		{
			args.push_back(ExpressionValue::BoolValue(reader.ReadBit()));
			continue;
		}

		ExpressionValue value = ExpressionValue::DefaultValue(param);
		if (reader.ReadBit()) // the parameter was sent (absent ones are zero)
		{
			// Decode into a scratch value of the parameter's type, then wrap it.
			alignas(16) uint8_t scratch[64] = {};
			std::string text;
			NameString name;
			void* target = scratch;
			if (UObject::TryCast<UStrProperty>(param) || UObject::TryCast<UStringProperty>(param))
				target = &text;
			else if (UObject::TryCast<UNameProperty>(param))
				target = &name;
			if (!ReadValue(param, target, reader, error))
			{
				error = func->Name.ToString() + "." + param->Name.ToString() + ": " + error;
				return false;
			}
			if (UObject::TryCast<UByteProperty>(param)) value = ExpressionValue::ByteValue(scratch[0]);
			else if (UObject::TryCast<UIntProperty>(param)) value = ExpressionValue::IntValue(*reinterpret_cast<int32_t*>(scratch));
			else if (UObject::TryCast<UFloatProperty>(param)) value = ExpressionValue::FloatValue(*reinterpret_cast<float*>(scratch));
			else if (target == &text) value = ExpressionValue::StringValue(text);
			else if (target == &name) value = ExpressionValue::NameValue(name);
			else if (UObject::TryCast<UObjectProperty>(param)) value = ExpressionValue::ObjectValue(*reinterpret_cast<UObject**>(scratch));
			else if (auto sp = UObject::TryCast<UStructProperty>(param))
			{
				if (sp->Struct && sp->Struct->Name == NameString("Vector")) value = ExpressionValue::VectorValue(*reinterpret_cast<vec3*>(scratch));
				else if (sp->Struct && sp->Struct->Name == NameString("Rotator")) value = ExpressionValue::RotatorValue(*reinterpret_cast<Rotator*>(scratch));
				else
				{
					error = func->Name.ToString() + "." + param->Name.ToString() + ": struct parameter";
					return false;
				}
			}
		}
		args.push_back(value);
	}

	if (getenv("SURREAL_NETDEBUG") && func->Name != NameString("ClientAdjustPosition"))
		LogMessage("Net: call " + func->Name.ToString() + " on " + (actor ? actor->Name.ToString() : std::string("None")) +
			(actor && !FindEventFunction(actor, func->Name) ? " (no function here)" : ""));
	if (actor && !actor->bDeleteMe())
	{
		try
		{
			CallEvent(actor, func->Name, args);
		}
		catch (const std::exception& e)
		{
			if (reported.insert("call " + func->Name.ToString()).second)
				LogMessage("Net: " + func->Name.ToString() + " failed: " + e.what());
		}
	}
	return true;
}

UActor* NetClientWorld::SpawnReplicatedActor(UClass* cls, const vec3& location)
{
	if (!cls || (cls->ClsFlags & ClassFlags::Abstract))
		return nullptr;

	ULevel* level = engine->Level;
	ULevelInfo* levelInfo = engine->LevelInfo;

	static std::map<NameString, int> nextIndex;
	NameString name = cls->Name.ToString() + "_net" + std::to_string(nextIndex[cls->Name]++);
	UActor* actor = UObject::Cast<UActor>(engine->LevelPackage->NewObject(name, cls, ObjectFlags::Transient, true));

	actor->Outer() = levelInfo->Outer();
	actor->XLevel() = level;
	actor->Level() = levelInfo;
	actor->Tag() = cls->Name;
	actor->Brush() = nullptr;
	actor->Location() = location;
	actor->OldLocation() = location;
	actor->Region().Zone = levelInfo;
	// The server keeps authority: this copy simulates (the open bunch may change it, see Role).
	actor->Role() = actor->RemoteRole() ? actor->RemoteRole() : (uint8_t)NetRole_SimulatedProxy;
	actor->RemoteRole() = NetRole_Authority;
	actor->Index = (int)level->Actors.size();
	level->Actors.push_back(actor);
	level->Collision.AddToCollision(actor);

	CallEvent(actor, EventName::Spawned);
	CallEvent(actor, EventName::PreBeginPlay);
	CallEvent(actor, EventName::BeginPlay);
	if (actor->bDeleteMe())
		return nullptr;
	actor->InitActorZone();
	CallEvent(actor, EventName::PostBeginPlay);
	CallEvent(actor, EventName::SetInitialState);
	actor->InitBase();
	return actor->bDeleteMe() ? nullptr : actor;
}

void NetClientWorld::ChannelOpened(uint32_t channelIndex, uint32_t objectIndex)
{
	Channel& channel = channels[channelIndex];
	channel = Channel();
	channel.Object = ResolveObject(objectIndex);
	if (UClass* cls = UObject::TryCast<UClass>(channel.Object))
	{
		channel.NeedsSpawn = true;
		(void)cls;
	}
	else if (UActor* actor = UObject::TryCast<UActor>(channel.Object))
	{
		channel.Actor = actor; // an actor of the map
		actorChannels[actor] = channelIndex;
		ResolvePendingReferences(channelIndex, actor);
	}
	else
	{
		channel.Broken = true;
		LogMessage("Net: channel " + std::to_string(channelIndex) + " opened for unknown object " + ObjectName(objectIndex));
	}
}

void NetClientWorld::ChannelClosed(uint32_t channelIndex)
{
	auto it = channels.find(channelIndex);
	if (it == channels.end())
		return;
	UActor* actor = it->second.Actor;
	bool spawned = UObject::TryCast<UClass>(it->second.Object) != nullptr;
	channels.erase(it);
	pendingReferences.erase(channelIndex);
	if (actor)
		actorChannels.erase(actor);
	if (actor && spawned && !actor->bDeleteMe())
	{
		if (actor == localPawn)
			return; // keep the view; the server will send a new pawn
		actor->Destroy();
	}
}

void NetClientWorld::ReceiveBunch(uint32_t channelIndex, BitReader& reader)
{
	auto it = channels.find(channelIndex);
	if (it == channels.end())
		return;
	Channel& channel = it->second;
	if (channel.Broken)
		return;

	if (channel.NeedsSpawn)
	{
		// A spawned actor starts with its location as three floats.
		vec3 location;
		location.x = reader.ReadFloat();
		location.y = reader.ReadFloat();
		location.z = reader.ReadFloat();
		channel.NeedsSpawn = false;
		UClass* cls = UObject::Cast<UClass>(channel.Object);
		channel.Actor = SpawnReplicatedActor(cls, location);
		if (channel.Actor)
			actorChannels[channel.Actor] = channelIndex;
		if (!channel.Actor)
		{
			channel.Broken = true;
			if (reported.insert("spawn " + cls->Name.ToString()).second)
				LogMessage("Net: could not spawn " + cls->Name.ToString());
			return;
		}
	}

	UActor* actor = channel.Actor;
	if (!actor || actor->bDeleteMe())
		return;

	NetClassInfo* info = NetClassInfo::Get(actor->Class);
	while (reader.BitsLeft() > 0)
	{
		std::string error;
		if (!ReadProperty(actor, info, reader, error))
		{
			channel.Broken = true;
			if (reported.insert(actor->Class->Name.ToString() + error).second)
				LogMessage("Net: stopped reading " + actor->Class->Name.ToString() + " (channel " + std::to_string(channelIndex) + "): " + error);
			return;
		}
	}

	if (pendingReferences.count(channelIndex))
		ResolvePendingReferences(channelIndex, actor);

	if (!localPawn && actor->Role() == NetRole_AutonomousProxy && UObject::TryCast<UPlayerPawn>(actor))
	{
		localPawn = actor;
		LogMessage("Net: our pawn is " + actor->Name.ToString() + " on channel " + std::to_string(channelIndex));
	}
}

static void WriteNetVector(BitWriter& writer, const vec3& v)
{
	int x = (int)std::round(v.x), y = (int)std::round(v.y), z = (int)std::round(v.z);
	int largest = std::max(std::abs(x), std::max(std::abs(y), std::abs(z)));
	int bits = 0;
	while (bits < 15 && largest >= (1 << (bits + 1)))
		bits++;
	int bias = 1 << (bits + 1);
	uint32_t max = 1u << (bits + 2);
	writer.WriteInt(bits, 16);
	writer.WriteInt((uint32_t)std::clamp(x + bias, 0, (int)max - 1), max);
	writer.WriteInt((uint32_t)std::clamp(y + bias, 0, (int)max - 1), max);
	writer.WriteInt((uint32_t)std::clamp(z + bias, 0, (int)max - 1), max);
}

static void WriteNetRotator(BitWriter& writer, const Rotator& r)
{
	for (int component : { r.Pitch, r.Yaw, r.Roll })
	{
		uint8_t value = (uint8_t)((component >> 8) & 0xff);
		writer.WriteBit(value != 0);
		if (value != 0)
			writer.WriteByte(value);
	}
}

void NetClientWorld::WriteObject(UObject* obj, BitWriter& writer)
{
	if (UActor* actor = UObject::TryCast<UActor>(obj))
	{
		auto it = actorChannels.find(actor);
		if (it != actorChannels.end())
		{
			writer.WriteBit(true);
			writer.WriteInt(it->first ? it->second : 0, NetProtocol::MaxChannels);
			return;
		}
	}
	if (obj && obj->package)
	{
		for (const auto& entry : packageMap)
		{
			bool samePackage = entry.Pkg == obj->package ||
				(engine->LevelPackage == obj->package && engine->LevelPackage->GetPackageName() == NameString(entry.Name));
			if (samePackage && obj->exportIndex < entry.ObjectCount)
			{
				writer.WriteBit(false);
				writer.WriteInt(entry.ObjectBase + obj->exportIndex, objectCount);
				return;
			}
		}
	}
	// None
	writer.WriteBit(true);
	writer.WriteInt(0, NetProtocol::MaxChannels);
}

bool NetClientWorld::WriteValue(UProperty* prop, const ExpressionValue& value, BitWriter& writer)
{
	if (auto byteProp = UObject::TryCast<UByteProperty>(prop))
	{
		if (byteProp->EnumType)
			writer.WriteBits(value.ToByte(), EnumBits(byteProp->EnumType));
		else
			writer.WriteByte(value.ToByte());
	}
	else if (UObject::TryCast<UIntProperty>(prop))
		writer.WriteInt32(value.ToInt());
	else if (UObject::TryCast<UFloatProperty>(prop))
		writer.WriteFloat(value.ToFloat());
	else if (UObject::TryCast<UStrProperty>(prop) || UObject::TryCast<UStringProperty>(prop))
		writer.WriteString(value.ToString());
	else if (UObject::TryCast<UObjectProperty>(prop))
		WriteObject(value.ToObject(), writer);
	else if (auto structProp = UObject::TryCast<UStructProperty>(prop))
	{
		if (structProp->Struct && structProp->Struct->Name == NameString("Vector"))
			WriteNetVector(writer, value.ToVector());
		else if (structProp->Struct && structProp->Struct->Name == NameString("Rotator"))
			WriteNetRotator(writer, value.ToRotator());
		else
			return false;
	}
	else
		return false; // names are not needed by the functions UT calls on the server so far
	return true;
}

static bool IsZeroValue(UProperty* prop, const ExpressionValue& value)
{
	if (UObject::TryCast<UByteProperty>(prop)) return value.ToByte() == 0;
	if (UObject::TryCast<UIntProperty>(prop)) return value.ToInt() == 0;
	if (UObject::TryCast<UFloatProperty>(prop)) return value.ToFloat() == 0.0f;
	if (UObject::TryCast<UStrProperty>(prop) || UObject::TryCast<UStringProperty>(prop)) return value.ToString().empty();
	if (UObject::TryCast<UObjectProperty>(prop)) return value.ToObject() == nullptr;
	if (auto structProp = UObject::TryCast<UStructProperty>(prop))
	{
		if (structProp->Struct && structProp->Struct->Name == NameString("Vector"))
		{
			const vec3& v = value.ToVector();
			return std::round(v.x) == 0.0f && std::round(v.y) == 0.0f && std::round(v.z) == 0.0f;
		}
		if (structProp->Struct && structProp->Struct->Name == NameString("Rotator"))
		{
			const Rotator& r = value.ToRotator();
			return (r.Pitch >> 8) == 0 && (r.Yaw >> 8) == 0 && (r.Roll >> 8) == 0;
		}
	}
	return false;
}

bool NetClientWorld::TrySendFunction(UFunction* func, UObject* instance, const ArrayView<ExpressionValue>& args)
{
	UActor* actor = UObject::TryCast<UActor>(instance);
	bool debug = getenv("SURREAL_NETDEBUG") && func->Name.ToString().rfind("Server", 0) == 0 && reported.insert("why " + func->Name.ToString()).second;
	if (!actor || actor->Role() >= NetRole_Authority)
	{
		if (debug) LogMessage("Net: " + func->Name.ToString() + " runs here, role " + std::to_string(actor ? (int)actor->Role() : -1));
		return false;
	}
	auto channelIt = actorChannels.find(actor);
	if (channelIt == actorChannels.end())
	{
		if (debug) LogMessage("Net: " + func->Name.ToString() + " runs here, no channel");
		return false;
	}

	NetClassInfo* info = NetClassInfo::Get(actor->Class);
	auto key = std::make_pair(actor->Class, func);
	auto cached = functionRecords.find(key);
	int recordIndex = -1;
	if (cached != functionRecords.end())
	{
		recordIndex = cached->second;
	}
	else
	{
		const auto& records = info->Records();
		for (size_t i = 0; i < records.size(); i++)
		{
			if (records[i].IsFunction && records[i].Field->Name == func->Name)
			{
				recordIndex = (int)i;
				break;
			}
		}
		functionRecords[key] = recordIndex;
	}
	if (recordIndex < 0)
	{
		if (debug) LogMessage("Net: " + func->Name.ToString() + " runs here, not replicated");
		return false;
	}

	const NetRepRecord& record = info->Records()[recordIndex];
	if (!NetClassInfo::EvalCondition(record, actor))
	{
		if (debug) LogMessage("Net: " + func->Name.ToString() + " runs here, condition false");
		return false; // it runs on this side
	}

	// The declaring function defines the parameters (an override has the same ones).
	UFunction* declared = static_cast<UFunction*>(record.Field);
	BitWriter writer;
	writer.WriteInt(recordIndex, (uint32_t)info->Records().size());
	size_t argIndex = 0;
	for (UField* field = declared->Children; field; field = field->Next)
	{
		UProperty* param = UObject::TryCast<UProperty>(field);
		if (!param || !AnyFlags(param->PropFlags, PropertyFlags::Parm) || AnyFlags(param->PropFlags, PropertyFlags::ReturnParm))
			continue;
		bool present = argIndex < args.size();
		if (UObject::TryCast<UBoolProperty>(param))
		{
			writer.WriteBit(present && args[argIndex].ToBool());
		}
		else if (!present || IsZeroValue(param, args[argIndex]))
		{
			writer.WriteBit(false);
		}
		else
		{
			writer.WriteBit(true);
			if (!WriteValue(param, args[argIndex], writer))
			{
				if (reported.insert("send " + func->Name.ToString()).second)
					LogMessage("Net: can't send " + func->Name.ToString() + "." + param->Name.ToString());
				return true; // still don't run it here
			}
		}
		argIndex++;
	}

	sentCounts[func->Name.ToString()]++;
	if (SendBunch)
		SendBunch(channelIt->second, writer, AnyFlags(declared->FuncFlags, FunctionFlags::NetReliable));
	return true;
}

std::string NetClientWorld::SentSummary()
{
	std::string text;
	for (auto& it : sentCounts)
		text += it.first + "=" + std::to_string(it.second) + " ";
	sentCounts.clear();
	return text;
}

void NetClientWorld::ResolvePendingReferences(uint32_t channel, UActor* target)
{
	auto range = pendingReferences.equal_range(channel);
	std::vector<PendingReference> refs;
	for (auto it = range.first; it != range.second; ++it)
		refs.push_back(it->second);
	pendingReferences.erase(range.first, range.second);

	for (const PendingReference& ref : refs)
	{
		if (!ref.Actor || ref.Actor->bDeleteMe() || !target || target->bDeleteMe())
			continue;
		auto objProp = static_cast<UObjectProperty*>(ref.Prop);
		if (objProp->ObjectClass && !target->IsA(objProp->ObjectClass->Name))
			continue;
		void* data = static_cast<uint8_t*>(ref.Actor->PropertyData.Data) + ref.Prop->DataOffset.DataOffset + ref.Element * ref.Prop->ElementPitch();
		*static_cast<UObject**>(data) = target;
		AfterPropertyChange(ref.Actor, ref.Prop);
	}
}

void NetClientWorld::PredictSimulatedPawns(float elapsed)
{
	if (elapsed <= 0.0f)
		return;
	for (auto& it : channels)
	{
		UPawn* pawn = UObject::TryCast<UPawn>(it.second.Actor);
		if (!pawn || pawn == localPawn || pawn->bDeleteMe() || pawn->Role() != NetRole_SimulatedProxy || pawn->Physics() != PHYS_None)
			continue;
		vec3 delta = pawn->Velocity() * elapsed;
		if (delta.x != 0.0f || delta.y != 0.0f || delta.z != 0.0f)
			pawn->MoveSmooth(delta);
	}
}
