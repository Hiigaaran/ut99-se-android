#include "BitStream.h"

#include <cstring>

void BitWriter::WriteBit(bool value)
{
	if ((numBits & 7) == 0)
		data.push_back(0);
	if (value)
		data.back() |= (uint8_t)(1 << (numBits & 7));
	numBits++;
}

void BitWriter::WriteBits(uint32_t value, int count)
{
	for (int i = 0; i < count; i++)
		WriteBit((value >> i) & 1);
}

void BitWriter::WriteBytes(const void* src, size_t size)
{
	const uint8_t* bytes = (const uint8_t*)src;
	for (size_t i = 0; i < size; i++)
		WriteBits(bytes[i], 8);
}

void BitWriter::WriteInt(uint32_t value, uint32_t maxValue)
{
	if (maxValue > 1 && value >= maxValue)
		value = maxValue - 1;
	uint32_t written = 0;
	for (uint32_t mask = 1; written + mask < maxValue && mask != 0; mask <<= 1)
	{
		bool bit = (value & mask) != 0;
		WriteBit(bit);
		if (bit)
			written |= mask;
	}
}

void BitWriter::WriteCompactIndex(int32_t value)
{
	uint32_t v = value < 0 ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
	uint8_t first = (value < 0 ? 0x80 : 0) | (v < 0x40 ? 0 : 0x40) | (v & 0x3f);
	WriteByte(first);
	v >>= 6;
	while (v != 0)
	{
		uint8_t next = (v < 0x80 ? 0 : 0x80) | (v & 0x7f);
		WriteByte(next);
		v >>= 7;
	}
}

void BitWriter::WriteString(const std::string& text)
{
	if (text.empty())
	{
		WriteCompactIndex(0);
		return;
	}
	WriteCompactIndex((int32_t)text.size() + 1);
	WriteBytes(text.data(), text.size());
	WriteByte(0);
}

void BitWriter::WriteInt32(int32_t value)
{
	WriteBits((uint32_t)value, 32);
}

void BitWriter::WriteFloat(float value)
{
	uint32_t bits;
	memcpy(&bits, &value, 4);
	WriteBits(bits, 32);
}

void BitWriter::Append(const BitWriter& other)
{
	for (size_t i = 0; i < other.numBits; i++)
		WriteBit((other.data[i >> 3] >> (i & 7)) & 1);
}

/////////////////////////////////////////////////////////////////////////////

bool BitReader::FromPacket(const uint8_t* data, size_t size, BitReader& out)
{
	if (size == 0 || data[size - 1] == 0)
		return false;

	uint8_t last = data[size - 1];
	int highBit = 7;
	while (!(last & (1 << highBit)))
		highBit--;
	out = BitReader(data, (size - 1) * 8 + highBit);
	return true;
}

bool BitReader::ReadBit()
{
	if (pos >= numBits)
	{
		error = true;
		return false;
	}
	bool bit = (data[pos >> 3] >> (pos & 7)) & 1;
	pos++;
	return bit;
}

uint32_t BitReader::ReadBits(int count)
{
	uint32_t value = 0;
	for (int i = 0; i < count; i++)
		value |= (uint32_t)ReadBit() << i;
	return value;
}

void BitReader::ReadBytes(void* dest, size_t size)
{
	uint8_t* bytes = (uint8_t*)dest;
	for (size_t i = 0; i < size; i++)
		bytes[i] = (uint8_t)ReadBits(8);
}

uint32_t BitReader::ReadInt(uint32_t maxValue)
{
	uint32_t value = 0;
	for (uint32_t mask = 1; value + mask < maxValue && mask != 0; mask <<= 1)
	{
		if (ReadBit())
			value |= mask;
	}
	return value;
}

int32_t BitReader::ReadCompactIndex()
{
	uint8_t b = ReadByte();
	bool negative = (b & 0x80) != 0;
	uint32_t value = b & 0x3f;
	if (b & 0x40)
	{
		int shift = 6;
		for (int i = 0; i < 4; i++)
		{
			b = ReadByte();
			value |= (uint32_t)(b & 0x7f) << shift;
			shift += 7;
			if (!(b & 0x80))
				break;
		}
	}
	return negative ? -(int32_t)value : (int32_t)value;
}

std::string BitReader::ReadString()
{
	int32_t length = ReadCompactIndex();
	if (length <= 0 || (size_t)length * 8 > BitsLeft())
	{
		if (length != 0)
			error = true;
		return {};
	}

	std::string text;
	text.resize(length);
	ReadBytes(&text[0], length);
	if (!text.empty() && text.back() == 0)
		text.pop_back();
	return text;
}

int32_t BitReader::ReadInt32()
{
	return (int32_t)ReadBits(32);
}

float BitReader::ReadFloat()
{
	uint32_t bits = ReadBits(32);
	float value;
	memcpy(&value, &bits, 4);
	return value;
}

BitReader BitReader::ReadSubStream(size_t count)
{
	if (count > BitsLeft())
	{
		error = true;
		count = BitsLeft();
	}
	// Sub streams point at the same memory and start at the current bit.
	BitReader sub;
	sub.data = data;
	sub.pos = pos;
	sub.numBits = pos + count;
	pos += count;
	return sub;
}
