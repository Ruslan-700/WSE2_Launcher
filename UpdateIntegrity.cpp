#include "UpdateIntegrity.h"
#include <cctype>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")

namespace
{
	void SkipWhitespace(const std::string& Json, size_t& Position)
	{
		while (Position < Json.size()) {
			const char Character = Json[Position];
			if (Character != ' ' && Character != '\t' && Character != '\r' && Character != '\n') break;
			Position++;
		}
	}

	// Reads one JSON string, including the common escape sequences. \uXXXX is accepted
	// but not decoded: asset names and digests are ASCII, so this is enough to keep the
	// scanner in sync without pulling in a Unicode table.
	bool ParseString(const std::string& Json, size_t& Position, std::string& Out)
	{
		SkipWhitespace(Json, Position);
		if (Position >= Json.size() || Json[Position] != '"') return false;
		Position++;
		Out.clear();
		while (Position < Json.size()) {
			const char Character = Json[Position++];
			if (Character == '"') return true;
			if (Character == '\\') {
				if (Position >= Json.size()) return false;
				const char Escape = Json[Position++];
				switch (Escape) {
				case '"': Out.push_back('"'); break;
				case '\\': Out.push_back('\\'); break;
				case '/': Out.push_back('/'); break;
				case 'b': Out.push_back('\b'); break;
				case 'f': Out.push_back('\f'); break;
				case 'n': Out.push_back('\n'); break;
				case 'r': Out.push_back('\r'); break;
				case 't': Out.push_back('\t'); break;
				case 'u':
					if (Position + 4 > Json.size()) return false;
					for (size_t i = 0; i < 4; i++)
						if (!std::isxdigit((unsigned char)Json[Position + i])) return false;
					Position += 4;
					Out.push_back('?');
					break;
				default:
					return false;
				}
			}
			else Out.push_back(Character);
		}
		return false;
	}

	// Walks the object that starts at Position, calling Visit(Key) with Position on that
	// member's value, and leaves Position after the closing brace. Visit has to consume
	// the value itself (ParseString, or SkipValue) but not the comma that follows it.
	template <typename Visit>
	bool ForEachMember(const std::string& Json, size_t& Position, Visit&& VisitMember)
	{
		if (Position >= Json.size() || Json[Position] != '{') return false;
		Position++;
		for (;;) {
			SkipWhitespace(Json, Position);
			if (Position >= Json.size()) return false;
			if (Json[Position] == '}') { Position++; return true; }
			std::string Key;
			if (!ParseString(Json, Position, Key)) return false;
			SkipWhitespace(Json, Position);
			if (Position >= Json.size() || Json[Position] != ':') return false;
			Position++;
			SkipWhitespace(Json, Position);
			if (!VisitMember(Key)) return false;
			SkipWhitespace(Json, Position);
			if (Position >= Json.size()) return false;
			if (Json[Position] == ',') { Position++; continue; }
			if (Json[Position] == '}') { Position++; return true; }
			return false;
		}
	}

	// The same for the array that starts at Position; Visit() sees Position on the
	// element.
	template <typename Visit>
	bool ForEachElement(const std::string& Json, size_t& Position, Visit&& VisitElement)
	{
		if (Position >= Json.size() || Json[Position] != '[') return false;
		Position++;
		for (;;) {
			SkipWhitespace(Json, Position);
			if (Position >= Json.size()) return false;
			if (Json[Position] == ']') { Position++; return true; }
			if (!VisitElement()) return false;
			SkipWhitespace(Json, Position);
			if (Position >= Json.size()) return false;
			if (Json[Position] == ',') { Position++; continue; }
			if (Json[Position] == ']') { Position++; return true; }
			return false;
		}
	}

	// Skips any JSON value. Only the structure matters here; values the launcher does
	// not read are allowed to be anything well-formed.
	bool SkipValue(const std::string& Json, size_t& Position)
	{
		SkipWhitespace(Json, Position);
		if (Position >= Json.size()) return false;
		const char Character = Json[Position];
		if (Character == '"') {
			std::string Ignored;
			return ParseString(Json, Position, Ignored);
		}
		if (Character == '{') {
			return ForEachMember(Json, Position, [&Json, &Position](const std::string&) {
				return SkipValue(Json, Position);
			});
		}
		if (Character == '[') {
			return ForEachElement(Json, Position, [&Json, &Position]() {
				return SkipValue(Json, Position);
			});
		}
		const size_t Start = Position;
		while (Position < Json.size()) {
			const char ValueCharacter = Json[Position];
			if (ValueCharacter == ',' || ValueCharacter == '}' || ValueCharacter == ']') break;
			if (ValueCharacter == ' ' || ValueCharacter == '\t' || ValueCharacter == '\r' || ValueCharacter == '\n') break;
			Position++;
		}
		return Position != Start;
	}

	// Reads one element of the release's "assets" array, keeping only the two fields the
	// launcher needs. Nested objects such as "uploader" are skipped.
	bool ParseAsset(const std::string& Json, size_t& Position, std::string& OutName, std::string& OutDigest)
	{
		return ForEachMember(Json, Position, [&](const std::string& Key) {
			if ((Key == "name" || Key == "digest") && Position < Json.size() && Json[Position] == '"') {
				return ParseString(Json, Position, Key == "name" ? OutName : OutDigest);
			}
			return SkipValue(Json, Position);
		});
	}

	// "sha256:<64 hex>" -> lowercase hex without the prefix. Anything else is treated as
	// no digest rather than as a usable one.
	bool NormalizeDigest(const std::string& Value, std::string& Out)
	{
		Out.clear();
		static const std::string Prefix = "sha256:";
		if (Value.size() != Prefix.size() + 64) return false;
		if (_strnicmp(Value.c_str(), Prefix.c_str(), Prefix.size()) != 0) return false;
		Out.reserve(64);
		for (size_t i = Prefix.size(); i < Value.size(); i++) {
			const char Character = (char)std::tolower((unsigned char)Value[i]);
			if (!std::isxdigit((unsigned char)Character)) { Out.clear(); return false; }
			Out.push_back(Character);
		}
		return true;
	}

	std::string NtStatusError(const char* Stage, NTSTATUS Status)
	{
		char Buffer[128] = "";
		sprintf_s(Buffer, "%s failed (NTSTATUS 0x%08lX)", Stage, (unsigned long)Status);
		return Buffer;
	}
}

bool UpdateIntegrity::IsValidReleaseTag(const std::string& Tag)
{
	// "v" plus four single digits separated by dots: exactly what VersionFromTag() turns
	// into the stored version, and short enough to be safe in a download URL.
	if (Tag.size() != 8 || Tag[0] != 'v') return false;
	for (size_t i = 1; i < Tag.size(); i += 2) {
		if (Tag[i] < '0' || Tag[i] > '9') return false;
	}
	for (size_t i = 2; i < Tag.size(); i += 2) {
		if (Tag[i] != '.') return false;
	}
	return true;
}

bool UpdateIntegrity::FindAssetDigest(const std::string& ReleaseJson, const std::string& AssetName,
                                      bool& OutFound, std::string& OutDigest)
{
	OutFound = false;
	OutDigest.clear();

	size_t Position = 0;
	SkipWhitespace(ReleaseJson, Position);
	const bool Scanned = ForEachMember(ReleaseJson, Position, [&](const std::string& Key) {
		if (Key != "assets") return SkipValue(ReleaseJson, Position);
		return ForEachElement(ReleaseJson, Position, [&] {
			// Once the asset is found the rest of the array is only skipped, but it is
			// still parsed: a truncated response must not yield a digest to install.
			if (OutFound || ReleaseJson[Position] != '{') return SkipValue(ReleaseJson, Position);
			std::string Name, Digest;
			if (!ParseAsset(ReleaseJson, Position, Name, Digest)) return false;
			if (Name != AssetName) return true;
			OutFound = true;
			if (Digest.empty()) return true;
			std::string Normalized;
			if (NormalizeDigest(Digest, Normalized)) OutDigest = Normalized;
			return true;
		});
	});
	// A digest read before the answer broke off is not one to install against.
	if (!Scanned) {
		OutFound = false;
		OutDigest.clear();
	}
	return Scanned;
}

UpdateIntegrity::Sha256::~Sha256()
{
	if (Hash) {
		BCryptDestroyHash(Hash);
		Hash = nullptr;
	}
	if (Algorithm) {
		BCryptCloseAlgorithmProvider(Algorithm, 0);
		Algorithm = nullptr;
	}
}

bool UpdateIntegrity::Sha256::Begin(std::string& OutError)
{
	if (Algorithm || Hash) {
		OutError = "the SHA-256 context is already initialized";
		return false;
	}
	NTSTATUS Status = BCryptOpenAlgorithmProvider(&Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
	if (!BCRYPT_SUCCESS(Status)) {
		Algorithm = nullptr;
		OutError = NtStatusError("BCryptOpenAlgorithmProvider", Status);
		return false;
	}
	Status = BCryptCreateHash(Algorithm, &Hash, nullptr, 0, nullptr, 0, 0);
	if (!BCRYPT_SUCCESS(Status)) {
		Hash = nullptr;
		BCryptCloseAlgorithmProvider(Algorithm, 0);
		Algorithm = nullptr;
		OutError = NtStatusError("BCryptCreateHash", Status);
		return false;
	}
	return true;
}

bool UpdateIntegrity::Sha256::Update(const void* Data, size_t Size, std::string& OutError)
{
	if (!Hash) {
		OutError = "the SHA-256 context is not ready";
		return false;
	}
	const unsigned char* Bytes = static_cast<const unsigned char*>(Data);
	while (Size > 0) {
		const ULONG Chunk = Size > 0x40000000u ? 0x40000000u : (ULONG)Size;
		const NTSTATUS Status = BCryptHashData(Hash, const_cast<unsigned char*>(Bytes), Chunk, 0);
		if (!BCRYPT_SUCCESS(Status)) {
			OutError = NtStatusError("BCryptHashData", Status);
			return false;
		}
		Bytes += Chunk;
		Size -= Chunk;
	}
	return true;
}

bool UpdateIntegrity::Sha256::Finish(std::string& OutHex, std::string& OutError)
{
	OutHex.clear();
	if (!Hash) {
		OutError = "the SHA-256 context is not ready";
		return false;
	}
	unsigned char Digest[32] = {};
	const NTSTATUS Status = BCryptFinishHash(Hash, Digest, sizeof(Digest), 0);
	if (!BCRYPT_SUCCESS(Status)) {
		OutError = NtStatusError("BCryptFinishHash", Status);
		return false;
	}
	static const char HexDigits[] = "0123456789abcdef";
	OutHex.reserve(64);
	for (unsigned char Byte : Digest) {
		OutHex.push_back(HexDigits[Byte >> 4]);
		OutHex.push_back(HexDigits[Byte & 0x0F]);
	}
	return true;
}
