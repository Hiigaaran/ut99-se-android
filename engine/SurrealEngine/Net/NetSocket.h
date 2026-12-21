#pragma once

#include <cstdint>
#include <string>

// Minimal non-blocking IPv4 UDP socket for Windows, Linux and Android.
// Addresses and ports are kept in host byte order.

struct NetAddress
{
	uint32_t ip = 0; // host byte order, 127.0.0.1 == 0x7f000001
	uint16_t port = 0;

	bool operator==(const NetAddress& other) const { return ip == other.ip && port == other.port; }
	bool operator!=(const NetAddress& other) const { return !(*this == other); }

	std::string ToString() const;

	// Accepts "1.2.3.4", "1.2.3.4:7777" or "host.name:7777". Blocks while resolving a host name.
	static bool Resolve(const std::string& text, uint16_t defaultPort, NetAddress& out);
};

class UdpSocket
{
public:
	UdpSocket() = default;
	~UdpSocket();
	UdpSocket(const UdpSocket&) = delete;
	UdpSocket& operator=(const UdpSocket&) = delete;

	// Opens the socket and binds it. port 0 binds any free port.
	bool Open(uint16_t port = 0);
	void Close();
	bool IsOpen() const { return handle != InvalidHandle; }

	uint16_t LocalPort() const { return localPort; }

	bool SendTo(const NetAddress& to, const void* data, size_t size);

	// Returns the number of bytes read, 0 when nothing is waiting, -1 on error.
	int ReceiveFrom(NetAddress& from, void* buffer, size_t bufferSize);

	int LastError() const { return lastError; }

private:
#ifdef _WIN32
	using Handle = uintptr_t;
	static constexpr Handle InvalidHandle = ~(Handle)0;
#else
	using Handle = int;
	static constexpr Handle InvalidHandle = -1;
#endif
	Handle handle = InvalidHandle;
	uint16_t localPort = 0;
	int lastError = 0;
};
