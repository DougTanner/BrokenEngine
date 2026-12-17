#include "ExportCubemapIbl.h"

#include "Texture/Texture.h"
#include "DiagnosticReporter.h"
#include "ExportJob.h"
#include "FileManager.h"


constexpr int64_t kiCubemapIblFingerprintVersion = 3;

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
	const char* const* ppFaceNames = nullptr; // nullptr for .ktx; resolved to 6 face filenames for a directory source
	bool bIsDirectory = false;
};

struct PlannedCubemapSource
{
	CubemapSource source;
	std::filesystem::path outputPath;
	std::string outputKey;
};

static std::filesystem::path GetIblProofPath(const std::filesystem::path& rOutputPath)
{
	std::filesystem::path proofPath = rOutputPath;
	proofPath += ".IblExport";
	return proofPath;
}

// ASCII-folded normalized path key used by outputKeyCounts to detect multiple sources targeting the same output.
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

static nlohmann::json GetCubemapSourceProof(std::string_view operation, const CubemapSource& rSource, bool bLinearizeSrgbFaces)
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
	return metadata;
}

static bool IsOutputCurrent(const std::filesystem::path& rOutputPath, const std::filesystem::path& rProofPath, const nlohmann::json& rExpectedSourceProof)
{
	if (!std::filesystem::is_regular_file(rOutputPath))
	{
		return false;
	}
	if (!HasExactFilename(rOutputPath) || !HasExactFilename(rProofPath))
	{
		return false;
	}

	std::optional<std::string> optionalProof = ExportJob::ReadMarkerFile(rProofPath);
	if (!optionalProof.has_value())
	{
		return false;
	}

	nlohmann::json proof = nlohmann::json::parse(*optionalProof, nullptr, false);
	if (!proof.is_object())
	{
		return false;
	}
	if (proof.contains("pending"))
	{
		return false;
	}

	nlohmann::json expectedProof = rExpectedSourceProof;
	expectedProof["outputHash"] = gpFileManager->mpInputFingerprintCache->GetUnpinned(rOutputPath);
	return proof == expectedProof;
}

constexpr std::string_view kIrradianceOutputStem = "_Irradiance";
constexpr std::string_view kPrefilteredOutputStem = "_Prefiltered";

static void RemoveOrphanedOutput(const std::filesystem::path& rOutputPath, const std::filesystem::path& rProofPath)
{
	std::filesystem::file_status outputStatus = std::filesystem::symlink_status(rOutputPath);
	if (outputStatus.type() != std::filesystem::file_type::not_found)
	{
		if (outputStatus.type() != std::filesystem::file_type::regular)
		{
			throw std::runtime_error(std::format("Orphaned IBL cubemap intermediate \"{}\" is not a regular file.", rOutputPath));
		}
		std::filesystem::remove(rOutputPath);
		LOG(kDefault, kDebug, "Removed orphaned IBL cubemap intermediate: \"{}\"", rOutputPath.native());
	}
	std::filesystem::remove(rProofPath);
}

static std::optional<std::wstring> TryResolveOnDiskPath(const std::filesystem::path& rPath)
{
	std::optional<std::wstring> optionalOnDiskFilename = TryGetOnDiskFilename(rPath);
	if (!optionalOnDiskFilename.has_value())
	{
		return std::nullopt;
	}
	return (rPath.parent_path() / *optionalOnDiskFilename).native();
}

// Removes every producer-owned output that current inputs no longer expect, so a deleted or renamed source
// cannot keep publishing a texture chunk. Membership uses resolved on-disk paths so case-only Unicode or ASCII
// renames match the same directory entry while distinct hard links and stale case-sensitive entries do not.
// Only a tracked regular <output>.IblExport proof (complete or pending) proves this pre-pass wrote the output;
// a half-float file without one may belong to another producer, so it is never removed here. A proof whose
// output is already gone is still cleaned up.
static void ReconcileIblOutputs(std::span<const PlannedCubemapSource> plannedSources, std::span<const std::filesystem::path> proofPaths)
{
	std::unordered_set<std::wstring> expectedOnDiskPaths;
	expectedOnDiskPaths.reserve(static_cast<size_t>(std::ssize(plannedSources) * 2));
	for (const PlannedCubemapSource& rPlanned : plannedSources)
	{
		std::optional<std::wstring> optionalOutputOnDisk = TryResolveOnDiskPath(rPlanned.outputPath);
		if (optionalOutputOnDisk.has_value())
		{
			expectedOnDiskPaths.insert(std::move(*optionalOutputOnDisk));
		}
		std::optional<std::wstring> optionalProofOnDisk = TryResolveOnDiskPath(GetIblProofPath(rPlanned.outputPath));
		if (optionalProofOnDisk.has_value())
		{
			expectedOnDiskPaths.insert(std::move(*optionalProofOnDisk));
		}
	}

	for (const std::filesystem::path& rProofPath : proofPaths)
	{
		std::filesystem::path outputPath = rProofPath;
		outputPath.replace_extension();

		std::optional<std::wstring> optionalOutputOnDisk = TryResolveOnDiskPath(outputPath);
		if (optionalOutputOnDisk.has_value() && expectedOnDiskPaths.contains(*optionalOutputOnDisk))
		{
			continue;
		}
		std::optional<std::wstring> optionalProofOnDisk = TryResolveOnDiskPath(rProofPath);
		if (optionalProofOnDisk.has_value() && expectedOnDiskPaths.contains(*optionalProofOnDisk))
		{
			continue;
		}
		RemoveOrphanedOutput(outputPath, rProofPath);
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


static bool DiscoverCubemapSources(std::string_view passName, std::string_view outputStem, std::vector<CubemapSource>& rSources, std::vector<std::filesystem::path>& rProofPaths, std::vector<diagnostic::ExportFailure>& rFailures)
{
	std::string proofTail = common::ToLower(std::string(outputStem) + TextureIntermediateSuffix(VK_FORMAT_R16G16B16A16_SFLOAT) + ".IblExport");
	try
	{
		for (const std::filesystem::path& rBaseDirectory : gpFileManager->mpInputDirectories)
		{
			for (const std::filesystem::directory_entry& rDirectoryEntry : std::filesystem::recursive_directory_iterator(rBaseDirectory))
			{
				std::string filenameLower = common::ToLower(rDirectoryEntry.path().filename().string());
				if (filenameLower.ends_with(proofTail))
				{
					// Only a real file is ownership proof: a directory or symlink named like a proof would
					// otherwise derive and delete a sibling output this pre-pass never wrote.
					if (std::filesystem::symlink_status(rDirectoryEntry.path()).type() == std::filesystem::file_type::regular)
					{
						rProofPaths.push_back(rDirectoryEntry.path());
					}
					continue;
				}

				if (!HasCubemapTag(rDirectoryEntry.path()))
				{
					continue;
				}

				if (rDirectoryEntry.is_directory())
				{
					rSources.push_back({.path = rDirectoryEntry.path(), .bIsDirectory = true});
				}
				else if (rDirectoryEntry.path().extension() == ".ktx")
				{
					rSources.push_back({.path = rDirectoryEntry.path(), .bIsDirectory = false});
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
			throw std::runtime_error(std::format("Failed to decode cubemap face \"{}\".", facePath));
		}
	}

	if (!cmft::imageCubemapFromFaceList(rSourceImage, pFaceImages))
	{
		throw std::runtime_error(std::format("Failed to assemble cubemap from 6 faces in \"{}\".", rSource.path));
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
	throw std::runtime_error(std::format("Cubemap directory \"{}\" is missing face images (expected \"{}\" or \"{}\").", rDirectoryPath, kpcPngFaceNames[0], kpcJpgFaceNames[0]));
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

template <typename TFILTERANDWRITE>
static bool RunIblCubemapPass(std::string_view passName, std::string_view operation, std::string_view outputStem, bool bLinearizeSrgbFaces, const TFILTERANDWRITE& rFilterAndWrite)
{
	std::vector<diagnostic::ExportFailure> failures;
	std::vector<CubemapSource> sources;
	std::vector<std::filesystem::path> proofPaths;
	bool bCanReconcile = DiscoverCubemapSources(passName, outputStem, sources, proofPaths, failures);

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
			++outputKeyCounts.try_emplace(outputKey).first->second;
			plannedSources.push_back({.source = rSource, .outputPath = std::move(outputPath), .outputKey = std::move(outputKey)});
		}
		catch (const std::exception& rException)
		{
			bCanReconcile = false;
			failures.push_back({.optionalAssetPath = rSource.path, .message = rException.what()});
		}
	}

	static std::atomic<uint64_t> suiIblStageSequence = 0;
	for (PlannedCubemapSource& rPlanned : plannedSources)
	{
		if (outputKeyCounts.at(rPlanned.outputKey) > 1)
		{
			failures.push_back({.optionalAssetPath = rPlanned.source.path, .message = std::format("Multiple cubemap sources map to the same {} output \"{}\".", passName, rPlanned.outputPath)});
			continue;
		}

		try
		{
			if (rPlanned.source.bIsDirectory)
			{
				rPlanned.source.ppFaceNames = ResolveCubemapFaceNames(rPlanned.source.path);
			}

			nlohmann::json initialSourceProof = GetCubemapSourceProof(operation, rPlanned.source, bLinearizeSrgbFaces);
			std::filesystem::path proofPath = GetIblProofPath(rPlanned.outputPath);
			if (IsOutputCurrent(rPlanned.outputPath, proofPath, initialSourceProof))
			{
				continue;
			}
			if (gpFileManager->mbForbidExpensiveExport)
			{
				throw std::runtime_error("IBL cubemap convolution blocked by BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1");
			}

			LOG(kDefault, kDebug, "Generating {} cubemap for \"{}\"", passName, rPlanned.source.path.filename());

			InputFingerprintCache::ScopedInputPins inputPins;
			if (rPlanned.source.bIsDirectory)
			{
				rPlanned.source.ppFaceNames = ResolveCubemapFaceNames(rPlanned.source.path);
			}
			nlohmann::json pinnedSourceProof = GetCubemapSourceProof(operation, rPlanned.source, bLinearizeSrgbFaces);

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

			uint64_t uiSequence = ++suiIblStageSequence;
			std::filesystem::path stagePath = GetStagingDirectory() / std::format("IblStage.{}.{}.tmp", GetCurrentProcessId(), uiSequence);
			common::ScopedLambda stageCleanup([&stagePath]()
			{
				std::error_code removeError;
				std::filesystem::remove(stagePath, removeError);
			});
			rFilterAndWrite(rPlanned.source, sourceImage, destinationImage, stagePath);

			if (rPlanned.source.bIsDirectory)
			{
				const char* const* ppPostFaceNames = ResolveCubemapFaceNames(rPlanned.source.path);
				if (ppPostFaceNames != rPlanned.source.ppFaceNames)
				{
					throw std::runtime_error(std::format("Cubemap face set changed during {} export for \"{}\".", passName, rPlanned.source.path));
				}
			}
			if (GetCubemapSourceProof(operation, rPlanned.source, bLinearizeSrgbFaces) != pinnedSourceProof)
			{
				throw std::runtime_error(std::format("Cubemap inputs changed during {} export for \"{}\".", passName, rPlanned.source.path));
			}

			// Keep sibling publish temp untagged so ExportTexture::Handles never claims an interrupted publish.
			std::filesystem::path siblingTemp = rPlanned.outputPath.parent_path() / std::format(".IblPublish.{}.{}.tmp", GetCurrentProcessId(), uiSequence);
			PublishFileResult publishResult = PublishFileIfChanged(stagePath, rPlanned.outputPath, siblingTemp, [&proofPath]()
			{
				// Record pending ownership before mutating the output so a mid-write kill remains sweepable by
				// ReconcileIblOutputs while IsOutputCurrent rejects it as stale.
				nlohmann::json pendingProof
				{
					{"pending", true},
					{"version", kiCubemapIblFingerprintVersion},
				};
				ExportJob::WriteMarkerFile(proofPath, pendingProof.dump());
			});

			if (gpFileManager->mpInputFingerprintCache->Get(rPlanned.outputPath) != publishResult.hash)
			{
				throw std::runtime_error(std::format("Published {} cubemap \"{}\" changed immediately after publish.", passName, rPlanned.outputPath));
			}

			pinnedSourceProof["outputHash"] = std::move(publishResult.hash);
			ExportJob::WriteMarkerFile(proofPath, pinnedSourceProof.dump());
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
			ReconcileIblOutputs(plannedSources, proofPaths);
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
		// Serial CPU double-precision spherical harmonics without OpenCL or a thread-count input;
		// CRT math still ties R16G16B16A16_SFLOAT intermediates to one authoritative bake host.
		static constexpr int64_t kiIrradianceFaceSize = 128;
		if (!cmft::imageIrradianceFilterSh(rDestinationImage, static_cast<uint32_t>(kiIrradianceFaceSize), rSourceImage))
		{
			throw std::runtime_error(std::format("Failed to generate irradiance cubemap for \"{}\".", rSource.path));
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

	// CPU-only radiance convolution without OpenCL (cmft's OpenCL path races CPU threads and leaves
	// stale singleton state across passes); output is independent of siCpuThreads, while CRT math
	// still ties R16G16B16A16_SFLOAT intermediates to one authoritative bake host.
	return RunIblCubemapPass("pre-filtered", "prefiltered", kPrefilteredOutputStem, false, [](const CubemapSource& rSource, const cmft::Image& rSourceImage, cmft::Image& rDestinationImage, const std::filesystem::path& rOutputPath)
	{
		if (!cmft::imageRadianceFilter(rDestinationImage, static_cast<uint32_t>(kiPreFilteredFaceSize), cmft::LightingModel::BlinnBrdf, false, static_cast<uint8_t>(kiPreFilteredMipCount), 14, 4, rSourceImage, cmft::EdgeFixup::None, static_cast<uint8_t>(siCpuThreads), nullptr))
		{
			throw std::runtime_error(std::format("Failed to generate pre-filtered cubemap for \"{}\".", rSource.path));
		}

		WriteFilteredCubemap(rDestinationImage, rOutputPath);
	});
}
