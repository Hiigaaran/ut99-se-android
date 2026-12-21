#include "HttpGet.h"
#include "NetSocket.h"

#include <cstring>
#include <cstdlib>
#include <cctype>
#include <algorithm>

#ifdef _WIN32
#include <WinSock2.h>
#include <WS2tcpip.h>
typedef SOCKET NativeSocket;
static const NativeSocket BadSocket = INVALID_SOCKET;
static void CloseNative(NativeSocket s) { closesocket(s); }
static void InitHttpSockets()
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
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int NativeSocket;
static const NativeSocket BadSocket = -1;
static void CloseNative(NativeSocket s) { close(s); }
static void InitHttpSockets() {}
#endif

namespace
{
	std::string Lower(std::string text)
	{
		for (char& c : text)
			c = (char)tolower((unsigned char)c);
		return text;
	}

	// Splits http://host[:port]/path; false for anything but plain http.
	bool SplitUrl(const std::string& url, std::string& hostPort, std::string& path)
	{
		if (Lower(url.substr(0, 7)) != "http://")
			return false;
		size_t slash = url.find('/', 7);
		hostPort = url.substr(7, slash == std::string::npos ? std::string::npos : slash - 7);
		path = slash == std::string::npos ? "/" : url.substr(slash);
		return !hostPort.empty();
	}

	bool Request(const std::string& url, int timeoutSeconds, int& status, std::string& headers, std::vector<uint8_t>& body, std::string& error, std::atomic<uint64_t>* received)
	{
		std::string hostPort, path;
		if (!SplitUrl(url, hostPort, path))
		{
			error = "unsupported URL " + url;
			return false;
		}
		NetAddress address;
		if (!NetAddress::Resolve(hostPort, 80, address))
		{
			error = "could not resolve " + hostPort;
			return false;
		}

		InitHttpSockets();
		NativeSocket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (s == BadSocket)
		{
			error = "could not open a socket";
			return false;
		}
#ifdef _WIN32
		DWORD timeout = (DWORD)timeoutSeconds * 1000;
#else
		timeval timeout = { timeoutSeconds, 0 };
#endif
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeout, sizeof(timeout));

		sockaddr_in addr = {};
		addr.sin_family = AF_INET;
		addr.sin_addr.s_addr = htonl(address.ip);
		addr.sin_port = htons(address.port);
		if (connect(s, (const sockaddr*)&addr, sizeof(addr)) != 0)
		{
			CloseNative(s);
			error = "could not connect to " + hostPort;
			return false;
		}

		std::string hostHeader = address.port == 80 ? hostPort.substr(0, hostPort.find(':')) : hostPort;
		std::string request = "GET " + path + " HTTP/1.0\r\nHost: " + hostHeader + "\r\nUser-Agent: Unreal\r\nConnection: close\r\n\r\n";
		size_t sent = 0;
		while (sent < request.size())
		{
			int n = send(s, request.data() + sent, (int)(request.size() - sent), 0);
			if (n <= 0)
			{
				CloseNative(s);
				error = "could not send the request";
				return false;
			}
			sent += n;
		}

		// HTTP/1.0 with Connection: close: the body ends when the server closes.
		std::vector<uint8_t> response;
		char buffer[16384];
		while (true)
		{
			int n = recv(s, buffer, sizeof(buffer), 0);
			if (n == 0)
				break;
			if (n < 0)
			{
				CloseNative(s);
				error = "the connection to " + hostPort + " failed or timed out";
				return false;
			}
			response.insert(response.end(), buffer, buffer + n);
			if (received)
				*received = response.size();
		}
		CloseNative(s);

		static const char separator[] = "\r\n\r\n";
		auto end = std::search(response.begin(), response.end(), separator, separator + 4);
		if (end == response.end())
		{
			error = "bad HTTP response";
			return false;
		}
		headers.assign(response.begin(), end);
		body.assign(end + 4, response.end());
		size_t space = headers.find(' ');
		status = space == std::string::npos ? 0 : std::atoi(headers.c_str() + space + 1);

		std::string lower = Lower(headers);
		size_t length = lower.find("\r\ncontent-length:");
		if (length != std::string::npos)
		{
			size_t expected = (size_t)std::strtoull(headers.c_str() + length + 17, nullptr, 10);
			if (status == 200 && body.size() < expected)
			{
				error = "the download from " + hostPort + " was cut short";
				return false;
			}
			if (body.size() > expected)
				body.resize(expected);
		}
		return true;
	}

	std::string HeaderValue(const std::string& headers, const std::string& name)
	{
		std::string lower = Lower(headers);
		size_t pos = lower.find("\r\n" + Lower(name) + ":");
		if (pos == std::string::npos)
			return {};
		pos += name.size() + 3;
		size_t end = headers.find("\r\n", pos);
		std::string value = headers.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
		while (!value.empty() && value.front() == ' ')
			value.erase(value.begin());
		return value;
	}
}

bool HttpGet(const std::string& url, std::vector<uint8_t>& body, std::string& error, int timeoutSeconds, std::atomic<uint64_t>* received)
{
	std::string current = url;
	for (int redirect = 0; redirect < 4; redirect++)
	{
		int status = 0;
		std::string headers;
		if (!Request(current, timeoutSeconds, status, headers, body, error, received))
			return false;
		if (status == 200)
			return true;
		if ((status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && redirect < 3)
		{
			std::string location = HeaderValue(headers, "Location");
			if (location.empty())
				break;
			if (location[0] == '/')
			{
				std::string hostPort, path;
				SplitUrl(current, hostPort, path);
				location = "http://" + hostPort + location;
			}
			current = location;
			continue;
		}
		error = "HTTP status " + std::to_string(status) + " for " + current;
		return false;
	}
	error = "too many redirects for " + url;
	return false;
}
