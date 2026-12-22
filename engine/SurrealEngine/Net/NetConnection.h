#pragma once

#include "NetSocket.h"
#include "NetPacket.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <chrono>

// Client side connection to an Unreal Engine 1 server (UT 436 protocol, see docs/multiplayer.md).
// Owns the UDP socket, numbers and acknowledges packets, resends reliable bunches that were
// not acknowledged and delivers reliable bunches in order per channel.
class NetClientConnection
{
public:
	enum class State
	{
		Closed,
		Connecting,   // HELLO sent, waiting for CHALLENGE
		LoggingIn,    // LOGIN sent, waiting for WELCOME
		Welcomed,     // WELCOME received, the map can be loaded
		Joined,       // JOIN sent
		Failed
	};

	struct PackageUse
	{
		std::string Guid;
		std::string Package;
		std::string FileName;
		int Flags = 0;
		int Size = 0;
		int Generation = 0;
	};

	// A way the server offers to get packages (DLMGR), in its order of preference.
	struct DownloadManager
	{
		std::string Class;   // IpDrv.HTTPDownload or Engine.ChannelDownload
		std::string Params;  // the redirect URL for HTTPDownload
		bool Compression = false;
	};

	bool Connect(const std::string& address, const std::string& loginURL, int netSpeed = 2600);
	void Close();

	// Receives what arrived, handles it and sends what is due. Call it every frame.
	// The connection keeps its own clock, so blocking waits elsewhere don't confuse its timers.
	void Tick();

	// Tells the server we leave (closes the control channel) and closes the socket.
	void Disconnect();

	void Join();
	// HAVE lines sent just before JOIN.
	void SetHaveMessages(const std::vector<std::string>& messages) { haveMessages = messages; }

	// Asks the server for the file of a package it uses (by GUID) on a file channel. The server
	// sends the bytes of the file and closes the channel; see GetDownload.
	void RequestFile(const std::string& guid);
	enum class DownloadState { None, Running, Done, Failed };
	DownloadState GetDownloadState() const { return downloadState; }
	const std::vector<uint8_t>& GetDownload() const { return download; }
	size_t GetDownloadedBytes() const { return download.size(); }

	// Queues a bunch of data for an actor channel the server opened.
	void SendActorBunch(uint32_t channel, const BitWriter& data, bool reliable);

	State GetState() const { return state; }
	const std::string& GetError() const { return error; }
	// The server's FAILCODE after a failed login: NEEDPW or WRONGPW for a password, else empty.
	const std::string& GetFailCode() const { return failCode; }
	const std::string& GetLevel() const { return welcomeLevel; }
	const std::vector<PackageUse>& GetPackageUses() const { return uses; }
	const std::vector<DownloadManager>& GetDownloadManagers() const { return downloadManagers; }

	// Called for each actor channel the server opens: channel index and the object index
	// (class of a spawned actor or a map actor) in the package map.
	std::function<void(uint32_t channel, uint32_t objectIndex)> OnActorChannelOpened;
	std::function<void(uint32_t channel)> OnActorChannelClosed;
	// Called for the bits of every in-order bunch of an actor channel.
	std::function<void(uint32_t channel, BitReader& data)> OnActorBunch;

	// Total number of objects of the package map, available after WELCOME.
	uint32_t PackageMapSize = 0;

	// Answer to the server's CHALLENGE, as computed by UT 436 clients (derived from observed pairs).
	static int32_t ChallengeResponse(uint32_t challenge);

private:
	struct OutgoingBunch
	{
		NetBunch Bunch;
		uint32_t PacketId = 0;
		double SentTime = 0.0;
	};

	struct ChannelState
	{
		uint32_t Type = 0;
		bool Open = false;
		// The reliable sequences go on counting when a channel index is closed and opened again.
		uint32_t OutSequence = 0;
		uint32_t InSequence = 0; // last reliable sequence delivered
		std::map<uint32_t, std::pair<NetIncomingBunch, std::vector<uint8_t>>> Waiting; // out of order reliable bunches
	};

	void SendControl(const std::vector<std::string>& messages, bool open = false);
	void QueueReliable(NetBunch bunch);
	void SendPacket(double now);
	void HandleDatagram(const uint8_t* data, size_t size, double now);
	void HandleBunch(NetIncomingBunch& bunch);
	void DeliverBunch(NetIncomingBunch& bunch);
	void HandleControlMessage(const std::string& message);
	void Fail(const std::string& message);

	UdpSocket socket;
	NetAddress server;
	State state = State::Closed;
	std::string error;
	std::string pendingFailure;
	std::string failCode;
	std::string loginURL;
	int netSpeed = 2600;

	uint32_t outPacketId = 0;
	std::vector<uint32_t> pendingAcks;
	std::deque<NetBunch> sendQueue;           // waiting to go out
	std::vector<OutgoingBunch> unacknowledged; // reliable bunches waiting for an ack
	std::map<uint32_t, ChannelState> channels;
	double lastSendTime = 0.0;
	double lastReceiveTime = 0.0;
	double now = 0.0;

	std::string welcomeLevel;
	std::vector<PackageUse> uses;
	std::vector<DownloadManager> downloadManagers;
	std::vector<std::string> haveMessages;
	std::chrono::steady_clock::time_point clockStart = std::chrono::steady_clock::now();
	uint32_t downloadChannel = 0;
	DownloadState downloadState = DownloadState::None;
	std::vector<uint8_t> download;
};
