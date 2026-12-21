#include "NetSocket.h"

#include <cstring>

#ifdef _WIN32
#include <WinSock2.h>
#include <WS2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
typedef int socklen_t;
typedef SOCKET NativeSocket;
static int GetSocketError() { return WSAGetLastError(); }
static bool IsWouldBlock(int err) { return err == WSAEWOULDBLOCK; }
// A UDP socket on Windows reports WSAECONNRESET when an earlier send got an ICMP port unreachable.
static bool IsIgnorableReceiveError(int err) { return err == WSAECONNRESET || err == WSAEMSGSIZE; }
static void InitSockets()
{
	static bool initialized = false;
	if (!initialized)
	{
		WSADATA data;
		WSAStartup(MAKEWORD(2, 2), &data);
		initialized = true;
	}
}
#else
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
static int GetSocketError() { return errno; }
static bool IsWouldBlock(int err) { return err == EWOULDBLOCK || err == EAGAIN; }
static bool IsIgnorableReceiveError(int err) { return err == ECONNREFUSED; }
typedef int NativeSocket;
static void InitSockets() {}
static int closesocket(int fd) { return close(fd); }
#endif

std::string NetAddress::ToString() const
{
	return std::to_string((ip >> 24) & 0xff) + "." + std::to_string((ip >> 16) & 0xff) + "." +
		std::to_string((ip >> 8) & 0xff) + "." + std::to_string(ip & 0xff) + ":" + std::to_string(port);
}

bool NetAddress::Resolve(const std::string& text, uint16_t defaultPort, NetAddress& out)
{
	InitSockets();

	std::string host = text;
	uint16_t port = defaultPort;
	size_t colon = text.rfind(':');
	if (colon != std::string::npos)
	{
		host = text.substr(0, colon);
		int value = std::atoi(text.c_str() + colon + 1);
		if (value <= 0 || value > 65535)
			return false;
		port = (uint16_t)value;
	}
	if (host.empty())
		return false;

	addrinfo hints = {};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	addrinfo* result = nullptr;
	if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || !result)
		return false;

	const sockaddr_in* addr = (const sockaddr_in*)result->ai_addr;
	out.ip = ntohl(addr->sin_addr.s_addr);
	out.port = port;
	freeaddrinfo(result);
	return true;
}

UdpSocket::~UdpSocket()
{
	Close();
}

bool UdpSocket::Open(uint16_t port)
{
	InitSockets();
	Close();

	Handle h = (Handle)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (h == InvalidHandle)
	{
		lastError = GetSocketError();
		return false;
	}

#ifdef _WIN32
	u_long nonblocking = 1;
	ioctlsocket((SOCKET)h, FIONBIO, &nonblocking);
#else
	int flags = fcntl(h, F_GETFL, 0);
	fcntl(h, F_SETFL, flags | O_NONBLOCK);
#endif

	int bufferSize = 256 * 1024;
	setsockopt((NativeSocket)h, SOL_SOCKET, SO_RCVBUF, (const char*)&bufferSize, sizeof(bufferSize));
	setsockopt((NativeSocket)h, SOL_SOCKET, SO_SNDBUF, (const char*)&bufferSize, sizeof(bufferSize));

	sockaddr_in addr = {};
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port = htons(port);
	if (bind((NativeSocket)h, (const sockaddr*)&addr, sizeof(addr)) != 0)
	{
		lastError = GetSocketError();
		closesocket((NativeSocket)h);
		return false;
	}

	socklen_t size = sizeof(addr);
	getsockname((NativeSocket)h, (sockaddr*)&addr, &size);
	localPort = ntohs(addr.sin_port);
	handle = h;
	return true;
}

void UdpSocket::Close()
{
	if (handle != InvalidHandle)
	{
		closesocket((NativeSocket)handle);
		handle = InvalidHandle;
		localPort = 0;
	}
}

bool UdpSocket::SendTo(const NetAddress& to, const void* data, size_t size)
{
	if (handle == InvalidHandle)
		return false;

	sockaddr_in addr = {};
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(to.ip);
	addr.sin_port = htons(to.port);
	int result = sendto((NativeSocket)handle, (const char*)data, (int)size, 0, (const sockaddr*)&addr, sizeof(addr));
	if (result < 0)
	{
		lastError = GetSocketError();
		return false;
	}
	return true;
}

int UdpSocket::ReceiveFrom(NetAddress& from, void* buffer, size_t bufferSize)
{
	if (handle == InvalidHandle)
		return -1;

	while (true)
	{
		sockaddr_in addr = {};
		socklen_t size = sizeof(addr);
		int result = recvfrom((NativeSocket)handle, (char*)buffer, (int)bufferSize, 0, (sockaddr*)&addr, &size);
		if (result >= 0)
		{
			from.ip = ntohl(addr.sin_addr.s_addr);
			from.port = ntohs(addr.sin_port);
			return result;
		}

		int err = GetSocketError();
		if (IsWouldBlock(err))
			return 0;
		if (IsIgnorableReceiveError(err))
			continue;
		lastError = err;
		return -1;
	}
}
