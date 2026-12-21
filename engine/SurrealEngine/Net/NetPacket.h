#pragma once

#include "BitStream.h"
#include <vector>

// Packet and bunch framing of the Unreal Engine 1 network protocol (UT 400-469 servers).
// Layout as observed on the wire (see docs/multiplayer.md):
//
//   packet := PacketId:Int(MaxPacketId) { item } 1
//   item   := 1 AckPacketId:Int(MaxPacketId)
//           | 0 bunch
//   bunch  := bControl [bOpen bClose if bControl] bReliable ChIndex:Int(MaxChannels)
//             [ChSequence:Int(MaxChSequence) if bReliable]
//             [ChType:Int(ChType_Max) if bReliable or bOpen]
//             DataBits:Int(MaxPacketSize*8) Data
//
// The trailing 1 bit marks where the bit stream ends inside the last byte.

namespace NetProtocol
{
	constexpr uint32_t MaxPacketId = 16384;
	constexpr uint32_t MaxChannels = 1023;
	constexpr uint32_t MaxChSequence = 1024;
	constexpr uint32_t MaxPacketSize = 512;

	enum ChannelType : uint32_t
	{
		ChType_None = 0,
		ChType_Control = 1,
		ChType_Actor = 2,
		ChType_File = 3,
		ChType_Max = 8
	};
}

struct NetBunch
{
	bool bControl = false;
	bool bOpen = false;
	bool bClose = false;
	bool bReliable = false;
	uint32_t ChIndex = 0;
	uint32_t ChSequence = 0;
	uint32_t ChType = NetProtocol::ChType_None;
	BitWriter Data;
};

struct NetIncomingBunch
{
	bool bControl = false;
	bool bOpen = false;
	bool bClose = false;
	bool bReliable = false;
	uint32_t ChIndex = 0;
	uint32_t ChSequence = 0;
	uint32_t ChType = NetProtocol::ChType_None;
	BitReader Data;
};

struct NetIncomingPacket
{
	uint32_t PacketId = 0;
	std::vector<uint32_t> Acks;
	std::vector<NetIncomingBunch> Bunches;
};

// Parses a datagram. The bunch readers point into the datagram memory, so it must outlive the result.
bool ParseNetPacket(const uint8_t* data, size_t size, NetIncomingPacket& out);

class NetPacketWriter
{
public:
	explicit NetPacketWriter(uint32_t packetId);

	void WriteAck(uint32_t ackPacketId);
	void WriteBunch(const NetBunch& bunch);

	// Size in bits the bunch header plus data would take, used to decide when a packet is full.
	static size_t BunchBits(const NetBunch& bunch);
	size_t BitCount() const { return bits.BitCount(); }

	// Adds the terminator bit and returns the datagram.
	std::vector<uint8_t> Finish();

private:
	BitWriter bits;
};
