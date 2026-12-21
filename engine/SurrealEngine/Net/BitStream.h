#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Bit streams as used by the Unreal Engine 1 network protocol.
// Bits are stored least significant bit first within each byte.

class BitWriter
{
public:
	void WriteBit(bool value);
	void WriteBits(uint32_t value, int count);
	void WriteBytes(const void* data, size_t size);
	void WriteByte(uint8_t value) { WriteBits(value, 8); }

	// Variable length integer bounded by maxValue (exclusive): writes bits from the lowest up
	// and stops as soon as the next bit could no longer keep the value below maxValue.
	void WriteInt(uint32_t value, uint32_t maxValue);

	// Byte oriented helpers, written through the bit stream.
	void WriteCompactIndex(int32_t value);
	void WriteString(const std::string& text); // compact index length (with terminator) + chars + 0
	void WriteInt32(int32_t value);
	void WriteFloat(float value);

	void Append(const BitWriter& other);

	size_t BitCount() const { return numBits; }
	const std::vector<uint8_t>& Data() const { return data; }

private:
	std::vector<uint8_t> data;
	size_t numBits = 0;
};

class BitReader
{
public:
	BitReader() = default;
	BitReader(const uint8_t* data, size_t numBits) : data(data), numBits(numBits) {}

	// Datagrams end with a single 1 bit after the payload. Returns false if the datagram is empty
	// or the terminator is missing.
	static bool FromPacket(const uint8_t* data, size_t size, BitReader& out);

	bool ReadBit();
	uint32_t ReadBits(int count);
	void ReadBytes(void* dest, size_t size);
	uint8_t ReadByte() { return (uint8_t)ReadBits(8); }
	uint32_t ReadInt(uint32_t maxValue);

	int32_t ReadCompactIndex();
	std::string ReadString();
	int32_t ReadInt32();
	float ReadFloat();

	// Splits off the next count bits as their own reader.
	BitReader ReadSubStream(size_t count);

	size_t BitsLeft() const { return pos < numBits ? numBits - pos : 0; }
	size_t Position() const { return pos; }
	bool IsError() const { return error; }
	bool AtEnd() const { return pos >= numBits; }

private:
	const uint8_t* data = nullptr;
	size_t numBits = 0;
	size_t pos = 0;
	bool error = false;
};
