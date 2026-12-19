#pragma once

enum class FileType
{
	kExr,
	kFloat32,
	kImage,
	kUint16Raw,
};

// Per-call options for Texture loading, encoding, and debug output. Callers pass `{}` for no flags
// or e.g. `TextureOptions::kVerifyNoAlpha` to opt in.
enum class TextureOptions : uint8_t
{
	kVerifyNoAlpha = 0x02, // Encode/Export/Save BC7: assert the encoder didn't produce an alpha mode
	kGrayscale     = 0x08, // SaveJpegSidecar: replicate R into G/B (single-channel data)
	kAutoNormalize = 0x10, // SaveJpegSidecar: rescale R from observed [min,max] to byte [0,255]
};
using TextureOptions_t = common::Flags<TextureOptions>;

// Sentinel placed at byte 0 of every Texture::Save'd intermediate file. Reads as "BC7E DA7A"
// in a hex dump. A file lacking this magic is legacy-format and must be migrated through
// MigrateLegacyIntermediates() before any reader touches it.
inline constexpr int64_t kiTextureIntermediateMagic = 0x00000000BC7EDA7A;

// Maps a texture-intermediate VkFormat to its filename suffix -- the extension carried by the emitted
// intermediate and re-matched by ExportTexture's raw-passthrough routing. Single source for every
// producer (scene texture paths, island texture constants, the IBL writers), the consumer routing,
// and the inverse migration map, so the suffix can't drift between the site that builds a chunk's
// texture-CRC path and the site that emits the file (drift silently dangles the CRC against a missing
// intermediate). constexpr so callers can static_assert the embedded-suffix island filename constants.
constexpr const char* TextureIntermediateSuffix(VkFormat vkFormat)
{
	switch (vkFormat)
	{
		case VK_FORMAT_BC4_UNORM_BLOCK:
			return ".BC4_UNORM_BLOCK";
		case VK_FORMAT_BC5_UNORM_BLOCK:
			return ".BC5_UNORM_BLOCK";
		case VK_FORMAT_BC7_UNORM_BLOCK:
			return ".BC7_UNORM_BLOCK";
		case VK_FORMAT_R16_UNORM:
			return ".R16_UNORM";
		case VK_FORMAT_R16G16B16A16_SFLOAT:
			return ".R16G16B16A16_SFLOAT";
		default:
			ASSERT(false);
			std::unreachable();
	}
}

// zlib-DEFLATE a byte buffer at Z_BEST_COMPRESSION; returns a size-trimmed vector. Shared by the
// texture-intermediate writers (Texture::Save / MigrateLegacyIntermediates) so the compression level
// and Z_OK handling can't drift between them. The on-disk texture intermediates stay zlib; the .pack
// texture chunks themselves are LZ4 (see Lz4Compress) and transcoded from zlib in ExportTexture's
// raw-passthrough path.
std::vector<std::byte> ZlibCompress(std::span<const std::byte> source);

// Inflates the zlib payload of the texture intermediate at `rPath`. Throws std::runtime_error when zlib
// rejects the payload or it does not inflate to exactly `iUncompressedSize` bytes. Uses uncompress_z
// because uLong, the length type of uncompress, is 32-bit on Windows.
std::vector<std::byte> ZlibDecompress(std::span<const std::byte> source, int64_t iUncompressedSize, const std::filesystem::path& rPath);

// LZ4HC-compresses a byte buffer at LZ4HC_CLEVEL_MAX and returns a size-trimmed vector.
// .pack texture chunks use this format; runtime FileManager LZ4-decompresses them.
std::vector<std::byte> Lz4Compress(std::span<const std::byte> source);

// Loads gli containers by reading through a filesystem path and passing the bytes to gli's memory overload.
gli::texture LoadGliFromPath(const std::filesystem::path& rPath);

// Publishes an intermediate at `rPath`: opens a private, untagged sibling stage, lets `rWriteBody` emit the
// whole file into that stream, verifies the writes, flush, and close, then replaces the final with
// MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH); any throw removes this call's own stage.
// The untagged stage name keeps texture routing off a partial file, and a failed write leaves the previous
// complete final in place. The callback owns the byte layout, so the magic-prefixed Texture::Save files and
// the magic-less half-float IBL cubemap intermediates share one placement envelope without either buffering
// its header and payload into a single contiguous range.
void WriteStagedIntermediate(const std::filesystem::path& rPath, const std::function<void(std::ostream&)>& rWriteBody);

// Parsed header of a Texture::Save'd texture intermediate plus the offset where its payload begins.
// Texture::Save writes [magic][width][height][mipCount][payload]; legacy files omit the magic (a
// 3-qword header). bHadMagic distinguishes the two; the payload occupies [iPayloadOffset, buffer end).
struct TextureIntermediateHeader
{
	int64_t iWidth = 0;
	int64_t iHeight = 0;
	int64_t iMipCount = 0;
	int64_t iPayloadOffset = 0;
	bool bHadMagic = false;
};

// Parse the magic-vs-legacy header from the front of a texture-intermediate byte buffer and locate
// the payload. PARSE/locate only -- imposes no validation policy, so each reader validates on its own
// terms and fails its own way (ExportTexture bounds the header and declared extents and throws an export
// error, while MigrateLegacyIntermediates branches on bHadMagic to skip already-migrated files then
// plausibility-checks the legacy header and skips a bad one). For a magic-prefixed buffer `iDataSize` must cover
// >= 4 qwords; legacy needs >= 3 (callers that can't guarantee that gate the call with their own size
// check). Out-of-range qwords read as 0 rather than overrunning the buffer.
TextureIntermediateHeader ReadTextureIntermediateHeader(std::span<const std::byte> data);

// Throws std::runtime_error when dimensions or mip count fail common::TextureHeader::AreDimensionsValid.
void ValidateTextureIntermediateDimensions(const std::filesystem::path& rPath, int64_t iWidth, int64_t iHeight, int64_t iMipCount);

// Decodes one BC4/BC5/BC7 mip level of iWidth x iHeight, the level puiEncoded starts at, into RGBA8.
std::vector<uint8_t> DecodeBcnToRgba8(const std::byte* puiEncoded, int64_t iWidth, int64_t iHeight, VkFormat vkFormat);

// True when the filename carries the `[C]` cubemap tag — the convention marking a .ktx or
// face-image-directory cubemap input. Shared by ExportTexture routing and the IBL pre-pass
// (ExportCubemapIbl) so the tag test stays scoped to filename() at every site.
inline bool HasCubemapTag(const std::filesystem::path& rPath)
{
	return rPath.filename().native().contains(L"[C]");
}

class Texture
{
public:

	// Callers must hold this mutex around any Texture construction + MakeMipmaps + Save/Export
	// chain that uses BC encoding. Encoding dispatches across the shared bounded worker pool; the mutex
	// bounds memory and keeps that non-reentrant pool to one active encode at a time.
	inline static std::mutex sEncodeMutex;

	static void StaticInitialize();

	Texture() = delete;
	Texture(const std::filesystem::path& rPath, FileType eFileType, int64_t iWidth = 0, int64_t iHeight = 0);
	Texture(const std::byte* puiPixels, int64_t iWidth, int64_t iHeight, int64_t iStride);

	void MakeMipmaps(VkFormat vkFormat, int64_t iMaxLevel, int64_t iPreviousLevel, int64_t iPreviousWidth, int64_t iPreviousHeight);

	void MakeMipmaps(VkFormat vkFormat, int64_t iMaxLevel = 32)
	{
		ASSERT(std::ssize(mData) == 1);
		MakeMipmaps(vkFormat, iMaxLevel, 0, miWidth, miHeight);
	}

	void Downsize(int64_t iLevels);

	// Reduce mData[0] to the sub-rect [iX, iX+iWidth) × [iY, iY+iHeight) and update miWidth/miHeight.
	// Single-mip only (must be called before MakeMipmaps). Used by PublishedIslandBake to crop full-res
	// Color.png / Normals.exr in-memory to the bake-time auto-crop bbox before BC encoding, since
	// no PNG / EXR writer is wired up in Texture.cpp (load-only paths).
	void Crop(int64_t iX, int64_t iY, int64_t iWidth, int64_t iHeight);

	// Return a standalone single-mip Texture copied from [iX, iX+iWidth) × [iY, iY+iHeight) of mData[0].
	// Single-mip only (must be called before MakeMipmaps).
	Texture Slice(int64_t iX, int64_t iY, int64_t iWidth, int64_t iHeight) const;

	// Replace every mip-0 pixel whose corresponding heightmap sample is < fThresholdMeters with
	// pfFlatValue. Heightmap is at miWidth/iHeightmapDivisor × miHeight/iHeightmapDivisor, so each
	// sample governs an iHeightmapDivisor² pixel block. Single-mip only — call before MakeMipmaps so
	// mips inherit flattened regions, giving BC codecs and zlib constant runs underwater.
	void MaskByHeightmap(const std::vector<float>& rHeightmap, int64_t iHeightmapWidth, int64_t iHeightmapHeight, int64_t iHeightmapDivisor, float fThresholdMeters, const float pfFlatValue[4]);

	static void ToBc4(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight);
	static void ToBc5(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight);
	static void ToBc7(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight, TextureOptions_t options);
	static void ToR8G8B8A8(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight);
	static void ToR16(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight);
	static void ToR32Sfloat(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight);

	void Export(std::vector<std::byte>& rData, VkFormat vkFormat, TextureOptions_t options);

	std::vector<std::byte> Export(VkFormat vkFormat, TextureOptions_t options)
	{
		std::vector<std::byte> data;
		Export(data, vkFormat, options);
		return data;
	}

	std::vector<std::byte> Save(const std::filesystem::path& rPath, VkFormat vkFormat, TextureOptions_t options);

	// Debug visualizer: writes mData[0] to `rPath` as a JPEG so the bake input can be eyeballed
	// alongside the BC-compressed output. `kGrayscale` replicates R to G/B (set for single-channel
	// data like AO/elevation where G/B are zero); otherwise the RGB channels are used as-is.
	// `kAutoNormalize` rescales the R channel from its actual [min, max] range to byte [0, 255]
	// — required for elevation (raw internal = meters × 255 would saturate at 1 m). Color/normals/AO
	// already live in [0, 255], so leave it off for those.
	void SaveJpegSidecar(const std::filesystem::path& rPath, int64_t iQuality, TextureOptions_t options);

	int64_t miWidth = 0;
	int64_t miHeight = 0;

	std::vector<std::vector<float>> mData;

private:

	Texture(int64_t iWidth, int64_t iHeight, std::vector<float>&& rPixels);

	static void EncodeBlocks(std::byte* puiOutput, const std::vector<float>& rInput, int64_t iWidth, int64_t iHeight, VkFormat vkFormat, TextureOptions_t options);

	// The file-loading constructor dispatches to one loader per FileType; each fills mData and (for the
	// image / EXR paths that don't receive dimensions) miWidth / miHeight. kFloat32 / kUint16Raw require
	// caller-supplied miWidth / miHeight.
	void LoadImage(const std::filesystem::path& rPath);
	void LoadFloat32(const std::filesystem::path& rPath);
	void LoadUint16Raw(const std::filesystem::path& rPath);
	void LoadExr(const std::filesystem::path& rPath);
};
