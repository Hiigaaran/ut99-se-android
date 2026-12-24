#include "UzFile.h"

#include <cstring>

namespace
{
	class BitInput
	{
	public:
		BitInput(const uint8_t* data, size_t size) : data(data), bitCount(size * 8) {}

		bool Bit(int& value)
		{
			if (pos >= bitCount)
				return false;
			value = (data[pos >> 3] >> (pos & 7)) & 1;
			pos++;
			return true;
		}

		bool Bits(int count, int& value)
		{
			value = 0;
			for (int i = 0; i < count; i++)
			{
				int bit;
				if (!Bit(bit))
					return false;
				value |= bit << i;
			}
			return true;
		}

	private:
		const uint8_t* data;
		size_t bitCount;
		size_t pos = 0;
	};

	uint32_t ReadU32(const uint8_t* p)
	{
		return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
	}

	// Huffman tree, stored before the codes: a 1 bit is an inner node followed by its two
	// children (0 side first), a 0 bit is a leaf followed by its 8 bit symbol.
	struct HuffmanNode
	{
		int Child[2] = { -1, -1 };
		int Symbol = -1;
	};

	bool ReadTree(BitInput& input, std::vector<HuffmanNode>& nodes, int depth, int& index)
	{
		if (depth > 300 || nodes.size() > 1024)
			return false;
		int inner;
		if (!input.Bit(inner))
			return false;
		index = (int)nodes.size();
		nodes.emplace_back();
		if (!inner)
			return input.Bits(8, nodes[index].Symbol);
		for (int side = 0; side < 2; side++)
		{
			int child;
			if (!ReadTree(input, nodes, depth + 1, child))
				return false;
			nodes[index].Child[side] = child;
		}
		return true;
	}

	bool UndoHuffman(const uint8_t* data, size_t size, std::vector<uint8_t>& out)
	{
		if (size < 4)
			return false;
		uint32_t length = ReadU32(data);
		if (length > 512u * 1024 * 1024)
			return false;
		BitInput input(data + 4, size - 4);
		std::vector<HuffmanNode> nodes;
		int root;
		if (!ReadTree(input, nodes, 0, root))
			return false;
		out.clear();
		out.reserve(length);
		for (uint32_t i = 0; i < length; i++)
		{
			int node = root;
			while (nodes[node].Symbol < 0)
			{
				int bit;
				if (!input.Bit(bit))
					return false;
				node = nodes[node].Child[bit];
			}
			out.push_back((uint8_t)nodes[node].Symbol);
		}
		return true;
	}

	void UndoMoveToFront(std::vector<uint8_t>& data)
	{
		uint8_t list[256];
		for (int i = 0; i < 256; i++)
			list[i] = (uint8_t)i;
		for (uint8_t& value : data)
		{
			int index = value;
			uint8_t symbol = list[index];
			memmove(list + 1, list, index);
			list[0] = symbol;
			value = symbol;
		}
	}

	// Each block: int32 length n, int32 (unused here), int32 end position, then n+1 bytes: the last
	// column of the sorted rotations with an end marker at the end position, which sorts after
	// every byte. Decoding starts at the end marker's row.
	bool UndoBurrowsWheeler(const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
	{
		out.clear();
		size_t pos = 0;
		std::vector<uint32_t> order;
		while (pos < in.size())
		{
			if (in.size() - pos < 12)
				return false;
			uint32_t length = ReadU32(&in[pos]);
			uint32_t end = ReadU32(&in[pos + 8]);
			pos += 12;
			if (length > in.size() - pos - 1 || end > length)
				return false;
			const uint8_t* column = &in[pos];
			uint32_t count = length + 1;
			pos += count;

			// Stable sort of the column by symbol (the end marker is symbol 256).
			uint32_t start[258] = {};
			for (uint32_t i = 0; i < count; i++)
				start[(i == end ? 256 : column[i]) + 1]++;
			for (int s = 1; s < 258; s++)
				start[s] += start[s - 1];
			order.resize(count);
			for (uint32_t i = 0; i < count; i++)
				order[start[i == end ? 256 : column[i]]++] = i;

			uint32_t row = end;
			for (uint32_t i = 0; i < length; i++)
			{
				row = order[row];
				if (row == end)
					return false;
				out.push_back(column[row]);
			}
		}
		return true;
	}

	// After five equal bytes comes one byte with the length of the whole run.
	bool UndoRunLength(const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
	{
		out.clear();
		out.reserve(in.size() * 2);
		int run = 0;
		int previous = -1;
		for (size_t i = 0; i < in.size(); i++)
		{
			uint8_t value = in[i];
			out.push_back(value);
			run = (value == previous) ? run + 1 : 1;
			previous = value;
			if (run == 5 && i + 1 < in.size())
			{
				int total = in[++i];
				if (total < 5)
					return false;
				out.insert(out.end(), total - 5, value);
				run = 0;
				previous = -1;
			}
		}
		return true;
	}

	// UE1 compact index: sign and 6 bits, then 7 bits per byte while the high bit is set.
	bool ReadCompactIndex(const std::vector<uint8_t>& data, size_t& pos, int& value)
	{
		if (pos >= data.size())
			return false;
		uint8_t b = data[pos++];
		bool negative = (b & 0x80) != 0;
		int result = b & 0x3f;
		if (b & 0x40)
		{
			int shift = 6;
			do
			{
				if (pos >= data.size() || shift > 27)
					return false;
				b = data[pos++];
				result |= (b & 0x7f) << shift;
				shift += 7;
			} while (b & 0x80);
		}
		value = negative ? -result : result;
		return true;
	}
}

bool DecompressUz(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, std::string& fileName, std::string& error)
{
	// 5678 is a variant some servers' redirects use (not written by ucc 436, 451 or 469, but read
	// by them): one more run length stage between Huffman and move-to-front.
	uint32_t signature = in.size() >= 5 ? ReadU32(in.data()) : 0;
	if (signature != 1234 && signature != 5678)
	{
		error = "not a .uz file";
		return false;
	}
	size_t pos = 4;
	int nameLength;
	if (!ReadCompactIndex(in, pos, nameLength) || nameLength < 0 || (size_t)nameLength > in.size() - pos)
	{
		error = "bad file name in .uz file";
		return false;
	}
	fileName.assign((const char*)&in[pos], nameLength);
	while (!fileName.empty() && fileName.back() == 0)
		fileName.pop_back();
	pos += nameLength;

	std::vector<uint8_t> a, b;
	if (!UndoHuffman(in.data() + pos, in.size() - pos, a))
	{
		error = "bad Huffman data in .uz file";
		return false;
	}
	if (signature == 5678)
	{
		if (!UndoRunLength(a, b))
		{
			error = "bad run length data in .uz file";
			return false;
		}
		a.swap(b);
	}
	UndoMoveToFront(a);
	if (!UndoBurrowsWheeler(a, b))
	{
		error = "bad block data in .uz file";
		return false;
	}
	if (!UndoRunLength(b, out))
	{
		error = "bad run length data in .uz file";
		return false;
	}
	return true;
}
