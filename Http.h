#pragma once
#include <string>
#include <functional>
#include <cstdint>

// Minimal HTTPS client built on WinHTTP. SFML's sf::Http speaks plain HTTP only,
// so GitHub (HTTPS-only) is unreachable through it.
namespace Http
{
	// Called while the body is being received. Total is 0 when the server sends no
	// Content-Length. Return false to abort the transfer.
	using ProgressCallback = std::function<bool(uint64_t Downloaded, uint64_t Total)>;

	// A TimeoutMs of 0 keeps the defaults (15s to answer, 30s between reads); a mirror
	// under test gets a short one so a dead host cannot hold the caller for half a minute.
	bool Get(const std::wstring& Url, std::string& OutBody, std::string& OutError, int TimeoutMs = 0);
	bool DownloadToFile(const std::wstring& Url, const std::wstring& DestinationPath, const ProgressCallback& Progress, std::string& OutError, int TimeoutMs = 0);

	// How fast a host actually pushed bytes, measured over the first MaxBytes of a file
	// with the time to the first byte left out. The first bytes come along so the caller
	// can tell an archive from an error page that answered with 200.
	struct ProbeResult
	{
		bool Ok = false;
		uint64_t Bytes = 0;
		double BytesPerSecond = 0.0;
		char Head[4] = {};
		uint32_t HeadBytes = 0;
	};

	// Fetches at most MaxBytes so mirrors can be ranked against each other. Ok is false
	// when the host sent less than 32 KB, which is a stalled connection, not a slow one.
	bool Probe(const std::wstring& Url, uint64_t MaxBytes, int TimeoutMs, ProbeResult& Out, std::string& OutError);

	// True when the last failure was caused by the progress callback returning false.
	bool WasAborted(const std::string& Error);
}
