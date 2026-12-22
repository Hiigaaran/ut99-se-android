#include "Precomp.h"
#include "NetConnection.h"
#include "Engine.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

using namespace NetProtocol;

int32_t NetClientConnection::ChallengeResponse(uint32_t challenge)
{
	// (C << 16) XOR (C >> 16) with a sign-extending shift: for a negative challenge (469 servers
	// send them) the high half is inverted compared to a plain rotation.
	uint32_t mixed = (challenge << 16) ^ (uint32_t)((int32_t)challenge >> 16);
	return (int32_t)(mixed ^ (challenge * 0xEDu) ^ 0x93FE92CEu);
}

bool NetClientConnection::Connect(const std::string& address, const std::string& url, int speed)
{
	Close();
	error.clear();
	if (!NetAddress::Resolve(address, 7777, server))
	{
		Fail("Could not resolve " + address);
		return false;
	}
	if (!socket.Open(0))
	{
		Fail("Could not open a UDP socket");
		return false;
	}
	loginURL = url;
	netSpeed = speed;
	state = State::Connecting;
	// A UT 400 install has UT 400 packages, so it says so: a 432+ server answers UPGRADE.
	// 436 is what this client speaks for everything else (469 servers accept it too).
	SendControl({ std::string("HELLO REVISION=0 MINVER=400 VER=") + (engine && engine->LaunchInfo.IsUnrealTournament() && engine->LaunchInfo.gameVersion == 400 ? "400" : "436") }, true);
	return true;
}

void NetClientConnection::Close()
{
	socket.Close();
	state = State::Closed;
	outPacketId = 0;
	pendingAcks.clear();
	sendQueue.clear();
	unacknowledged.clear();
	channels.clear();
	uses.clear();
	welcomeLevel.clear();
	pendingFailure.clear();
	failCode.clear();
	PackageMapSize = 0;
}

void NetClientConnection::Disconnect()
{
	if (state != State::Closed && state != State::Failed && socket.IsOpen())
	{
		NetBunch bunch;
		bunch.bControl = true;
		bunch.bClose = true;
		bunch.bReliable = true;
		bunch.ChIndex = 0;
		bunch.ChType = ChType_Control;
		QueueReliable(std::move(bunch));
		SendPacket(now);
	}
	Close();
}

void NetClientConnection::Join()
{
	if (state == State::Welcomed)
	{
		std::vector<std::string> messages = haveMessages;
		messages.push_back("JOIN");
		SendControl(messages);
		state = State::Joined;
	}
}

void NetClientConnection::Fail(const std::string& message)
{
	error = message;
	state = State::Failed;
}

void NetClientConnection::SendControl(const std::vector<std::string>& messages, bool open)
{
	NetBunch bunch;
	bunch.bControl = true;
	bunch.bOpen = open;
	bunch.bReliable = true;
	bunch.ChIndex = 0;
	bunch.ChType = ChType_Control;
	for (const std::string& msg : messages)
		bunch.Data.WriteString(msg);
	if (open)
	{
		channels[0].Type = ChType_Control;
		channels[0].Open = true;
	}
	QueueReliable(std::move(bunch));
}

void NetClientConnection::SendActorBunch(uint32_t channel, const BitWriter& data, bool reliable)
{
	if (state != State::Joined && state != State::Welcomed)
		return;
	NetBunch bunch;
	bunch.ChIndex = channel;
	bunch.ChType = ChType_Actor;
	bunch.bReliable = reliable;
	bunch.Data = data;
	if (reliable)
		QueueReliable(std::move(bunch));
	else
		sendQueue.push_back(std::move(bunch));
}

void NetClientConnection::RequestFile(const std::string& guid)
{
	// The GUID goes as four little endian 32 bit values, the same bytes as in the package header.
	BitWriter data;
	for (int i = 0; i < 4; i++)
	{
		uint32_t part = (guid.size() >= (size_t)(i + 1) * 8) ? (uint32_t)std::strtoul(guid.substr(i * 8, 8).c_str(), nullptr, 16) : 0;
		data.WriteInt32((int32_t)part);
	}

	// A client opened channel index the server does not use before JOIN.
	downloadChannel = 1;
	while (channels.count(downloadChannel) && channels[downloadChannel].Open)
		downloadChannel++;

	NetBunch bunch;
	bunch.ChIndex = downloadChannel;
	bunch.ChType = ChType_File;
	bunch.bOpen = true;
	bunch.bReliable = true;
	bunch.Data = data;
	ChannelState& ch = channels[downloadChannel];
	ch.Type = ChType_File;
	ch.Open = true;
	download.clear();
	downloadState = DownloadState::Running;
	QueueReliable(std::move(bunch));
}

void NetClientConnection::QueueReliable(NetBunch bunch)
{
	ChannelState& ch = channels[bunch.ChIndex];
	ch.OutSequence = (ch.OutSequence + 1) % MaxChSequence;
	bunch.ChSequence = ch.OutSequence;
	sendQueue.push_back(std::move(bunch));
}

void NetClientConnection::Tick()
{
	now = std::chrono::duration<double>(std::chrono::steady_clock::now() - clockStart).count();
	if (state == State::Closed || state == State::Failed)
		return;

	uint8_t buffer[2048];
	while (true)
	{
		NetAddress from;
		int size = socket.ReceiveFrom(from, buffer, sizeof(buffer));
		if (size <= 0)
			break;
		if (from != server)
			continue;
		lastReceiveTime = now;
		HandleDatagram(buffer, size, now);
	}

	if (lastReceiveTime == 0.0)
		lastReceiveTime = now;
	if (now - lastReceiveTime > 20.0)
	{
		Fail("Connection timed out");
		return;
	}

	// Reliable bunches not acknowledged within a second go out again.
	for (auto it = unacknowledged.begin(); it != unacknowledged.end();)
	{
		if (now - it->SentTime > 1.0)
		{
			sendQueue.push_back(it->Bunch);
			it = unacknowledged.erase(it);
		}
		else
		{
			++it;
		}
	}

	if (!pendingAcks.empty() || !sendQueue.empty() || now - lastSendTime > 0.5)
		SendPacket(now);
}

void NetClientConnection::SendPacket(double time)
{
	do
	{
		uint32_t packetId = outPacketId;
		outPacketId = (outPacketId + 1) % MaxPacketId;

		NetPacketWriter writer(packetId);
		for (uint32_t ack : pendingAcks)
			writer.WriteAck(ack);
		pendingAcks.clear();

		while (!sendQueue.empty())
		{
			NetBunch& bunch = sendQueue.front();
			if (writer.BitCount() + NetPacketWriter::BunchBits(bunch) + 1 > MaxPacketSize * 8 && writer.BitCount() > 32)
				break;
			writer.WriteBunch(bunch);
			if (bunch.bReliable)
				unacknowledged.push_back({ bunch, packetId, time });
			sendQueue.pop_front();
		}

		std::vector<uint8_t> datagram = writer.Finish();
		socket.SendTo(server, datagram.data(), datagram.size());
		lastSendTime = time;
	} while (!sendQueue.empty());
}

void NetClientConnection::HandleDatagram(const uint8_t* data, size_t size, double time)
{
	NetIncomingPacket packet;
	if (!ParseNetPacket(data, size, packet))
		return;

	pendingAcks.push_back(packet.PacketId);

	for (uint32_t ack : packet.Acks)
	{
		for (auto it = unacknowledged.begin(); it != unacknowledged.end();)
		{
			if (it->PacketId == ack)
				it = unacknowledged.erase(it);
			else
				++it;
		}
	}

	for (NetIncomingBunch& bunch : packet.Bunches)
	{
		HandleBunch(bunch);
		if (state == State::Failed)
			return;
	}
}

void NetClientConnection::HandleBunch(NetIncomingBunch& bunch)
{
	auto found = channels.find(bunch.ChIndex);
	if (found == channels.end() || !found->second.Open)
	{
		if (!bunch.bOpen && !bunch.bReliable)
			return; // unreliable data for a channel that is not open
		if (found == channels.end())
			found = channels.emplace(bunch.ChIndex, ChannelState()).first;
	}
	ChannelState& ch = found->second;

	if (!bunch.bReliable)
	{
		DeliverBunch(bunch);
		return;
	}

	uint32_t expected = (ch.InSequence + 1) % MaxChSequence;
	if (bunch.ChSequence == expected)
	{
		ch.InSequence = expected;
		DeliverBunch(bunch);

		// Deliver what was waiting for this one.
		while (true)
		{
			auto current = channels.find(bunch.ChIndex);
			if (current == channels.end())
				break; // closed by the bunch just delivered
			auto& state2 = current->second;
			uint32_t next = (state2.InSequence + 1) % MaxChSequence;
			auto it = state2.Waiting.find(next);
			if (it == state2.Waiting.end())
				break;
			NetIncomingBunch waiting = it->second.first;
			std::vector<uint8_t> bytes = std::move(it->second.second);
			state2.Waiting.erase(it);
			state2.InSequence = next;
			waiting.Data = BitReader(bytes.data(), waiting.Data.BitsLeft());
			DeliverBunch(waiting);
		}
	}
	else
	{
		// Ahead of what we expect: keep a copy until the missing ones arrive. Behind: a resend we already have.
		uint32_t distance = (bunch.ChSequence + MaxChSequence - expected) % MaxChSequence;
		if (distance < MaxChSequence / 2 && ch.Waiting.find(bunch.ChSequence) == ch.Waiting.end())
		{
			BitWriter copy;
			BitReader reader = bunch.Data;
			size_t bits = reader.BitsLeft();
			while (!reader.AtEnd())
				copy.WriteBit(reader.ReadBit());
			NetIncomingBunch stored = bunch;
			stored.Data = BitReader(nullptr, bits);
			ch.Waiting[bunch.ChSequence] = { stored, copy.Data() };
		}
	}
}

void NetClientConnection::DeliverBunch(NetIncomingBunch& bunch)
{
	ChannelState& ch = channels[bunch.ChIndex];
	if (bunch.bOpen || !ch.Open)
	{
		ch.Type = bunch.ChType;
		ch.Open = true;
	}
	uint32_t type = ch.Type;

	if (type == ChType_Control || bunch.ChIndex == 0)
	{
		BitReader reader = bunch.Data;
		while (reader.BitsLeft() >= 8 && state != State::Failed)
		{
			std::string message = reader.ReadString();
			if (reader.IsError())
				break;
			HandleControlMessage(message);
		}
		// FAILURE comes with the reason the player reads; a FAILCODE after it in the same bunch says
		// what kind of failure it is (NEEDPW, WRONGPW).
		if (!pendingFailure.empty())
			Fail(pendingFailure);
		return;
	}

	if (type == ChType_File)
	{
		if (bunch.ChIndex == downloadChannel && downloadState == DownloadState::Running)
		{
			BitReader reader = bunch.Data;
			while (reader.BitsLeft() >= 8)
				download.push_back(reader.ReadByte());
			if (bunch.bClose)
				downloadState = download.empty() ? DownloadState::Failed : DownloadState::Done;
		}
		if (bunch.bClose)
			ch.Open = false;
		return;
	}

	if (type == ChType_Actor)
	{
		BitReader reader = bunch.Data;
		if (bunch.bOpen && PackageMapSize > 0)
		{
			reader.ReadBit(); // always 0 in the captures
			uint32_t objectIndex = reader.ReadInt(PackageMapSize);
			if (OnActorChannelOpened)
				OnActorChannelOpened(bunch.ChIndex, objectIndex);
		}
		if (OnActorBunch)
			OnActorBunch(bunch.ChIndex, reader);
		if (bunch.bClose)
		{
			if (OnActorChannelClosed)
				OnActorChannelClosed(bunch.ChIndex);
			auto closed = channels.find(bunch.ChIndex);
			if (closed != channels.end())
			{
				closed->second.Open = false;
				closed->second.Type = 0;
			}
		}
	}
}

static std::string GetParam(const std::string& message, const std::string& key)
{
	std::string pattern = key + "=";
	size_t pos = message.find(pattern);
	while (pos != std::string::npos && pos > 0 && message[pos - 1] != ' ')
		pos = message.find(pattern, pos + 1);
	if (pos == std::string::npos)
		return {};
	pos += pattern.size();
	size_t end = message.find(' ', pos);
	return message.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

void NetClientConnection::HandleControlMessage(const std::string& message)
{
	if (message.rfind("CHALLENGE", 0) == 0)
	{
		uint32_t challenge = (uint32_t)std::strtoul(GetParam(message, "CHALLENGE").c_str(), nullptr, 10);
		std::string login = "LOGIN RESPONSE=" + std::to_string(ChallengeResponse(challenge)) + " URL=" + loginURL;
		SendControl({ "NETSPEED " + std::to_string(netSpeed), login });
		state = State::LoggingIn;
	}
	else if (message.rfind("USES", 0) == 0)
	{
		PackageUse use;
		use.Guid = GetParam(message, "GUID");
		use.Package = GetParam(message, "PKG");
		use.FileName = GetParam(message, "FNAME");
		use.Flags = std::atoi(GetParam(message, "FLAGS").c_str());
		use.Size = std::atoi(GetParam(message, "SIZE").c_str());
		use.Generation = std::atoi(GetParam(message, "GEN").c_str());
		uses.push_back(use);
	}
	else if (message.rfind("DLMGR", 0) == 0)
	{
		DownloadManager manager;
		manager.Class = GetParam(message, "CLASS");
		manager.Params = GetParam(message, "PARAMS");
		manager.Compression = std::atoi(GetParam(message, "COMPRESSION").c_str()) != 0;
		downloadManagers.push_back(manager);
	}
	else if (message.rfind("WELCOME", 0) == 0)
	{
		welcomeLevel = GetParam(message, "LEVEL");
		state = State::Welcomed;
	}
	else if (message.rfind("FAILCODE", 0) == 0)
	{
		failCode = message.size() > 9 ? message.substr(9) : std::string();
	}
	else if (message.rfind("FAILURE", 0) == 0)
	{
		pendingFailure = message;
	}
	else if (message.rfind("UPGRADE", 0) == 0)
	{
		Fail(message);
	}
}
