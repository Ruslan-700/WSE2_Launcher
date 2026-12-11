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

	// Polled between reads. Returning true abandons the transfer, which is then reported
	// as the caller's own abort instead of as a failure.
	using CancelCallback = std::function<bool()>;

	// Called for each received chunk after it has been written to the destination file.
	// Returning false aborts the transfer and deletes the temporary file. The update
	// path uses this to feed a streaming SHA-256 while the archive is being written.
	using DataCallback = std::function<bool(const char* Data, unsigned long Size)>;

	// Per-request limits, so a call site states what it wants instead of filling in three
	// positional arguments. WinHTTP applies its timeouts per operation, so they cannot
	// bound a transfer on their own: a server that keeps trickling bytes never trips one.
	// TotalBudgetMs is therefore also checked between reads, which limits the overrun of
	// the budget to at most the one operation that is already blocked inside WinHTTP.
	struct Options
	{
		// One operation: resolve, connect, send, or a single read. 0 keeps the generous
		// defaults (15 s to answer, 30 s between reads) that the archive download wants.
		int OpTimeoutMs = 0;
		// Wall clock for the whole transfer; 0 leaves it unbounded.
		int TotalBudgetMs = 0;
		// Stop after this many body bytes, so that a source can be ranked on a sample.
		uint64_t MaxBytes = 0;
		CancelCallback Cancelled;
	};

	// OutHttpStatus receives the HTTP status code when a response was received; it is 0
	// when the request failed before the status line (timeout, TLS, DNS, ...).
	bool Get(const std::wstring& Url, const Options& Options, std::string& OutBody,
	         std::string& OutError, int* OutHttpStatus = nullptr);
	bool DownloadToFile(const std::wstring& Url, const std::wstring& DestinationPath,
	                    const Options& Options, const ProgressCallback& Progress,
	                    const DataCallback& OnData, std::string& OutError);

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

	// Fetches at most Options.MaxBytes so sources can be ranked against each other. Ok is
	// false when the host sent less than 32 KB, which is a stalled connection, not a slow
	// one, and when the transfer was abandoned instead of measured.
	bool Probe(const std::wstring& Url, const Options& Options, ProbeResult& Out, std::string& OutError);
}
