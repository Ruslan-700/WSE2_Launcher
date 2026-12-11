#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstddef>
#include <string>

// Release metadata and archive verification helpers. Kept free of SFML/TGUI so this
// file can be built and tested on its own.
namespace UpdateIntegrity
{
	// The shape the launcher can compare: "v" followed by four single digits separated
	// by dots, e.g. v1.1.5.8. VersionFromTag() concatenates the digits and the
	// WSE2VersionWithDots label assumes exactly four, so a tag that is merely "v + digits
	// and dots" but does not fit that model is still rejected.
	bool IsValidReleaseTag(const std::string& Tag);

	// Scans the "assets" array of a GitHub release response for an asset with this exact
	// name. Returns false when the JSON cannot be scanned, including when it only breaks
	// off after the asset was found: a truncated answer must not yield a digest to
	// install. OutFound reports whether the asset exists; OutDigest is the normalized
	// lowercase SHA-256 hex when the asset carries a well-formed "sha256:..." digest, and
	// empty otherwise.
	bool FindAssetDigest(const std::string& ReleaseJson, const std::string& AssetName,
	                     bool& OutFound, std::string& OutDigest);

	// Streaming SHA-256 for the download sink, so the archive is hashed while it is
	// written instead of being read a second time. Begin() must succeed before Update();
	// Finish() returns the lowercase hex digest.
	class Sha256
	{
	public:
		Sha256() = default;
		~Sha256();
		Sha256(const Sha256&) = delete;
		Sha256& operator=(const Sha256&) = delete;

		bool Begin(std::string& OutError);
		bool Update(const void* Data, size_t Size, std::string& OutError);
		bool Finish(std::string& OutHex, std::string& OutError);

	private:
		BCRYPT_ALG_HANDLE Algorithm = nullptr;
		BCRYPT_HASH_HANDLE Hash = nullptr;
	};
}
