#include "Http.h"
#include <windows.h>
#include <winhttp.h>
#include <chrono>
#include <fstream>
#include <vector>
#pragma comment(lib, "winhttp.lib")

namespace
{
	struct Handle
	{
		HINTERNET Value = nullptr;
		~Handle() { if (Value) WinHttpCloseHandle(Value); }
		operator HINTERNET() const { return Value; }
	};

	std::string DescribeLastError(const char* Stage)
	{
		return std::string(Stage) + " failed (WinHTTP error " + std::to_string(GetLastError()) + ")";
	}

	// Receives the response body in chunks; returning false aborts the transfer.
	using SinkCallback = std::function<bool(const char* Data, unsigned long Size)>;

	// Why a transfer stopped. Aborted is the caller's own doing (the cancel callback or a
	// progress callback returning false) and carries no error message. TimedOut is the
	// wall-clock budget running out: the transfer did not finish, but what arrived until
	// then is real, which is what a probe measures.
	enum class Status { Ok, Failed, Aborted, TimedOut };

	// Below this a probe has seen a stall rather than a slow host, so the result is not
	// worth ranking.
	const uint64_t MinProbeBytes = 32 * 1024;

	Status Receive(const std::wstring& Url, const Http::Options& Options, const SinkCallback& Sink,
	               const Http::ProgressCallback& Progress, std::string& OutError, int* OutHttpStatus)
	{
		if (OutHttpStatus) *OutHttpStatus = 0;
		const auto Start = std::chrono::steady_clock::now();
		// A blocked WinHTTP call cannot be interrupted from the outside, so the budget is
		// enforced here instead: between reads, at chunk granularity. Closing the request
		// handle from another thread would be faster, but WinHTTP only allows that for a
		// handle no thread is waiting on, which is exactly what a synchronous read is not.
		auto StopReason = [&]() -> Status {
			if (Options.Cancelled && Options.Cancelled()) return Status::Aborted;
			if (Options.TotalBudgetMs > 0
				&& std::chrono::steady_clock::now() - Start >= std::chrono::milliseconds(Options.TotalBudgetMs)) {
				OutError = "the time limit ran out";
				return Status::TimedOut;
			}
			return Status::Ok;
		};

		WCHAR HostName[256] = L"", UrlPath[2048] = L"", ExtraInfo[2048] = L"";
		URL_COMPONENTS Components = {};
		Components.dwStructSize = sizeof(Components);
		Components.lpszHostName = HostName;
		Components.dwHostNameLength = ARRAYSIZE(HostName);
		Components.lpszUrlPath = UrlPath;
		Components.dwUrlPathLength = ARRAYSIZE(UrlPath);
		Components.lpszExtraInfo = ExtraInfo;
		Components.dwExtraInfoLength = ARRAYSIZE(ExtraInfo);
		if (!WinHttpCrackUrl(Url.c_str(), 0, 0, &Components)) { OutError = DescribeLastError("WinHttpCrackUrl"); return Status::Failed; }

		Handle Session;
		Session.Value = WinHttpOpen(L"WSE2Launcher", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
		if (!Session) { OutError = DescribeLastError("WinHttpOpen"); return Status::Failed; }

		// Older systems still default to TLS 1.0, which GitHub refuses.
		DWORD SecureProtocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
		WinHttpSetOption(Session, WINHTTP_OPTION_SECURE_PROTOCOLS, &SecureProtocols, sizeof(SecureProtocols));
		// These bound a single operation, not the transfer. A mirror under test gets a
		// short leash; the archive download keeps the old generous values, since a slow
		// mirror is still better than no update at all.
		const int AnswerTimeout = Options.OpTimeoutMs > 0 ? Options.OpTimeoutMs : 15000;
		const int ReadTimeout = Options.OpTimeoutMs > 0 ? Options.OpTimeoutMs : 30000;
		WinHttpSetTimeouts(Session, AnswerTimeout, AnswerTimeout, AnswerTimeout, ReadTimeout);

		Handle Connection;
		Connection.Value = WinHttpConnect(Session, HostName, Components.nPort, 0);
		if (!Connection) { OutError = DescribeLastError("WinHttpConnect"); return Status::Failed; }

		const std::wstring Target = std::wstring(UrlPath) + ExtraInfo;
		const DWORD RequestFlags = (Components.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
		Handle Request;
		Request.Value = WinHttpOpenRequest(Connection, L"GET", Target.c_str(), NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, RequestFlags);
		if (!Request) { OutError = DescribeLastError("WinHttpOpenRequest"); return Status::Failed; }

		WinHttpAddRequestHeaders(Request, L"Accept: application/vnd.github+json\r\n", (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
		if (Options.MaxBytes > 0) {
			// Bounded sample: the archive is tens of megabytes, the probe wants a taste.
			const std::wstring Range = L"Range: bytes=0-" + std::to_wstring(Options.MaxBytes - 1) + L"\r\n";
			WinHttpAddRequestHeaders(Request, Range.c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
		}

		if (const Status Stop = StopReason(); Stop != Status::Ok) return Stop;
		if (!WinHttpSendRequest(Request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) { OutError = DescribeLastError("WinHttpSendRequest"); return Status::Failed; }
		if (!WinHttpReceiveResponse(Request, NULL)) { OutError = DescribeLastError("WinHttpReceiveResponse"); return Status::Failed; }
		if (const Status Stop = StopReason(); Stop != Status::Ok) return Stop;

		DWORD StatusCode = 0, StatusCodeSize = sizeof(StatusCode);
		if (!WinHttpQueryHeaders(Request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &StatusCode, &StatusCodeSize, WINHTTP_NO_HEADER_INDEX)) { OutError = DescribeLastError("WinHttpQueryHeaders"); return Status::Failed; }
		if (OutHttpStatus) *OutHttpStatus = (int)StatusCode;
		if (StatusCode != 200 && StatusCode != 206) { OutError = "server answered HTTP " + std::to_string(StatusCode); return Status::Failed; }

		uint64_t TotalSize = 0;
		WCHAR ContentLength[32] = L"";
		DWORD ContentLengthSize = sizeof(ContentLength);
		if (WinHttpQueryHeaders(Request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, &ContentLength, &ContentLengthSize, WINHTTP_NO_HEADER_INDEX))
			TotalSize = _wcstoui64(ContentLength, nullptr, 10);

		std::vector<char> Buffer(64 * 1024);
		uint64_t Downloaded = 0;
		if (const Status Stop = StopReason(); Stop != Status::Ok) return Stop;
		if (Progress && !Progress(0, TotalSize)) return Status::Aborted;
		for (;;) {
			if (const Status Stop = StopReason(); Stop != Status::Ok) return Stop;
			DWORD BytesRead = 0;
			if (!WinHttpReadData(Request, Buffer.data(), (DWORD)Buffer.size(), &BytesRead)) { OutError = DescribeLastError("WinHttpReadData"); return Status::Failed; }
			if (BytesRead == 0) break;
			if (!Sink(Buffer.data(), BytesRead)) { OutError = "could not write the downloaded data"; return Status::Failed; }
			Downloaded += BytesRead;
			if (Options.MaxBytes > 0 && Downloaded >= Options.MaxBytes) break;
			if (Progress && !Progress(Downloaded, TotalSize)) return Status::Aborted;
		}
		if (Options.MaxBytes == 0 && TotalSize != 0 && Downloaded != TotalSize) { OutError = "connection closed before the whole file was received"; return Status::Failed; }

		return Status::Ok;
	}
}

bool Http::Get(const std::wstring& Url, const Options& Options, std::string& OutBody,
               std::string& OutError, int* OutHttpStatus)
{
	OutBody.clear();
	OutError.clear();
	auto Sink = [&OutBody](const char* Data, unsigned long Size) { OutBody.append(Data, Size); return true; };
	return Receive(Url, Options, Sink, nullptr, OutError, OutHttpStatus) == Status::Ok;
}

bool Http::DownloadToFile(const std::wstring& Url, const std::wstring& DestinationPath,
                          const Options& Options, const ProgressCallback& Progress,
                          const DataCallback& OnData, std::string& OutError)
{
	OutError.clear();
	std::ofstream File(DestinationPath, std::ios::binary | std::ios::trunc);
	if (!File.good()) { OutError = "could not create the temporary file"; return false; }

	auto Sink = [&File, &OnData](const char* Data, unsigned long Size) {
		File.write(Data, Size);
		if (!File.good()) return false;
		return !OnData || OnData(Data, Size);
	};
	bool Result = Receive(Url, Options, Sink, Progress, OutError, nullptr) == Status::Ok;

	// close() flushes the buffer, so a write that only fails at that point shows up here
	// and nowhere else. The digest covers what was handed to the stream, which is why a
	// failure at this late stage still counts.
	File.close();
	if (Result && !File) {
		Result = false;
		OutError = "could not write the temporary file";
	}
	if (!Result) DeleteFileW(DestinationPath.c_str());
	return Result;
}

bool Http::Probe(const std::wstring& Url, const Options& Options, ProbeResult& Out, std::string& OutError)
{
	Out = ProbeResult{};
	OutError.clear();
	uint64_t Bytes = 0;
	bool FirstByteSeen = false;
	auto FirstByte = std::chrono::steady_clock::now();

	// The rate is what matters here, so a host that stalls, or is still sending when the
	// time budget runs out, counts with what it delivered so far: a slow line must be ranked
	// as slow, not discarded. Only the caller's own cancel leaves a source unmeasured.
	const Status Result = Receive(Url, Options, [&](const char* Data, unsigned long Size) {
		if (!FirstByteSeen) { FirstByte = std::chrono::steady_clock::now(); FirstByteSeen = true; }
		for (unsigned long i = 0; i < Size && Out.HeadBytes < 4; i++) Out.Head[Out.HeadBytes++] = Data[i];
		Bytes += Size;
		return true;
	}, nullptr, OutError, nullptr);

	auto Now = std::chrono::steady_clock::now();
	double Seconds = FirstByteSeen ? std::chrono::duration<double>(Now - FirstByte).count() : 0.0;

	Out.Bytes = Bytes;
	Out.BytesPerSecond = (Seconds > 0.0) ? (double)Bytes / Seconds : 0.0;
	Out.Ok = FirstByteSeen && Bytes >= MinProbeBytes && Result != Status::Aborted;
	if (Out.Ok) OutError.clear();
	return Out.Ok;
}
