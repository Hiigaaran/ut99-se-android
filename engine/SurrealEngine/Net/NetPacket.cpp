#include "NetPacket.h"

using namespace NetProtocol;

bool ParseNetPacket(const uint8_t* data, size_t size, NetIncomingPacket& out)
{
	BitReader reader;
	if (!BitReader::FromPacket(data, size, reader))
		return false;

	out = {};
	out.PacketId = reader.ReadInt(MaxPacketId);
	while (!reader.AtEnd() && !reader.IsError())
	{
		if (reader.ReadBit())
		{
			out.Acks.push_back(reader.ReadInt(MaxPacketId));
			continue;
		}

		NetIncomingBunch bunch;
		bunch.bControl = reader.ReadBit();
		if (bunch.bControl)
		{
			bunch.bOpen = reader.ReadBit();
			bunch.bClose = reader.ReadBit();
		}
		bunch.bReliable = reader.ReadBit();
		bunch.ChIndex = reader.ReadInt(MaxChannels);
		if (bunch.bReliable)
			bunch.ChSequence = reader.ReadInt(MaxChSequence);
		if (bunch.bReliable || bunch.bOpen)
			bunch.ChType = reader.ReadInt(ChType_Max);
		uint32_t dataBits = reader.ReadInt(MaxPacketSize * 8);
		if (reader.IsError() || dataBits > reader.BitsLeft())
			return false;
		bunch.Data = reader.ReadSubStream(dataBits);
		out.Bunches.push_back(bunch);
	}
	return !reader.IsError();
}

NetPacketWriter::NetPacketWriter(uint32_t packetId)
{
	bits.WriteInt(packetId, MaxPacketId);
}

void NetPacketWriter::WriteAck(uint32_t ackPacketId)
{
	bits.WriteBit(true);
	bits.WriteInt(ackPacketId, MaxPacketId);
}

static void WriteBunchHeader(BitWriter& bits, const NetBunch& bunch)
{
	bits.WriteBit(false);
	bits.WriteBit(bunch.bControl);
	if (bunch.bControl)
	{
		bits.WriteBit(bunch.bOpen);
		bits.WriteBit(bunch.bClose);
	}
	bits.WriteBit(bunch.bReliable);
	bits.WriteInt(bunch.ChIndex, MaxChannels);
	if (bunch.bReliable)
		bits.WriteInt(bunch.ChSequence, MaxChSequence);
	if (bunch.bReliable || bunch.bOpen)
		bits.WriteInt(bunch.ChType, ChType_Max);
	bits.WriteInt((uint32_t)bunch.Data.BitCount(), MaxPacketSize * 8);
}

void NetPacketWriter::WriteBunch(const NetBunch& bunch)
{
	WriteBunchHeader(bits, bunch);
	bits.Append(bunch.Data);
}

size_t NetPacketWriter::BunchBits(const NetBunch& bunch)
{
	BitWriter header;
	WriteBunchHeader(header, bunch);
	return header.BitCount() + bunch.Data.BitCount();
}

std::vector<uint8_t> NetPacketWriter::Finish()
{
	BitWriter result = bits;
	result.WriteBit(true);
	return result.Data();
}
