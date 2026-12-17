#include "ExportTexture.h"

#include "Texture/Texture.h"
#include "FileManager.h"

std::optional<common::ChunkFlags_t> ExportTexture::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	static constexpr std::string_view kpExtensions[] = {".png", ".tga", ".jpg", ".ktx", TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK), TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK), TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK), TextureIntermediateSuffix(VK_FORMAT_R16_UNORM), TextureIntermediateSuffix(VK_FORMAT_R16G16B16A16_SFLOAT)};
	std::string extension = rDirectoryEntry.path().extension().string();
	bool bHasSupportedExtension = std::ranges::contains(kpExtensions, extension);
	if (HasCubemapTag(rDirectoryEntry.path()))
	{
		return (rDirectoryEntry.is_directory() || bHasSupportedExtension) ? std::optional<common::ChunkFlags_t>(common::ChunkFlags_t({common::ChunkFlags::kTexture, common::ChunkFlags::kCubemap})) : std::nullopt;
	}

	return bHasSupportedExtension ? std::optional<common::ChunkFlags_t>(common::ChunkFlags::kTexture) : std::nullopt;
}

static int64_t ComputeUncompressedTextureSize(VkFormat vkFormat, int64_t iWidth, int64_t iHeight, int64_t iMipLevels)
{
	return common::ComputeImageByteSize(vkFormat, iWidth, iHeight, iMipLevels, 1, 1);
}

static std::optional<std::pair<int64_t, int64_t>> ParseArrayTag(std::wstring_view filename, const std::filesystem::path& rInputPath)
{
	size_t uiStart = filename.find(L"[A");
	if (uiStart == std::wstring_view::npos)
	{
		return std::nullopt;
	}
	if (filename.find(L"[A", uiStart + 2) != std::wstring_view::npos)
	{
		throw std::runtime_error(std::format("Array texture \"{}\" declares multiple [A<cols>x<rows>] tags.", rInputPath));
	}

	size_t uiEnd = filename.find(L']', uiStart + 2);
	if (uiEnd == std::wstring_view::npos)
	{
		throw std::runtime_error(std::format("Array texture \"{}\" has an unterminated [A<cols>x<rows>] tag.", rInputPath));
	}

	std::wstring_view body = filename.substr(uiStart + 2, uiEnd - (uiStart + 2));
	size_t uiSeparator = body.find(L'x');
	if (uiSeparator == std::wstring_view::npos)
	{
		throw std::runtime_error(std::format("Array texture \"{}\" has an invalid [A<cols>x<rows>] tag.", rInputPath));
	}

	static constexpr int64_t kiMaxGridDimension = 16'384;
	auto ParseGridDimension = [&](std::wstring_view text) -> int64_t
	{
		if (text.empty())
		{
			throw std::runtime_error(std::format("Array texture \"{}\" has an empty dimension in [A<cols>x<rows>].", rInputPath));
		}

		int64_t iValue = 0;
		for (wchar_t cDigit : text)
		{
			if (cDigit < L'0' || cDigit > L'9')
			{
				throw std::runtime_error(std::format("Array texture \"{}\" has a non-numeric dimension in [A<cols>x<rows>].", rInputPath));
			}
			iValue = iValue * 10 + (cDigit - L'0');
			if (iValue > kiMaxGridDimension)
			{
				throw std::runtime_error(std::format("Array texture \"{}\" exceeds the maximum {} grid dimension in [A<cols>x<rows>].", rInputPath, kiMaxGridDimension));
			}
		}
		return iValue;
	};

	int64_t iColumns = ParseGridDimension(body.substr(0, uiSeparator));
	int64_t iRows = ParseGridDimension(body.substr(uiSeparator + 1));
	if (iColumns <= 0 || iRows <= 0 || iColumns * iRows <= 1)
	{
		throw std::runtime_error(std::format("Array texture \"{}\" declares invalid {}x{} grid dimensions (expected positive dimensions with at least 2 layers).", rInputPath, iColumns, iRows));
	}

	return std::pair<int64_t, int64_t>(iColumns, iRows);
}

void ExportTexture::Export()
{
	std::string inputExtension = mInputPath.extension().string();
	bool bCompressedPassthrough = inputExtension == TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK)
	 || inputExtension == TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK)
	 || inputExtension == TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK);
	if (gpFileManager->mbForbidExpensiveExport && !bCompressedPassthrough)
	{
		throw std::runtime_error("Texture export blocked by BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1");
	}

	// Format tokens live in either the file extension (explicit raw-intermediate formats) or the
	// filename (the [BC4]/[BC5]/[BC7] encode tags). Matching against extension()/filename() — not
	// the full path — keeps a parent directory whose name happens to contain a token (e.g. a folder
	// named "Foo.ktx") from misrouting every file beneath it.
	std::wstring extension = mInputPath.extension().native();
	std::wstring filename = mInputPath.filename().native();

	// Narrow copy of the extension for matching the canonical texture-intermediate suffixes
	// (TextureIntermediateSuffix returns narrow const char*) so this consumer can't drift from the
	// producers; the [BC4]/[BC5]/[BC7] encode-tag checks and the .ktx test below stay on the wide
	// strings. The suffixes are ASCII, so the narrow comparison is exact.
	std::string narrowExtension = mInputPath.extension().string();

	// bRawTexture covers only the explicit-extension formats (the already-encoded intermediates that
	// pass straight through). A [BC4]-tagged source resolves the BC4 format below but must still take
	// the encode path, so it is deliberately excluded here.
	bool bRawTexture = narrowExtension == TextureIntermediateSuffix(VK_FORMAT_R16_UNORM) || narrowExtension == TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK) || narrowExtension == TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK) || narrowExtension == TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK) || narrowExtension == TextureIntermediateSuffix(VK_FORMAT_R16G16B16A16_SFLOAT);

	VkFormat vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
	if (narrowExtension == TextureIntermediateSuffix(VK_FORMAT_R16_UNORM))
	{
		vkFormat = VK_FORMAT_R16_UNORM;
	}
	else if (narrowExtension == TextureIntermediateSuffix(VK_FORMAT_BC4_UNORM_BLOCK) || filename.contains(L"[BC4]"))
	{
		vkFormat = VK_FORMAT_BC4_UNORM_BLOCK;
	}
	else if (narrowExtension == TextureIntermediateSuffix(VK_FORMAT_BC5_UNORM_BLOCK) || filename.contains(L"[BC5]"))
	{
		vkFormat = VK_FORMAT_BC5_UNORM_BLOCK;
	}
	else if (narrowExtension == TextureIntermediateSuffix(VK_FORMAT_R16G16B16A16_SFLOAT))
	{
		vkFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
	}
	else if (mChunkFlags & common::ChunkFlags::kCubemap || narrowExtension == TextureIntermediateSuffix(VK_FORMAT_BC7_UNORM_BLOCK) || filename.contains(L"[BC7]"))
	{
		vkFormat = VK_FORMAT_BC7_UNORM_BLOCK;
	}

	std::optional<std::pair<int64_t, int64_t>> optionalArrayGrid = ParseArrayTag(filename, mInputPath);
	if (optionalArrayGrid.has_value())
	{
		if (extension == L".ktx" || bRawTexture || (mChunkFlags & common::ChunkFlags::kCubemap))
		{
			throw std::runtime_error(std::format("Texture \"{}\" combines [A<cols>x<rows>] with an incompatible .ktx, raw-intermediate, or [C] cubemap input.", mInputPath));
		}
		ProcessArrayTexture(vkFormat, optionalArrayGrid->first, optionalArrayGrid->second);
		return;
	}

	// Dispatch order is load-bearing: .ktx and raw passthrough win over the cubemap flag, so a
	// [C]-tagged raw intermediate (e.g. the IBL .R16G16B16A16_SFLOAT outputs) stays on the raw path.
	if (extension == L".ktx")
	{
		ProcessKtxCubemap();
	}
	else if (bRawTexture)
	{
		ProcessRawTexture(vkFormat);
	}
	else if (mChunkFlags & common::ChunkFlags::kCubemap)
	{
		ProcessLiveCubemap(vkFormat);
	}
	else
	{
		ProcessRegularTexture(vkFormat);
	}
}

void ExportTexture::ProcessKtxCubemap()
{
	gli::texture texture = LoadGliFromPath(mInputPath);
	ASSERT(!texture.empty() && texture.target() == gli::TARGET_CUBE);
	ASSERT(mChunkFlags & common::ChunkFlags::kCubemap);

	gli::texture_cube textureCube(texture);
	ASSERT(textureCube.format() == gli::FORMAT_RGBA16_SFLOAT_PACK16);

	int64_t iUncompressedSize = static_cast<int64_t>(textureCube.size());
	std::vector<std::byte> compressed = Lz4Compress(std::span<const std::byte>(static_cast<const std::byte*>(textureCube.data()), static_cast<size_t>(iUncompressedSize)));

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = iUncompressedSize;
	pHeader->textureHeader.iTextureWidth = textureCube[0].extent().x;
	pHeader->textureHeader.iTextureHeight = textureCube[0].extent().y;
	pHeader->textureHeader.iMipLevels = textureCube.levels();
	pHeader->textureHeader.vkFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
	pHeader->textureHeader.uiArrayLayers = 6;
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}

void ExportTexture::ProcessRawTexture(VkFormat vkFormat)
{
	std::vector<std::byte> fileBytes = common::ReadEntireFile(mInputPath);
	int64_t iFileSize = std::ssize(fileBytes);
	TextureIntermediateHeader header = ReadTextureIntermediateHeader(fileBytes);
	int64_t iWidth = header.iWidth;
	int64_t iHeight = header.iHeight;
	int64_t iMipMaps = header.iMipCount;

	// Trust boundary: the intermediate is an opaque file and the shared parser locates the payload
	// without judging it, so bound the header and the declared extents here — before the payload
	// iterators below, ComputeImageByteSize's per-mip loop, and the inflate buffer allocation.
	if (iFileSize <= header.iPayloadOffset)
	{
		throw std::runtime_error(std::format("Texture intermediate \"{}\" is {} bytes; expected more than its {}-byte header.", mInputPath, iFileSize, header.iPayloadOffset));
	}

	// 16384 / 15 match TextureUploadManager::ValidateTextureDimensions' fixed pack ceilings. Runtime also
	// validates the actual mip chain and selected device capabilities; these bounds keep every zlib-path mip
	// chain inside uLongf.
	if (iWidth <= 0 || iHeight <= 0 || iMipMaps <= 0 || iWidth > 16'384 || iHeight > 16'384 || iMipMaps > 15)
	{
		throw std::runtime_error(std::format("Texture intermediate \"{}\" declares invalid dimensions {}x{} with {} mips.", mInputPath, iWidth, iHeight, iMipMaps));
	}

	std::vector<std::byte> data(fileBytes.begin() + header.iPayloadOffset, fileBytes.end());

	// Texture .pack chunks are LZ4-compressed (the runtime FileManager LZ4-decompresses them). Neither
	// raw-passthrough intermediate is LZ4 on disk, so both transcode into an LZ4 chunk here:
	//   * BCn / R16 intermediates from Texture::Save are zlib streams on disk —
	//     zlib-inflate to raw bytes, then LZ4-compress. Uncompressed size is the 2D
	//     mip-chain byte count derived from the intermediate dims.
	//   * .R16G16B16A16_SFLOAT cubemap intermediates from Generate{Irradiance,PreFiltered}Cubemaps are
	//     raw half-float pixels with 6 cube faces packed in — LZ4-compress directly, using the on-disk
	//     payload size (already 6 faces) instead of the 2D-only ComputeUncompressedTextureSize math.
	bool bRawHalfFloat = vkFormat == VK_FORMAT_R16G16B16A16_SFLOAT;
	int64_t iUncompressedSize = bRawHalfFloat
		? std::ssize(data)
		: ComputeUncompressedTextureSize(vkFormat, iWidth, iHeight, iMipMaps);

	// Lz4Compress narrows the source size to int, so bound the derived size here: the inflate buffer
	// and the LZ4 call never see a size outside LZ4's input domain.
	if (iUncompressedSize > LZ4_MAX_INPUT_SIZE)
	{
		throw std::runtime_error(std::format("Texture intermediate \"{}\" derives a {}-byte payload; LZ4 accepts at most {} bytes.", mInputPath, iUncompressedSize, LZ4_MAX_INPUT_SIZE));
	}

	if (bRawHalfFloat)
	{
		// Half-float intermediates are only ExportCubemapIbl's raw six-face output, so the payload must be
		// exactly the declared six-face mip chain.
		int64_t iExpectedSize = common::ComputeImageByteSize(vkFormat, iWidth, iHeight, iMipMaps, 6, 1);
		if (iUncompressedSize != iExpectedSize)
		{
			throw std::runtime_error(std::format("Texture intermediate \"{}\" payload is {} bytes; expected {} bytes for {}x{} with {} mips across 6 faces.", mInputPath, iUncompressedSize, iExpectedSize, iWidth, iHeight, iMipMaps));
		}
	}

	std::vector<std::byte> inflated;
	if (!bRawHalfFloat)
	{
		// zlib intermediate payload is opaque input; inflate into a fixed-size buffer and assert an exact
		// fill (DataPacker has no soft-fail path — a mismatch is a producer bug, not corrupt shipped data).
		inflated.resize(static_cast<size_t>(iUncompressedSize));
		uLongf uiInflatedSize = static_cast<uLongf>(iUncompressedSize);
		int64_t iZlibResult = uncompress(reinterpret_cast<Bytef*>(inflated.data()), &uiInflatedSize, reinterpret_cast<const Bytef*>(data.data()), static_cast<uLong>(std::ssize(data)));
		ASSERT(iZlibResult == Z_OK && static_cast<int64_t>(uiInflatedSize) == iUncompressedSize);
	}
	const std::vector<std::byte>& rRawBytes = bRawHalfFloat ? data : inflated;

	std::vector<std::byte> compressed = Lz4Compress(rRawBytes);

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = iUncompressedSize;
	pHeader->textureHeader.iTextureWidth = iWidth;
	pHeader->textureHeader.iTextureHeight = iHeight;
	pHeader->textureHeader.iMipLevels = iMipMaps;
	pHeader->textureHeader.vkFormat = vkFormat;
	pHeader->textureHeader.uiArrayLayers = bRawHalfFloat ? 6ui32 : 1ui32;

	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}

void ExportTexture::ProcessLiveCubemap(VkFormat vkFormat)
{
	int64_t iWidth = 0;
	int64_t iHeight = 0;
	std::vector<std::byte> data;

	static constexpr const char* kpcPngFaceNames[6] = {"px.png", "nx.png", "py.png", "ny.png", "pz.png", "nz.png"};
	static constexpr const char* kpcJpgFaceNames[6] = {"posx.jpg", "negx.jpg", "posy.jpg", "negy.jpg", "posz.jpg", "negz.jpg"};
	const char* const* pFaceNames = std::filesystem::exists(mInputPath / kpcPngFaceNames[0]) ? kpcPngFaceNames : kpcJpgFaceNames;
	{
		std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
		for (int64_t i = 0; i < 6; ++i)
		{
			std::filesystem::path facePath = mInputPath / pFaceNames[i];
			gpFileManager->mpInputFingerprintCache->RequirePinned(facePath);
			Texture texture(facePath, FileType::kImage);
			if (i == 0)
			{
				iWidth = texture.miWidth;
				iHeight = texture.miHeight;
				if (iWidth != iHeight)
				{
					throw std::runtime_error(std::format("Live cubemap \"{}\" face \"{}\" has dimensions {}x{}; required a square face.", mInputPath, pFaceNames[i], iWidth, iHeight));
				}
			}
			else if (texture.miWidth != iWidth || texture.miHeight != iHeight)
			{
				throw std::runtime_error(std::format("Live cubemap \"{}\" face \"{}\" has dimensions {}x{}; required {}x{} to match face \"{}\".", mInputPath, pFaceNames[i], texture.miWidth, texture.miHeight, iWidth, iHeight, pFaceNames[0]));
			}
			texture.Export(data, vkFormat, TextureOptions::kVerifyNoAlpha);
		}
	}

	int64_t iUncompressedSize = std::ssize(data);
	std::vector<std::byte> compressed = Lz4Compress(std::span<const std::byte>(data.data(), static_cast<size_t>(iUncompressedSize)));

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = iUncompressedSize;
	pHeader->textureHeader.iTextureWidth = iWidth;
	pHeader->textureHeader.iTextureHeight = iHeight;
	pHeader->textureHeader.iMipLevels = 1;
	pHeader->textureHeader.vkFormat = vkFormat;
	pHeader->textureHeader.uiArrayLayers = 6;
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}

void ExportTexture::ProcessArrayTexture(VkFormat vkFormat, int64_t iColumns, int64_t iRows)
{
	int64_t iLayerCount = iColumns * iRows;
	int64_t iCellWidth = 0;
	int64_t iCellHeight = 0;
	int64_t iMipLevels = 0;
	std::vector<std::byte> data;
	{
		std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
		Texture sheet(mInputPath, FileType::kImage);
		if (sheet.miWidth % iColumns != 0 || sheet.miHeight % iRows != 0)
		{
			throw std::runtime_error(std::format("Array texture \"{}\" dimensions {}x{} are not evenly divisible by {}x{} grid.", mInputPath, sheet.miWidth, sheet.miHeight, iColumns, iRows));
		}

		iCellWidth = sheet.miWidth / iColumns;
		iCellHeight = sheet.miHeight / iRows;
		// Each layer slices and generates its own mip chain in isolation so adjacent cells never bleed across mips;
		// layers append contiguously in row-major, layer-major/mip-minor order matching TextureUploadManager::RecordStagingCopies.
		for (int64_t iRow = 0; iRow < iRows; ++iRow)
		{
			for (int64_t iColumn = 0; iColumn < iColumns; ++iColumn)
			{
				Texture cell = sheet.Slice(iColumn * iCellWidth, iRow * iCellHeight, iCellWidth, iCellHeight);
				cell.MakeMipmaps(vkFormat);
				if (iRow == 0 && iColumn == 0)
				{
					iMipLevels = std::ssize(cell.mData);
					data.reserve(static_cast<size_t>(common::ComputeImageByteSize(vkFormat, iCellWidth, iCellHeight, iMipLevels, iLayerCount, 1)));
				}
				cell.Export(data, vkFormat, {});
			}
		}
	}

	int64_t iUncompressedSize = std::ssize(data);
	std::vector<std::byte> compressed = Lz4Compress(data);

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = iUncompressedSize;
	pHeader->textureHeader.iTextureWidth = iCellWidth;
	pHeader->textureHeader.iTextureHeight = iCellHeight;
	pHeader->textureHeader.iMipLevels = iMipLevels;
	pHeader->textureHeader.vkFormat = vkFormat;
	pHeader->textureHeader.uiArrayLayers = static_cast<uint32_t>(iLayerCount);
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}

void ExportTexture::ProcessRegularTexture(VkFormat vkFormat)
{
	std::lock_guard<std::mutex> lock(Texture::sEncodeMutex);
	Texture texture(mInputPath, FileType::kImage);
	texture.MakeMipmaps(vkFormat);

	std::vector<std::byte> data = texture.Export(vkFormat, {});

	int64_t iUncompressedSize = std::ssize(data);
	std::vector<std::byte> compressed = Lz4Compress(std::span<const std::byte>(data.data(), static_cast<size_t>(iUncompressedSize)));

	auto [pHeader, dataSpan] = AllocateHeaderAndData(std::ssize(compressed));
	pHeader->iUncompressedSize = iUncompressedSize;
	pHeader->textureHeader.iTextureWidth = texture.miWidth;
	pHeader->textureHeader.iTextureHeight = texture.miHeight;
	pHeader->textureHeader.iMipLevels = std::ssize(texture.mData);
	pHeader->textureHeader.vkFormat = vkFormat;
	pHeader->textureHeader.uiArrayLayers = 1;
	std::memcpy(dataSpan.data(), compressed.data(), static_cast<size_t>(std::ssize(compressed)));
}
