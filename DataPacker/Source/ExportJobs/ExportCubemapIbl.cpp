#include "ExportCubemapIbl.h"

#include "Texture/Texture.h"
#include "DiagnosticReporter.h"
#include "FileManager.h"


constexpr int64_t kiCubemapIblFingerprintVersion = 1;

constexpr const char* kpcPngFaceNames[6] =
{
	"px.png",
	"nx.png",
	"py.png",
	"ny.png",
	"pz.png",
	"nz.png",
};

constexpr const char* kpcJpgFaceNames[6] =
{
	"posx.jpg",
	"negx.jpg",
	"posy.jpg",
	"negy.jpg",
	"posz.jpg",
	"negz.jpg",
};

struct CubemapSource
{
	std::filesystem::path path;
	int64_t iInputRoot = 0;
	const char* const* ppFaceNames = nullptr; // nullptr for .ktx; resolved to 6 face filenames for a directory source
	bool bIsDirectory = false;
};

static std::filesystem::path GetFingerprintMetadataPath(const std::filesystem::path& rOutputPath, int64_t iInputRoot)
{
	std::filesystem::path metadataPath = gpFileManager->mCacheDirectory / "CubemapIbl" / std::to_string(iInputRoot);
	metadataPath /= std::filesystem::relative(rOutputPath, gpFileManager->mpInputDirectories[iInputRoot]);
	metadataPath += ".meta";
	std::filesystem::create_directories(metadataPath.parent_path());
	return metadataPath;
}

static std::filesystem::path GetDirtyMarkerPath(const std::filesystem::path& rMetadataPath)
{
	std::filesystem::path dirtyMarkerPath = rMetadataPath;
	dirtyMarkerPath += ".dirty";
	return dirtyMarkerPath;
}

using ExpectedIblOutputs = std::unordered_set<std::string>;

// Expected outputs and swept outputs are both built from the same input roots, so a lowered normalized
// generic string is a sufficient identity for membership.
static std::string GetExpectedOutputKey(const std::filesystem::path& rOutputPath)
{
	return common::ToLower(rOutputPath.lexically_normal().generic_string());
}

static std::filesystem::path GetCubemapOutputPath(const CubemapSource& rSource, std::string_view outputStem)
{
	std::filesystem::path outputPath = rSource.path.parent_path() / (rSource.bIsDirectory ? rSource.path.filename() : rSource.path.stem());
	outputPath += outputStem;
	outputPath += TextureIntermediateSuffix(VK_FORMAT_R16G16B16A16_SFLOAT);
	return outputPath;
}

static std::string GetCubemapFingerprint(std::string_view operation, const CubemapSource& rSource, bool bLinearizeSrgbFaces)
{
	nlohmann::json metadata;
	metadata["version"] = kiCubemapIblFingerprintVersion;
	metadata["operation"] = operation;
	if (rSource.ppFaceNames == nullptr)
	{
		metadata["source"] = gpFileManager->mpInputFingerprintCache->Get(rSource.path);
	}
	else
	{
		if (bLinearizeSrgbFaces)
		{
			metadata["inputColorSpace"] = "srgb";
		}
		for (int64_t i = 0; i < 6; ++i)
		{
			metadata["faces"][rSource.ppFaceNames[i]] = gpFileManager->mpInputFingerprintCache->Get(rSource.path / rSource.ppFaceNames[i]);
		}
	}
	return metadata.dump();
}

static bool IsOutputCurrent(const CubemapSource& rSource, const std::filesystem::path& rOutputPath, const std::filesystem::path& rMetadataPath, std::string_view fingerprint)
{
	if (std::filesystem::exists(GetDirtyMarkerPath(rMetadataPath)))
	{
		return false;
	}

	if (!std::filesystem::exists(rOutputPath))
	{
		return false;
	}

	if (std::filesystem::exists(rMetadataPath))
	{
		std::ifstream stream(rMetadataPath, std::ios::binary);
		std::string cachedFingerprint = std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
		return !stream.bad() && cachedFingerprint == fingerprint;
	}

	std::filesystem::file_time_type outputTime = std::filesystem::last_write_time(rOutputPath);
	if (rSource.ppFaceNames == nullptr)
	{
		if (std::filesystem::last_write_time(rSource.path) > outputTime)
		{
			return false;
		}
	}
	else
	{
		for (int64_t i = 0; i < 6; ++i)
		{
			if (std::filesystem::last_write_time(rSource.path / rSource.ppFaceNames[i]) > outputTime)
			{
				return false;
			}
		}
	}
	WriteEntireFile(rMetadataPath, fingerprint);
	return true;
}

static void BeginOutputUpdate(const std::filesystem::path& rMetadataPath)
{
	if (gpFileManager->mbForbidExpensiveExport)
	{
		throw std::runtime_error("IBL cubemap convolution blocked by BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1");
	}

	std::ofstream stream(GetDirtyMarkerPath(rMetadataPath), std::ios::binary | std::ios::trunc);
	stream.close();
	VERIFY_SUCCESS(stream.good());
	std::filesystem::remove(rMetadataPath);
}

static void CompleteOutputUpdate(const std::filesystem::path& rMetadataPath, std::string_view fingerprint)
{
	WriteEntireFile(rMetadataPath, fingerprint);
	VERIFY_SUCCESS(std::filesystem::remove(GetDirtyMarkerPath(rMetadataPath)));
}

constexpr std::string_view kIrradianceOutputStem = "_Irradiance";
constexpr std::string_view kPrefilteredOutputStem = "_Prefiltered";

static void RemoveOrphanedOutput(const std::filesystem::path& rOutputPath, const std::filesystem::path& rSidecarPath)
{
	std::filesystem::file_status outputStatus = std::filesystem::symlink_status(rOutputPath);
	if (outputStatus.type() != std::filesystem::file_type::not_found)
	{
		if (outputStatus.type() != std::filesystem::file_type::regular)
		{
			throw std::runtime_error(std::format("Orphaned IBL cubemap intermediate \"{}\" is not a regular file.", rOutputPath.string()));
		}
		std::filesystem::remove(rOutputPath);
		LOG(kDefault, kDebug, "Removed orphaned IBL cubemap intermediate: \"{}\"", rOutputPath.native());
	}
	std::filesystem::remove(rSidecarPath);
}

// Removes every producer-owned output that current inputs no longer expect, so a deleted or renamed source
// cannot keep publishing a texture chunk. Only a mirrored cache sidecar (.meta or .meta.dirty, complete or
// not) proves this pre-pass wrote the output; a half-float file without one
// may belong to another producer, so it is never removed here. A sidecar whose output is already gone is
// still cleaned up.
static void ReconcileIblOutputs(const ExpectedIblOutputs& rExpectedOutputs, std::string_view outputStem)
{
	std::string outputTail = common::ToLower(std::string(outputStem) + TextureIntermediateSuffix(VK_FORMAT_R16G16B16A16_SFLOAT));

	for (int64_t i = 0; i < static_cast<int64_t>(std::size(gpFileManager->mpInputDirectories)); ++i)
	{
		std::filesystem::path cacheRoot = gpFileManager->mCacheDirectory / "CubemapIbl" / std::to_string(i);
		if (!std::filesystem::exists(cacheRoot))
		{
			continue;
		}

		// Removal is deferred until the sweep finishes because erasing entries under an active
		// recursive_directory_iterator is unspecified.
		std::vector<std::pair<std::filesystem::path, std::filesystem::path>> orphans;
		for (const std::filesystem::directory_entry& rSidecar : std::filesystem::recursive_directory_iterator(cacheRoot))
		{
			// Only a real file is ownership proof: a directory or symlink named like a sidecar would
			// otherwise derive and delete a sibling output this pre-pass never wrote.
			if (std::filesystem::symlink_status(rSidecar.path()).type() != std::filesystem::file_type::regular)
			{
				continue;
			}

			std::string sidecarName = rSidecar.path().filename().string();
			std::string_view outputName = sidecarName;
			if (outputName.ends_with(".meta.dirty"))
			{
				outputName.remove_suffix(std::string_view(".meta.dirty").size());
			}
			else if (outputName.ends_with(".meta"))
			{
				outputName.remove_suffix(std::string_view(".meta").size());
			}
			else
			{
				continue;
			}

			if (!common::ToLower(outputName).ends_with(outputTail))
			{
				continue;
			}

			std::filesystem::path relativePath = rSidecar.path().lexically_relative(cacheRoot);
			ASSERT(!relativePath.empty() && relativePath.is_relative() && relativePath.begin()->string() != "..");

			relativePath.replace_filename(outputName);

			std::filesystem::path outputPath = gpFileManager->mpInputDirectories[i] / relativePath;
			if (!rExpectedOutputs.contains(GetExpectedOutputKey(outputPath)))
			{
				orphans.emplace_back(std::move(outputPath), rSidecar.path());
			}
		}

		for (const std::pair<std::filesystem::path, std::filesystem::path>& rOrphan : orphans)
		{
			RemoveOrphanedOutput(rOrphan.first, rOrphan.second);
		}
	}
}

// Reports one pass's collected failures as a single aggregate record, matching the shape RunExportJobs uses
// for an ordinary asset type, and answers whether the pass succeeded. These entries stay out of the run
// summary's job counts, which cover export jobs only.
static bool ReportIblFailures(std::string_view passName, std::vector<diagnostic::ExportFailure>& rFailures)
{
	if (rFailures.empty())
	{
		return true;
	}

	diagnostic::Record record
	{
		.eSeverity = diagnostic::Severity::kError,
		.title = "Data Packer - Export Failed",
		.message = std::format("One or more {} cubemaps failed", passName),
		.eButtons = diagnostic::ButtonContract::kOk,
		.eIcon = diagnostic::ModalIcon::kNone,
		.exportFailures = std::move(rFailures),
	};
	diagnostic::Report(record);
	return false;
}


static bool DiscoverCubemapSources(std::string_view passName, std::vector<CubemapSource>& rSources, std::vector<diagnostic::ExportFailure>& rFailures)
{
	try
	{
		for (int64_t i = 0; i < static_cast<int64_t>(std::size(gpFileManager->mpInputDirectories)); ++i)
		{
			const std::filesystem::path& rBaseDirectory = gpFileManager->mpInputDirectories[i];
			for (const std::filesystem::directory_entry& rDirectoryEntry : std::filesystem::recursive_directory_iterator(rBaseDirectory))
			{
				if (!HasCubemapTag(rDirectoryEntry.path()))
				{
					continue;
				}

				if (rDirectoryEntry.is_directory())
				{
					rSources.push_back({.path = rDirectoryEntry.path(), .iInputRoot = i, .bIsDirectory = true});
				}
				else if (rDirectoryEntry.path().extension() == ".ktx")
				{
					rSources.push_back({.path = rDirectoryEntry.path(), .iInputRoot = i, .bIsDirectory = false});
				}
			}
		}
	}
	catch (const std::exception& rException)
	{
		// A partial walk leaves the expected-output set incomplete, and reconciling against it would delete
		// outputs the unvisited inputs still expect, so the sweep is skipped for this run.
		rFailures.push_back({.message = std::format("Cubemap {} discovery failed, skipping orphaned-output removal: {}", passName, rException.what())});
		return false;
	}

	return true;
}

static void LoadCubemapSourceImage(const CubemapSource& rSource, cmft::Image& rSourceImage)
{
	if (rSource.ppFaceNames == nullptr)
	{
		gli::texture texture = LoadGliFromPath(rSource.path);
		ASSERT(!texture.empty() && texture.target() == gli::TARGET_CUBE);
		gli::texture_cube textureCube(texture);
		ASSERT(textureCube.format() == gli::FORMAT_RGBA16_SFLOAT_PACK16);
		int64_t iFaceSize = textureCube[0].extent().x;
		int64_t iPixelsPerFace = iFaceSize * iFaceSize;
		cmft::imageCreate(rSourceImage, static_cast<uint32_t>(iFaceSize), static_cast<uint32_t>(iFaceSize), 0x000000ff, 1, 6, cmft::TextureFormat::RGBA32F);
		float* pDestinationFloat = static_cast<float*>(rSourceImage.m_data);
		for (int64_t i = 0; i < 6; ++i)
		{
			const uint16_t* pSourceHalf = static_cast<const uint16_t*>(textureCube[i].data());
			DirectX::PackedVector::XMConvertHalfToFloatStream(pDestinationFloat + i * iPixelsPerFace * 4, sizeof(float), pSourceHalf, sizeof(uint16_t), static_cast<size_t>(iPixelsPerFace * 4));
		}
		return;
	}

	cmft::Image pFaceImages[6];
	common::ScopedLambda faceCleanup([&]()
	{
		for (cmft::Image& rFaceImage : pFaceImages)
		{
			cmft::imageUnload(rFaceImage);
		}
	});
	for (int64_t i = 0; i < 6; ++i)
	{
		// stb link-resolves to the shared first-party STBI_WINDOWS_UTF8 build (cmft's vendored stb is not compiled), so imageLoadStb decodes this UTF-8 path correctly.
		std::filesystem::path facePath = rSource.path / rSource.ppFaceNames[i];
		std::u8string facePathUtf8 = facePath.u8string();
		if (!cmft::imageLoadStb(pFaceImages[i], reinterpret_cast<const char*>(facePathUtf8.c_str()), cmft::TextureFormat::RGBA32F))
		{
			throw std::runtime_error(std::format("Failed to decode cubemap face \"{}\".", facePath.string()));
		}
	}

	if (!cmft::imageCubemapFromFaceList(rSourceImage, pFaceImages))
	{
		throw std::runtime_error(std::format("Failed to assemble cubemap from 6 faces in \"{}\".", rSource.path.string()));
	}
}

// Matches ExportTexture::ProcessLiveCubemap's PNG-first face selection so raw and IBL exports read the same faces.
static const char* const* ResolveCubemapFaceNames(const std::filesystem::path& rDirectoryPath)
{
	if (std::filesystem::exists(rDirectoryPath / kpcPngFaceNames[0]))
	{
		return kpcPngFaceNames;
	}
	if (std::filesystem::exists(rDirectoryPath / kpcJpgFaceNames[0]))
	{
		return kpcJpgFaceNames;
	}
	throw std::runtime_error(std::format("Cubemap directory \"{}\" is missing face images (expected \"{}\" or \"{}\").", rDirectoryPath.string(), kpcPngFaceNames[0], kpcJpgFaceNames[0]));
}

static float SrgbToLinear(float fSrgb)
{
	return fSrgb <= 0.04045f ? fSrgb / 12.92f : std::pow((fSrgb + 0.055f) / 1.055f, 2.4f);
}

// cmft::imageLoadStb normalizes 8-bit sRGB face images into RGBA32F without decoding the transfer function,
// so irradiance convolution linearizes RGB first while leaving alpha untouched.
static void LinearizeSrgbRgba32f(cmft::Image& rImage)
{
	ASSERT(rImage.m_format == cmft::TextureFormat::RGBA32F);
	float* pPixels = static_cast<float*>(rImage.m_data);
	int64_t iPixelCount = static_cast<int64_t>(rImage.m_dataSize / (4 * sizeof(float)));
	for (int64_t i = 0; i < iPixelCount; ++i)
	{
		float* pPixel = pPixels + i * 4;
		pPixel[0] = SrgbToLinear(pPixel[0]);
		pPixel[1] = SrgbToLinear(pPixel[1]);
		pPixel[2] = SrgbToLinear(pPixel[2]);
	}
}

struct PlannedCubemapSource
{
	CubemapSource source;
	std::filesystem::path outputPath;
	std::string outputKey;
};

template <typename TFILTERANDWRITE>
static bool RunIblCubemapPass(std::string_view passName, std::string_view operation, std::string_view outputStem, bool bLinearizeSrgbFaces, const TFILTERANDWRITE& rFilterAndWrite)
{
	ExpectedIblOutputs expectedOutputs;
	std::vector<diagnostic::ExportFailure> failures;
	std::vector<CubemapSource> sources;
	bool bCanReconcile = DiscoverCubemapSources(passName, sources, failures);

	std::vector<PlannedCubemapSource> plannedSources;
	plannedSources.reserve(static_cast<size_t>(std::ssize(sources)));
	std::unordered_map<std::string, int64_t> outputKeyCounts;
	for (const CubemapSource& rSource : sources)
	{
		try
		{
			std::filesystem::path outputPath = GetCubemapOutputPath(rSource, outputStem);
			// Recorded before face validation or any work that can fail, so a per-input failure or
			// duplicate-output conflict still leaves this output expected and reconciliation cannot delete it.
			std::string outputKey = GetExpectedOutputKey(outputPath);
			expectedOutputs.insert(outputKey);
			++outputKeyCounts.try_emplace(outputKey).first->second;
			plannedSources.push_back({.source = rSource, .outputPath = std::move(outputPath), .outputKey = std::move(outputKey)});
		}
		catch (const std::exception& rException)
		{
			bCanReconcile = false;
			failures.push_back({.optionalAssetPath = rSource.path, .message = rException.what()});
		}
	}

	for (PlannedCubemapSource& rPlanned : plannedSources)
	{
		if (outputKeyCounts.at(rPlanned.outputKey) > 1)
		{
			failures.push_back({.optionalAssetPath = rPlanned.source.path, .message = std::format("Multiple cubemap sources map to the same {} output \"{}\".", passName, rPlanned.outputPath.string())});
			continue;
		}

		try
		{
			if (rPlanned.source.bIsDirectory)
			{
				rPlanned.source.ppFaceNames = ResolveCubemapFaceNames(rPlanned.source.path);
			}

			std::string fingerprint = GetCubemapFingerprint(operation, rPlanned.source, bLinearizeSrgbFaces);
			std::filesystem::path metadataPath = GetFingerprintMetadataPath(rPlanned.outputPath, rPlanned.source.iInputRoot);
			if (IsOutputCurrent(rPlanned.source, rPlanned.outputPath, metadataPath, fingerprint))
			{
				continue;
			}
			BeginOutputUpdate(metadataPath);

			LOG(kDefault, kDebug, "Generating {} cubemap for \"{}\"", passName, rPlanned.source.path.filename().string());

			cmft::Image sourceImage;
			cmft::Image destinationImage;
			common::ScopedLambda imageCleanup([&]()
			{
				cmft::imageUnload(sourceImage);
				cmft::imageUnload(destinationImage);
			});
			LoadCubemapSourceImage(rPlanned.source, sourceImage);
			if (bLinearizeSrgbFaces && rPlanned.source.ppFaceNames != nullptr)
			{
				LinearizeSrgbRgba32f(sourceImage);
			}
			rFilterAndWrite(rPlanned.source, sourceImage, destinationImage, rPlanned.outputPath);
			CompleteOutputUpdate(metadataPath, fingerprint);
		}
		catch (const std::exception& rException)
		{
			failures.push_back({.optionalAssetPath = rPlanned.source.path, .message = rException.what()});
		}
	}

	if (bCanReconcile)
	{
		try
		{
			ReconcileIblOutputs(expectedOutputs, outputStem);
		}
		catch (const std::exception& rException)
		{
			failures.push_back({.message = std::format("Cubemap {} orphaned-output removal failed: {}", passName, rException.what())});
		}
	}

	return ReportIblFailures(passName, failures);
}

bool GenerateIrradianceCubemaps()
{
	return RunIblCubemapPass("irradiance", "irradiance", kIrradianceOutputStem, true, [](const CubemapSource& rSource, const cmft::Image& rSourceImage, cmft::Image& rDestinationImage, const std::filesystem::path& rOutputPath)
	{
		// Generates square kiIrradianceFaceSize irradiance faces through serial CPU double-precision
		// spherical harmonics, without OpenCL or a thread-count input. DataPacker is not /fp:strict,
		// so FMA contraction and the FP environment can affect output across hosts.
		static constexpr int64_t kiIrradianceFaceSize = 128;
		if (!cmft::imageIrradianceFilterSh(rDestinationImage, static_cast<uint32_t>(kiIrradianceFaceSize), rSourceImage))
		{
			throw std::runtime_error(std::format("Failed to generate irradiance cubemap for \"{}\".", rSource.path.string()));
		}

		int64_t iIrradiancePixelsPerFace = kiIrradianceFaceSize * kiIrradianceFaceSize;
		int64_t iIrradianceTotalPixels = iIrradiancePixelsPerFace * 6;
		std::vector<uint16_t> halfData(iIrradianceTotalPixels * 4);

		const float* pSourceFloat = static_cast<const float*>(rDestinationImage.m_data);
		DirectX::PackedVector::XMConvertFloatToHalfStream(halfData.data(), sizeof(uint16_t), pSourceFloat, sizeof(float), static_cast<size_t>(iIrradianceTotalPixels * 4));

		// Write intermediate file: [width][height][mipcount][pixel data for 6 faces]
		int64_t iWidth = kiIrradianceFaceSize;
		int64_t iHeight = kiIrradianceFaceSize;
		int64_t iMipCount = 1;

		WriteStagedIntermediate(rOutputPath, [&](std::ostream& rStream)
		{
			rStream.write(reinterpret_cast<const char*>(&iWidth), sizeof(iWidth));
			rStream.write(reinterpret_cast<const char*>(&iHeight), sizeof(iHeight));
			rStream.write(reinterpret_cast<const char*>(&iMipCount), sizeof(iMipCount));
			rStream.write(reinterpret_cast<const char*>(halfData.data()), static_cast<std::streamsize>(std::ssize(halfData) * static_cast<int64_t>(sizeof(uint16_t))));
		});
	});
}

static constexpr int64_t kiPreFilteredFaceSize = 1'024;
static constexpr int64_t kiPreFilteredMipCount = 11; // log2(1024) + 1

// Packs a CMFT radiance-filtered cubemap into face-major / mip-minor half-floats (matching the engine's
// TextureUploadManager iteration order) and writes the [width][height][mipcount][pixels] intermediate.
static void WriteFilteredCubemap(cmft::Image& rDestinationImage, const std::filesystem::path& rOutputPath)
{
	uint32_t puiOffsets[CUBE_FACE_NUM][MAX_MIP_NUM] {};
	cmft::imageGetMipOffsets(puiOffsets, rDestinationImage);

	int64_t iTotalHalfFloats = 0;
	int64_t iMipSize = kiPreFilteredFaceSize;
	for (int64_t i = 0; i < kiPreFilteredMipCount; ++i, iMipSize /= 2)
	{
		iTotalHalfFloats += iMipSize * iMipSize * 4;
	}
	iTotalHalfFloats *= 6; // 6 faces

	std::vector<uint16_t> halfData(iTotalHalfFloats);
	int64_t iHalfOffset = 0;

	for (int64_t i = 0; i < 6; ++i)
	{
		iMipSize = kiPreFilteredFaceSize;
		for (int64_t j = 0; j < kiPreFilteredMipCount; ++j, iMipSize /= 2)
		{
			int64_t iMipPixels = iMipSize * iMipSize;
			const float* pSourceFloat = reinterpret_cast<const float*>(static_cast<uint8_t*>(rDestinationImage.m_data) + puiOffsets[i][j]);
			DirectX::PackedVector::XMConvertFloatToHalfStream(halfData.data() + iHalfOffset, sizeof(uint16_t), pSourceFloat, sizeof(float), static_cast<size_t>(iMipPixels * 4));
			iHalfOffset += iMipPixels * 4;
		}
	}

	// Write intermediate file: [width][height][mipcount][pixel data]
	int64_t iWidth = kiPreFilteredFaceSize;
	int64_t iHeight = kiPreFilteredFaceSize;
	int64_t iMipCount = kiPreFilteredMipCount;

	WriteStagedIntermediate(rOutputPath, [&](std::ostream& rStream)
	{
		rStream.write(reinterpret_cast<const char*>(&iWidth), sizeof(iWidth));
		rStream.write(reinterpret_cast<const char*>(&iHeight), sizeof(iHeight));
		rStream.write(reinterpret_cast<const char*>(&iMipCount), sizeof(iMipCount));
		rStream.write(reinterpret_cast<const char*>(halfData.data()), static_cast<std::streamsize>(std::ssize(halfData) * static_cast<int64_t>(sizeof(uint16_t))));
	});
}

bool GeneratePreFilteredCubemaps()
{
	// cmft takes the CPU thread count as uint8_t
	static int64_t siCpuThreads = std::min(common::LogicalCoreCount(), static_cast<int64_t>(std::numeric_limits<uint8_t>::max()));

	// OpenCL radiance convolution produces GPU/driver-dependent half-float output; the CPU fallback
	// depends on siCpuThreads. R16G16B16A16_SFLOAT intermediates rely on a single canonical bake host
	// for reproducibility.
	cmft::ClContext* pClContext = nullptr;
	bool bClLoaded = cmft::clLoad() != 0;
	common::ScopedLambda openClCleanup([&]()
	{
		if (bClLoaded)
		{
			cmft::clDestroy(pClContext);
			cmft::clUnload();
		}
	});
	if (bClLoaded)
	{
		pClContext = cmft::clInit(CMFT_CL_VENDOR_ANY_GPU, CMFT_CL_DEVICE_TYPE_GPU);
	}

	return RunIblCubemapPass("pre-filtered", "prefiltered", kPrefilteredOutputStem, false, [&](const CubemapSource& rSource, const cmft::Image& rSourceImage, cmft::Image& rDestinationImage, const std::filesystem::path& rOutputPath)
	{
		if (!cmft::imageRadianceFilter(rDestinationImage, static_cast<uint32_t>(kiPreFilteredFaceSize), cmft::LightingModel::BlinnBrdf, false, static_cast<uint8_t>(kiPreFilteredMipCount), 14, 4, rSourceImage, cmft::EdgeFixup::None, static_cast<uint8_t>(siCpuThreads), pClContext))
		{
			throw std::runtime_error(std::format("Failed to generate pre-filtered cubemap for \"{}\".", rSource.path.string()));
		}

		WriteFilteredCubemap(rDestinationImage, rOutputPath);
	});
}
