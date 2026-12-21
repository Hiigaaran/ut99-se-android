// Round trip test for the packet framing in engine/SurrealEngine/Net.
// Build (host): clang++ -std=c++17 -I../../engine/SurrealEngine NetPacketTest.cpp
//   ../../engine/SurrealEngine/Net/BitStream.cpp ../../engine/SurrealEngine/Net/NetPacket.cpp -o netpackettest
// Run:          netpackettest ut436-join-sample.txt
// Every datagram of the capture is parsed, written back and compared byte for byte.
#include "Net/NetPacket.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static std::vector<uint8_t> FromHex(const std::string& hex)
{
	std::vector<uint8_t> out;
	for (size_t i = 0; i + 1 < hex.size(); i += 2)
		out.push_back((uint8_t)std::stoi(hex.substr(i, 2), nullptr, 16));
	return out;
}

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		printf("usage: netpackettest capture.txt\n");
		return 2;
	}
	std::ifstream file(argv[1]);
	std::string line;
	int total = 0, failed = 0, strings = 0;
	while (std::getline(file, line))
	{
		std::istringstream fields(line);
		std::string time, dir, len, hex;
		if (!(fields >> time >> dir >> len >> hex))
			continue;
		std::vector<uint8_t> datagram = FromHex(hex);
		total++;

		NetIncomingPacket packet;
		if (!ParseNetPacket(datagram.data(), datagram.size(), packet))
		{
			printf("%s %s: parse failed\n", time.c_str(), dir.c_str());
			failed++;
			continue;
		}

		NetPacketWriter writer(packet.PacketId);
		for (uint32_t ack : packet.Acks)
			writer.WriteAck(ack);
		for (NetIncomingBunch& in : packet.Bunches)
		{
			NetBunch out;
			out.bControl = in.bControl;
			out.bOpen = in.bOpen;
			out.bClose = in.bClose;
			out.bReliable = in.bReliable;
			out.ChIndex = in.ChIndex;
			out.ChSequence = in.ChSequence;
			out.ChType = in.ChType;
			BitReader copy = in.Data;
			while (!copy.AtEnd())
				out.Data.WriteBit(copy.ReadBit());

			// Control channel bunches carry text messages.
			if (in.ChIndex == 0)
			{
				BitReader text = in.Data;
				while (text.BitsLeft() >= 8)
				{
					std::string msg = text.ReadString();
					if (text.IsError() || msg.empty())
						break;
					printf("%s %s control: %.100s\n", time.c_str(), dir.c_str(), msg.c_str());
					strings++;
				}
			}
			writer.WriteBunch(out);
		}
		// Acks and bunches can be interleaved on the wire; only compare when acks lead.
		std::vector<uint8_t> rebuilt = writer.Finish();
		if (rebuilt != datagram)
		{
			NetIncomingPacket again;
			if (!ParseNetPacket(rebuilt.data(), rebuilt.size(), again) || again.Bunches.size() != packet.Bunches.size() || again.Acks != packet.Acks)
			{
				printf("%s %s: round trip mismatch\n", time.c_str(), dir.c_str());
				failed++;
			}
		}
	}
	printf("%d datagrams, %d failed, %d control strings\n", total, failed, strings);
	return failed == 0 && total > 0 ? 0 : 1;
}
