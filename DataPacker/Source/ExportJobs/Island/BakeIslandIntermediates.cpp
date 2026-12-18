#include "BakeIslandIntermediates.h"

#include "BakeIslandIntermediatesInternal.h"
#include "BeachPass.h"
#include "FileManager.h"
#include "PublishedIslandBake.h"
#include "SubdivideBeachBand.h"


static std::filesystem::path IslandRelativePath(const std::filesystem::path& rSourcePath)
{
	bool bUnderInputRoot = false;
	for (const std::filesystem::path& rInputRoot : gpFileManager->mpInputDirectories)
	{
		std::error_code error;
		std::filesystem::path relativePath = std::filesystem::relative(rSourcePath, rInputRoot, error);
		if (error)
		{
			continue;
		}
		if (relativePath.empty())
		{
			continue;
		}
		if (*relativePath.begin() == "..")
		{
			continue;
		}
		bUnderInputRoot = true;
		if (common::ToLower(relativePath.begin()->string()) != "islands")
		{
			continue;
		}
		return relativePath;
	}
	if (bUnderInputRoot)
	{
		throw std::runtime_error(std::format("Island path \"{}\" is not under an input root's Islands directory", rSourcePath));
	}
	throw std::runtime_error(std::format("Island path \"{}\" is outside DataPacker input roots", rSourcePath));
}

// pcLabel is both the Island.json route and cache subfolder; iGaeaChoice is the zero-based Gaea Route
// input (0=In, 1=Input2, through 9=Input10). iColumns/iRows split X/Y into independent kIsland chunks.
// Labels are rows-by-columns: the 2x1 dual band separates Y-offset landmasses, and 2x2 separates both
// axes at quadrant boundaries. Split axes must cut between the Route's landmasses. Uneven regions are
// valid: ProcessBakedRegion borrows neighboring pixels to meet crop alignment, including three-way
// splits of power-of-two bakes. Column/row changes bump kiSplitVersion, reuse raw Gaea output, and rerun
// only the split.
constexpr RouteSubdivision kpRouteSubdivisions[] =
{
	{.pcLabel = "1x1", .iGaeaChoice = 0, .iColumns = 1, .iRows = 1},
	{.pcLabel = "2x1", .iGaeaChoice = 1, .iColumns = 1, .iRows = 2},
	{.pcLabel = "2x2", .iGaeaChoice = 2, .iColumns = 2, .iRows = 2},
	{.pcLabel = "3x1", .iGaeaChoice = 3, .iColumns = 1, .iRows = 3},
	{.pcLabel = "3x2", .iGaeaChoice = 4, .iColumns = 2, .iRows = 3},
	{.pcLabel = "3x3", .iGaeaChoice = 5, .iColumns = 3, .iRows = 3},
	{.pcLabel = "3x4", .iGaeaChoice = 6, .iColumns = 4, .iRows = 3},
	{.pcLabel = "8x4", .iGaeaChoice = 7, .iColumns = 4, .iRows = 8},
	{.pcLabel = "4x2", .iGaeaChoice = 8, .iColumns = 2, .iRows = 4},
	{.pcLabel = "4x4", .iGaeaChoice = 9, .iColumns = 4, .iRows = 4},
};

static const RouteSubdivision& LookupRouteSubdivision(std::string_view label, const std::filesystem::path& rIslandJsonFile)
{
	for (const RouteSubdivision& rRoute : kpRouteSubdivisions)
	{
		if (label == rRoute.pcLabel)
		{
			return rRoute;
		}
	}

	std::string validLabels;
	for (const RouteSubdivision& rRoute : kpRouteSubdivisions)
	{
		if (!validLabels.empty())
		{
			validLabels += ", ";
		}
		validLabels += rRoute.pcLabel;
	}
	throw std::runtime_error(std::format("\"{}\" lists unknown route \"{}\". Valid routes: {}.", rIslandJsonFile, label, validLabels));
}

static std::filesystem::path ResolveTerrain(const std::filesystem::path& rIslandFolder, const nlohmann::json& rIslandJson)
{
	// Named archetype: two-tier lookup — any input dir's shared Islands/ folder, then sibling in
	// the island folder. Iterates all input directories so archetypes can live anywhere on the
	// search path.
	std::string archetype = rIslandJson.at("archetype").get<std::string>();

	for (const std::filesystem::path& rInputDirectory : gpFileManager->mpInputDirectories)
	{
		std::filesystem::path sharedPath = rInputDirectory / "Islands" / (archetype + ".terrain");
		if (std::filesystem::exists(sharedPath))
		{
			return sharedPath;
		}
	}

	std::filesystem::path siblingPath = rIslandFolder / (archetype + ".terrain");
	if (std::filesystem::exists(siblingPath))
	{
		return siblingPath;
	}

	throw std::runtime_error(std::format("Archetype '{}' not found in any input directory's Islands/ folder or as a sibling of \"{}\".", archetype, rIslandFolder));
}

// Prune stale source sub-folders: any directory whose name isn't a current route label. This
// drops folders for routes removed from the list, so no orphaned leaf produces a stale chunk.
// Island.json and the archetype .terrain are files, so this never touches them. An empty route
// list therefore removes every generated sub-folder of the island folder.
static void RemoveNonRouteSubFolders(const std::filesystem::path& rIslandFolder, const std::vector<const RouteSubdivision*>& rRoutes)
{
	// Collect stale sub-folders first, then delete — mutating the directory mid-iteration via
	// remove_all is unspecified behavior for directory_iterator.
	std::vector<std::filesystem::path> staleSubFolders;
	for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(rIslandFolder))
	{
		if (!rEntry.is_directory())
		{
			continue;
		}
		std::string name = rEntry.path().filename().string();
		bool bIsRouteLabel = std::ranges::any_of(rRoutes, [&name](const RouteSubdivision* const& pRoute)
		{
			return name == pRoute->pcLabel;
		});
		if (!bIsRouteLabel)
		{
			staleSubFolders.push_back(rEntry.path());
		}
	}
	for (const std::filesystem::path& rStaleSubFolder : staleSubFolders)
	{
		std::filesystem::remove_all(rStaleSubFolder);
		LOG(kDefault, kDebug, "Removed stale island sub-folder: \"{}\"", rStaleSubFolder);
	}
}

static void BakeOne(const std::filesystem::path& rIslandFolder)
{
	std::filesystem::path islandJsonFile = rIslandFolder / "Island.json";
	std::string islandJsonFingerprint;
	nlohmann::json islandJson;
	{
		InputFingerprintCache::ScopedInputPins parsePins;
		islandJsonFingerprint = gpFileManager->mpInputFingerprintCache->Get(islandJsonFile, InputFingerprintMode::kTextCrLf);
		std::ifstream islandStream(islandJsonFile);
		islandJson = nlohmann::json::parse(islandStream);
	}

	if (!islandJson.is_object())
	{
		throw std::runtime_error(std::format("\"{}\" must be a JSON object", islandJsonFile));
	}

	// All schema fields are strictly required. Catches stale configs (e.g., legacy "mips" key) and
	// avoids silent implicit-zero seeds or unscaled archetype dimensions.
	for (const char* pcRequired : kpcRequiredIslandJsonKeys)
	{
		if (!islandJson.contains(pcRequired))
		{
			throw std::runtime_error(std::format("\"{}\" is missing required key \"{}\". Schema is: archetype (string), seed (int), widthMeters (float), elevationMeters (float), texturePixels (int), routes (array of label strings, e.g. [\"1x1\", \"2x1\"]).", islandJsonFile, pcRequired));
		}
	}

	if (islandJson.contains("mips"))
	{
		throw std::runtime_error(std::format("\"{}\" has legacy \"mips\" key. Islands no longer use mip chains: remove \"mips\" and use \"texturePixels\" instead (single resolution; elevation auto-downsamples to texturePixels / {}).", islandJsonFile, kiElevationDivisor));
	}

	const nlohmann::json& rSeedJson = islandJson.at("seed");
	if (!rSeedJson.is_number_integer())
	{
		throw std::runtime_error(std::format("\"{}\" seed must be an integer", islandJsonFile));
	}
	if (rSeedJson.is_number_unsigned())
	{
		if (!std::in_range<int32_t>(rSeedJson.get<uint64_t>()))
		{
			throw std::runtime_error(std::format("\"{}\" seed must fit in a signed 32-bit integer", islandJsonFile));
		}
	}
	else if (!std::in_range<int32_t>(rSeedJson.get<int64_t>()))
	{
		throw std::runtime_error(std::format("\"{}\" seed must fit in a signed 32-bit integer", islandJsonFile));
	}
	int64_t iSeed = rSeedJson.get<int64_t>();
	int64_t iTexturePixels = islandJson.at("texturePixels").get<int64_t>();
	WorldDimensions dimensions
	{
		.fFootprintMeters = islandJson.at("widthMeters").get<float>(),
		.fElevationMeters = islandJson.at("elevationMeters").get<float>(),
	};

	// texturePixels must be >= and a multiple of kiCropAlignment so the per-axis auto-crop dims
	// satisfy both BC block alignment and Vulkan transfer-queue granularity (block-relative for
	// compressed formats) on every BC + elevation upload. See kiCropAlignment's definition.
	if (iTexturePixels < kiCropAlignment || (iTexturePixels % kiCropAlignment) != 0)
	{
		throw std::runtime_error(std::format("\"{}\" texturePixels {} is invalid: must be >= {} and a multiple of {} so the auto-crop dims stay BC-block- and Vulkan-transfer-granularity-aligned.", islandJsonFile, iTexturePixels, kiCropAlignment, kiCropAlignment));
	}

	// Resolve the routes list (one or many labels). Each must exist in kpRouteSubdivisions; a split
	// route additionally requires every per-column / per-row pixel span stay >= the crop alignment.
	const nlohmann::json& rRoutesJson = islandJson.at("routes");
	if (!rRoutesJson.is_array() || rRoutesJson.empty())
	{
		throw std::runtime_error(std::format("\"{}\" \"routes\" must be a non-empty array of label strings (e.g. [\"1x1\", \"2x1\"]).", islandJsonFile));
	}
	std::vector<const RouteSubdivision*> routes;
	routes.reserve(static_cast<size_t>(std::ssize(rRoutesJson)));
	for (const nlohmann::json& rRouteJson : rRoutesJson)
	{
		if (!rRouteJson.is_string())
		{
			throw std::runtime_error(std::format("\"{}\" \"routes\" entries must be label strings (e.g. \"1x1\").", islandJsonFile));
		}
		const RouteSubdivision& rRoute = LookupRouteSubdivision(rRouteJson.get<std::string>(), islandJsonFile);
		// Splits need not divide texturePixels evenly: ProcessBakedRegion searches each natural
		// (possibly uneven) region for its landmass, then the per-axis crop borrows neighbour pixels at
		// a non-64-aligned region edge to reach kiCropAlignment. The only requirement is that every
		// natural per-chunk span stays >= kiCropAlignment, so each region is large enough to hold an
		// aligned crop (texturePixels is already a multiple of kiCropAlignment, so 1x1 always passes).
		if ((iTexturePixels / rRoute.iColumns) < kiCropAlignment || (iTexturePixels / rRoute.iRows) < kiCropAlignment)
		{
			throw std::runtime_error(std::format("\"{}\" route \"{}\" splits texturePixels {} into {}x{} chunks, but a per-chunk pixel span ({}x{}) would be smaller than the {}-pixel crop alignment. Lower the subdivision or raise texturePixels.", islandJsonFile, rRoute.pcLabel, iTexturePixels, rRoute.iColumns, rRoute.iRows, iTexturePixels / rRoute.iColumns, iTexturePixels / rRoute.iRows, kiCropAlignment));
		}
		routes.push_back(&rRoute);
	}

	std::filesystem::path archetypeFile = ResolveTerrain(rIslandFolder, islandJson);
	std::filesystem::path cacheIslandFolder = GetIslandCachePath(rIslandFolder);

	RemoveNonRouteSubFolders(rIslandFolder, routes);

	std::function<void(const std::filesystem::path&)> PruneStaleCacheRoutes = [&routes](const std::filesystem::path& rCacheIslandFolder)
	{
		if (!std::filesystem::exists(rCacheIslandFolder))
		{
			return;
		}
		std::vector<std::filesystem::path> staleCacheRoutes;
		for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(rCacheIslandFolder))
		{
			if (!rEntry.is_directory())
			{
				continue;
			}
			bool bCurrentRoute = std::ranges::any_of(routes, [&rEntry](const RouteSubdivision* pRoute)
			{
				return rEntry.path().filename() == pRoute->pcLabel;
			});
			if (!bCurrentRoute)
			{
				staleCacheRoutes.push_back(rEntry.path());
			}
		}
		for (const std::filesystem::path& rStaleCacheRoute : staleCacheRoutes)
		{
			std::filesystem::remove_all(rStaleCacheRoute);
			LOG(kDefault, kDebug, "Removed stale Gaea cache route: \"{}\"", rStaleCacheRoute);
		}
	};
	PruneStaleCacheRoutes(cacheIslandFolder);
	PruneStaleCacheRoutes(GetIslandDiagnosticsPath(rIslandFolder));

	IslandBakeContext context
	{
		.rIslandFolder = rIslandFolder,
		.rCacheIslandFolder = cacheIslandFolder,
		.rArchetypeFile = archetypeFile,
		.rIslandJsonFile = islandJsonFile,
		.rIslandJsonFingerprint = islandJsonFingerprint,
		.rDimensions = dimensions,
		.iSeed = iSeed,
		.iTexturePixels = iTexturePixels,
	};
	for (const RouteSubdivision* pRoute : routes)
	{
		BakeRoute(context, *pRoute);
	}
}

std::string VerifiedIslandJsonFingerprint(const IslandBakeContext& rContext)
{
	std::string fingerprint = gpFileManager->mpInputFingerprintCache->Get(rContext.rIslandJsonFile, InputFingerprintMode::kTextCrLf);
	if (fingerprint != rContext.rIslandJsonFingerprint)
	{
		throw std::runtime_error(std::format("Island configuration \"{}\" changed after parsing", rContext.rIslandJsonFile));
	}
	return fingerprint;
}


std::filesystem::path GetIslandCachePath(const std::filesystem::path& rSourcePath)
{
	return gpFileManager->mGaeaCacheDirectory / IslandRelativePath(rSourcePath);
}

std::filesystem::path GetIslandDiagnosticsPath(const std::filesystem::path& rSourcePath)
{
	return gpFileManager->mGaeaCacheDirectory / "Diagnostics" / IslandRelativePath(rSourcePath);
}

BakedDimensions ReadBakedDimensions(const std::filesystem::path& rLeafFolder)
{
	std::filesystem::path bakedJsonFile = rLeafFolder / kpcBakedDimensionsFile;
	std::ifstream bakedStream(bakedJsonFile);
	nlohmann::json bakedJson = nlohmann::json::parse(bakedStream);
	bakedStream.close();

	return BakedDimensions
	{
		.fWidthMeters = bakedJson.at("widthMeters").get<float>(),
		.fHeightMeters = bakedJson.at("heightMeters").get<float>(),
		.fElevationMeters = bakedJson.at("elevationMeters").get<float>(),
		.iCropX = bakedJson.at("cropX").get<int64_t>(),
		.iCropY = bakedJson.at("cropY").get<int64_t>(),
		.iCropWidth = bakedJson.at("cropWidth").get<int64_t>(),
		.iCropHeight = bakedJson.at("cropHeight").get<int64_t>(),
		.iFullTexturePixels = bakedJson.at("fullTexturePixels").get<int64_t>(),
	};
}

std::string GetBakedDimensionsFingerprint(const std::filesystem::path& rLeafFolder)
{
	gpFileManager->mpInputFingerprintCache->Pin(rLeafFolder / kpcBakedDimensionsFile);
	BakedDimensions dimensions = ReadBakedDimensions(rLeafFolder);
	nlohmann::json dimensionsJson;
	dimensionsJson["widthMeters"] = dimensions.fWidthMeters;
	dimensionsJson["heightMeters"] = dimensions.fHeightMeters;
	dimensionsJson["elevationMeters"] = dimensions.fElevationMeters;
	dimensionsJson["cropX"] = dimensions.iCropX;
	dimensionsJson["cropY"] = dimensions.iCropY;
	dimensionsJson["cropWidth"] = dimensions.iCropWidth;
	dimensionsJson["cropHeight"] = dimensions.iCropHeight;
	dimensionsJson["fullTexturePixels"] = dimensions.iFullTexturePixels;
	std::string canonical = dimensionsJson.dump();
	common::Sha256Hasher hasher;
	hasher.Update(std::as_writable_bytes(std::span(canonical)));
	std::array<uint8_t, 32> digest {};
	if (!hasher.Finish(digest))
	{
		throw std::runtime_error("Unable to hash baked island dimensions");
	}
	std::string fingerprint;
	for (uint8_t uiByte : digest)
	{
		fingerprint += std::format("{:02x}", uiByte);
	}
	return fingerprint;
}

UnscaledIslandLeaf LoadUnscaledIslandLeaf(const std::filesystem::path& rLeafFolder)
{
	BakedDimensions baked = ReadBakedDimensions(rLeafFolder);
	if (baked.iFullTexturePixels <= 0 || !std::in_range<int32_t>(baked.iFullTexturePixels) || baked.iCropX < 0 || baked.iCropY < 0
	 || baked.iCropWidth < 2 * kiElevationDivisor || baked.iCropHeight < 2 * kiElevationDivisor || !std::in_range<int32_t>(baked.iCropWidth)
	 || !std::in_range<int32_t>(baked.iCropHeight) || baked.iCropWidth % kiElevationDivisor != 0
	 || baked.iCropHeight % kiElevationDivisor != 0 || baked.iCropX > std::numeric_limits<int64_t>::max() - baked.iCropWidth
	 || baked.iCropY > std::numeric_limits<int64_t>::max() - baked.iCropHeight || baked.iCropX + baked.iCropWidth > baked.iFullTexturePixels
	 || baked.iCropY + baked.iCropHeight > baked.iFullTexturePixels)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid crop dimensions: crop ({},{} + {}x{}) in full texture {}.", rLeafFolder, baked.iCropX, baked.iCropY, baked.iCropWidth, baked.iCropHeight, baked.iFullTexturePixels));
	}
	if (!std::isfinite(baked.fWidthMeters) || baked.fWidthMeters <= 0.0f || !std::isfinite(baked.fHeightMeters)
	 || baked.fHeightMeters <= 0.0f || !std::isfinite(baked.fElevationMeters) || baked.fElevationMeters <= 0.0f)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid world dimensions: {}x{} m footprint, {} m elevation.", rLeafFolder, baked.fWidthMeters, baked.fHeightMeters, baked.fElevationMeters));
	}

	int64_t iCropPixelCount = baked.iCropWidth * baked.iCropHeight;
	if (iCropPixelCount > std::numeric_limits<int64_t>::max() / 4)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" crop dimensions are too large for texture pixels.", rLeafFolder));
	}

	int64_t iElevationWidth = baked.iCropWidth / kiElevationDivisor;
	int64_t iElevationHeight = baked.iCropHeight / kiElevationDivisor;
	// The leaf's share of the route picture on each axis: integer ceiling, rounded up to a multiple of 4.
	int64_t iThumbnailWidth = common::RoundUp<int64_t, 4>((baked.iCropWidth * common::kiIslandThumbnailRouteSize + baked.iFullTexturePixels - 1) / baked.iFullTexturePixels);
	int64_t iThumbnailHeight = common::RoundUp<int64_t, 4>((baked.iCropHeight * common::kiIslandThumbnailRouteSize + baked.iFullTexturePixels - 1) / baked.iFullTexturePixels);
	if (iElevationWidth < iThumbnailWidth || iElevationHeight < iThumbnailHeight)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" heightmap {}x{} is smaller than its {}x{} thumbnail.", rLeafFolder, iElevationWidth, iElevationHeight, iThumbnailWidth, iThumbnailHeight));
	}
	float fMetersPerTexelX = baked.fWidthMeters / static_cast<float>(iElevationWidth);
	float fMetersPerTexelY = baked.fHeightMeters / static_cast<float>(iElevationHeight);
	float fPitchTolerance = 1.0e-5f * std::max(fMetersPerTexelX, fMetersPerTexelY);
	if (!std::isfinite(fMetersPerTexelX) || fMetersPerTexelX <= 0.0f || !std::isfinite(fMetersPerTexelY) || fMetersPerTexelY <= 0.0f
	 || std::abs(fMetersPerTexelX - fMetersPerTexelY) > fPitchTolerance)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has invalid or unequal texel pitch: {}x{} m/texel.", rLeafFolder, fMetersPerTexelX, fMetersPerTexelY));
	}

	int64_t iElevationPixelCount = iElevationWidth * iElevationHeight;
	int64_t iElevationBytes = iElevationPixelCount * static_cast<int64_t>(sizeof(float));
	std::filesystem::path elevationFile = rLeafFolder / "Elevation.r32";
	std::ifstream rawStream(elevationFile, std::ios::in | std::ios::binary);
	if (!rawStream)
	{
		throw std::runtime_error(std::format("Failed to open island elevation file \"{}\".", elevationFile));
	}
	uintmax_t uiActualElevationBytes = std::filesystem::file_size(elevationFile);
	if (std::cmp_not_equal(uiActualElevationBytes, iElevationBytes))
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" elevation file is {} bytes; expected {} bytes for {}x{} float32.", elevationFile, uiActualElevationBytes, iElevationBytes, iElevationWidth, iElevationHeight));
	}

	std::vector<float> elevationMeters(static_cast<size_t>(iElevationPixelCount));
	if (!rawStream.read(reinterpret_cast<char*>(elevationMeters.data()), static_cast<std::streamsize>(iElevationBytes)) || rawStream.gcount() != static_cast<std::streamsize>(iElevationBytes))
	{
		throw std::runtime_error(std::format("Failed to read complete island elevation file \"{}\".", elevationFile));
	}
	for (const auto& [i, rfSample] : std::views::enumerate(std::as_const(elevationMeters)))
	{
		if (!std::isfinite(rfSample))
		{
			throw std::runtime_error(std::format("Island leaf \"{}\" elevation sample {} at texel ({}, {}) is not finite.", elevationFile, rfSample, i % iElevationWidth, i / iElevationWidth));
		}
	}

	return UnscaledIslandLeaf
	{
		.baked = baked,
		.iElevationWidth = iElevationWidth,
		.iElevationHeight = iElevationHeight,
		.iThumbnailWidth = iThumbnailWidth,
		.iThumbnailHeight = iThumbnailHeight,
		.fMetersPerTexelX = fMetersPerTexelX,
		.fMetersPerTexelY = fMetersPerTexelY,
		.elevationMeters = std::move(elevationMeters),
	};
}

void ValidateDistinctTriangleVertices(std::span<const uint32_t> indices, std::string_view sourceLabel, const std::filesystem::path& rMeshFile)
{
	int64_t iIndexCount = std::ssize(indices);
	ASSERT(iIndexCount % 3 == 0);
	for (int64_t i = 0; i < iIndexCount; i += 3)
	{
		uint32_t uiA = indices[static_cast<size_t>(i + 0)];
		uint32_t uiB = indices[static_cast<size_t>(i + 1)];
		uint32_t uiC = indices[static_cast<size_t>(i + 2)];
		if (uiA == uiB || uiB == uiC || uiC == uiA)
		{
			throw std::runtime_error(std::format("{} \"{}\" triangle {} repeats a vertex ({}, {}, {}).", sourceLabel, rMeshFile, i / 3, uiA, uiB, uiC));
		}
	}
}

static ProcessedMesh ReadProcessedMeshData(const std::filesystem::path& rLeafFolder)
{
	std::filesystem::path meshFile = rLeafFolder / "MeshProcessed.bin";
	std::ifstream meshStream(meshFile, std::ios::binary);
	if (!meshStream)
	{
		throw std::runtime_error(std::format("Failed to open processed mesh file \"{}\".", meshFile));
	}

	static constexpr int64_t kiMeshHeaderBytes = static_cast<int64_t>(sizeof(int32_t)) * 2;
	uintmax_t uiMeshFileBytes = std::filesystem::file_size(meshFile);

	int32_t iMeshVertexCount = 0;
	int32_t iMeshIndexCount = 0;
	if (!meshStream.read(reinterpret_cast<char*>(&iMeshVertexCount), sizeof(iMeshVertexCount))
	 || meshStream.gcount() != static_cast<std::streamsize>(sizeof(iMeshVertexCount))
	 || !meshStream.read(reinterpret_cast<char*>(&iMeshIndexCount), sizeof(iMeshIndexCount))
	 || meshStream.gcount() != static_cast<std::streamsize>(sizeof(iMeshIndexCount)))
	{
		throw std::runtime_error(std::format("Failed to read the processed mesh header from \"{}\".", meshFile));
	}
	if (iMeshVertexCount < 0 || iMeshIndexCount < 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares negative counts (vertices {}, indices {}).", meshFile, iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshVertexCount == 0 || iMeshIndexCount == 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares empty mesh data (vertices {}, indices {}).", meshFile, iMeshVertexCount, iMeshIndexCount));
	}
	if (iMeshIndexCount % 3 != 0)
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" declares {} indices, which does not form complete triangles.", meshFile, iMeshIndexCount));
	}

	int64_t iVertexCount = iMeshVertexCount;
	int64_t iIndexCount = iMeshIndexCount;
	int64_t iPositionElementCount = iVertexCount * 3;
	int64_t iPositionBytes = iPositionElementCount * static_cast<int64_t>(sizeof(float));
	int64_t iIndexBytes = iIndexCount * static_cast<int64_t>(sizeof(uint32_t));
	int64_t iExpectedFileBytes = kiMeshHeaderBytes + iPositionBytes + iIndexBytes;
	if (std::cmp_not_equal(uiMeshFileBytes, iExpectedFileBytes))
	{
		throw std::runtime_error(std::format("Processed mesh file \"{}\" is {} bytes; expected {} bytes for {} vertices and {} indices.", meshFile, uiMeshFileBytes, iExpectedFileBytes, iMeshVertexCount, iMeshIndexCount));
	}

	ProcessedMesh mesh;
	mesh.positionsXYZ.resize(static_cast<size_t>(iPositionElementCount));
	mesh.indices.resize(static_cast<size_t>(iIndexCount));
	if (!meshStream.read(reinterpret_cast<char*>(mesh.positionsXYZ.data()), static_cast<std::streamsize>(iPositionBytes)) || meshStream.gcount() != static_cast<std::streamsize>(iPositionBytes))
	{
		throw std::runtime_error(std::format("Failed to read processed mesh positions from \"{}\".", meshFile));
	}
	if (!meshStream.read(reinterpret_cast<char*>(mesh.indices.data()), static_cast<std::streamsize>(iIndexBytes)) || meshStream.gcount() != static_cast<std::streamsize>(iIndexBytes))
	{
		throw std::runtime_error(std::format("Failed to read processed mesh indices from \"{}\".", meshFile));
	}
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		const float* pfPosition = mesh.positionsXYZ.data() + i * 3;
		if (!std::isfinite(pfPosition[0]) || !std::isfinite(pfPosition[1]) || !std::isfinite(pfPosition[2]))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" vertex {} has a non-finite position ({}, {}, {}).", meshFile, i, pfPosition[0], pfPosition[1], pfPosition[2]));
		}
	}
	for (const auto& [i, ruiIndex] : std::views::enumerate(std::as_const(mesh.indices)))
	{
		if (std::cmp_greater_equal(ruiIndex, iVertexCount))
		{
			throw std::runtime_error(std::format("Processed mesh file \"{}\" index {} references vertex {}, but the vertex count is {}.", meshFile, i, ruiIndex, iVertexCount));
		}
	}
	ValidateDistinctTriangleVertices(mesh.indices, "Processed mesh file", meshFile);
	return mesh;
}

ProcessedMesh BuildPostBeachProcessedMesh(const std::filesystem::path& rLeafFolder, std::span<const float> unscaledHeightmap, int64_t iElevationWidth, int64_t iElevationHeight, float fWidthMeters, float fHeightMeters)
{
	std::filesystem::path meshFile = rLeafFolder / "MeshProcessed.bin";
	ProcessedMesh mesh = ReadProcessedMeshData(rLeafFolder);
	int64_t iVertexCount = std::ssize(mesh.positionsXYZ) / 3;
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		float fX = mesh.positionsXYZ.at(static_cast<size_t>(i * 3));
		float fY = mesh.positionsXYZ.at(static_cast<size_t>(i * 3 + 1));
		float fU = std::clamp(0.5f + fX / fWidthMeters, 0.0f, 1.0f);
		float fV = std::clamp(0.5f - fY / fHeightMeters, 0.0f, 1.0f);
		float fSampleX = fU * static_cast<float>(iElevationWidth) - 0.5f;
		float fSampleY = fV * static_cast<float>(iElevationHeight) - 0.5f;
		mesh.positionsXYZ.at(static_cast<size_t>(i * 3 + 2)) = SampleFieldBilinear(unscaledHeightmap, iElevationWidth, iElevationHeight, fSampleX, fSampleY);
	}

	SubdivisionConfig subdivisionConfig
	{
		.fBandMinimumMeters = common::kfUnderwaterMaskThresholdMeters - 0.25f,
		.fBandMaximumMeters = 0.5f,
		.fMaximumEdgeMeters = 1.5f,
		.iMaximumDepth = 8,
	};
	int64_t iDepthCapHits = 0;
	SubdivideBeachBand(meshFile, mesh.positionsXYZ, mesh.indices, subdivisionConfig, iDepthCapHits);
	if (iDepthCapHits > 0)
	{
		LOG(kDefault, kWarning, "Mesh \"{}\": post-beach subdivision hit depth cap ({}) on {} triangle(s)", meshFile, subdivisionConfig.iMaximumDepth, iDepthCapHits);
	}
	return mesh;
}

std::vector<XMFLOAT2> BuildIslandValidAreaHull(const std::filesystem::path& rLeafFolder, std::span<const float> heightmapData, int64_t iWidth, int64_t iHeight, float fFootprintXMeters, float fFootprintYMeters)
{
	auto PixelToLocal = [&](int64_t iX, int64_t iY)
	{
		float fLocalX = (static_cast<float>(iX) / static_cast<float>(iWidth - 1) - 0.5f) * fFootprintXMeters;
		float fLocalY = (0.5f - static_cast<float>(iY) / static_cast<float>(iHeight - 1)) * fFootprintYMeters;
		return XMFLOAT2(fLocalX, fLocalY);
	};

	// Exact grid collinearity check keeps diagonal degenerate pixel sets from passing at one scale
	// and failing at another due to float rounding in PixelToLocal.
	int64_t iAnchorCount = 0;
	int64_t iFirstX = 0;
	int64_t iFirstY = 0;
	int64_t iSecondX = 0;
	int64_t iSecondY = 0;
	auto TrackGridCollinearity = [&](int64_t iX, int64_t iY)
	{
		if (iAnchorCount == 3)
		{
			return;
		}
		if (iAnchorCount == 0)
		{
			iFirstX = iX;
			iFirstY = iY;
			iAnchorCount = 1;
		}
		else if (iAnchorCount == 1)
		{
			iSecondX = iX;
			iSecondY = iY;
			iAnchorCount = 2;
		}
		else if ((iX - iFirstX) * (iSecondY - iFirstY) != (iY - iFirstY) * (iSecondX - iFirstX))
		{
			iAnchorCount = 3;
		}
	};

	// Per heightmap row keep only the leftmost and rightmost qualifying pixel: any interior same-row
	// pixel is a convex combination of its two extremes, so candidates stay O(H) rather than O(W*H).
	std::vector<XMFLOAT2> candidates;
	candidates.reserve(static_cast<size_t>(iHeight) * 2);
	for (int64_t i = 0; i < iHeight; ++i)
	{
		int64_t iLeft = -1;
		int64_t iRight = -1;
		for (int64_t j = 0; j < iWidth; ++j)
		{
			if (heightmapData[static_cast<size_t>(i) * static_cast<size_t>(iWidth) + static_cast<size_t>(j)] >= common::kfUnderwaterMaskThresholdMeters)
			{
				if (iLeft < 0)
				{
					iLeft = j;
				}
				iRight = j;
			}
		}
		if (iLeft < 0)
		{
			continue;
		}
		TrackGridCollinearity(iLeft, i);
		candidates.push_back(PixelToLocal(iLeft, i));
		if (iRight != iLeft)
		{
			TrackGridCollinearity(iRight, i);
			candidates.push_back(PixelToLocal(iRight, i));
		}
	}

	if (iAnchorCount < 3)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has fewer than 3 non-collinear valid-area pixels; at least 3 hull vertices are required.", rLeafFolder));
	}

	std::vector<XMFLOAT2> hull = common::BuildConvexHull(candidates);
	if (std::ssize(hull) < 3)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" has a valid-area hull with {} vertices; at least 3 are required.", rLeafFolder, std::ssize(hull)));
	}
	return hull;
}

int64_t ValidateIslandTextureInflatedByteSize(const std::filesystem::path& rFile, VkFormat vkFormat, int64_t iWidth, int64_t iHeight, int64_t iMipCount)
{
	int64_t iInflatedSize = common::ComputeImageByteSize(vkFormat, iWidth, iHeight, iMipCount, 1, 1);
	if (!std::in_range<uLong>(iInflatedSize) || compressBound(static_cast<uLong>(iInflatedSize)) == std::numeric_limits<uLong>::max())
	{
		throw std::runtime_error(std::format("Island texture \"{}\" inflates to {} bytes, beyond zlib's size range.", rFile, iInflatedSize));
	}
	return iInflatedSize;
}

IslandChunkPayloadSizes ComputeValidatedIslandChunkPayloadSizes(const std::filesystem::path& rLeafFolder, int64_t iHeightmapWidth, int64_t iHeightmapHeight, int64_t iMeshVertexCount, int64_t iMeshIndexCount, int64_t iThumbnailWidth, int64_t iThumbnailHeight, int64_t iValidAreaVertexCount)
{
	IslandChunkPayloadSizes sizes
	{
		.iHeightmapBytes = iHeightmapWidth * iHeightmapHeight * 2 * static_cast<int64_t>(sizeof(uint16_t)),
		.iMeshPositionBytes = iMeshVertexCount * 2 * static_cast<int64_t>(sizeof(float)),
		.iMeshIndexBytes = iMeshIndexCount * static_cast<int64_t>(sizeof(uint32_t)),
		.iThumbnailDimensionBytes = 2 * static_cast<int64_t>(sizeof(int32_t)),
		.iThumbnailPixelBytes = iThumbnailWidth * iThumbnailHeight * 4,
		.iValidAreaBytes = iValidAreaVertexCount * 2 * static_cast<int64_t>(sizeof(float)),
	};
	sizes.iTotalBytes = sizes.iHeightmapBytes + sizes.iMeshPositionBytes + sizes.iMeshIndexBytes + sizes.iThumbnailDimensionBytes + sizes.iThumbnailPixelBytes + sizes.iValidAreaBytes;
	if (sizes.iTotalBytes > LZ4_MAX_INPUT_SIZE)
	{
		throw std::runtime_error(std::format("Island leaf \"{}\" chunk payload is {} bytes; LZ4 accepts at most {} bytes.", rLeafFolder, sizes.iTotalBytes, LZ4_MAX_INPUT_SIZE));
	}
	return sizes;
}

void BakeIslandIntermediates()
{
	ResetPublishedIslandBakes();
	std::vector<std::filesystem::path> islandFolders;
	for (const std::filesystem::path& rInputDirectory : gpFileManager->mpInputDirectories)
	{
		std::filesystem::path islandsRoot = rInputDirectory / "Islands";
		if (!std::filesystem::exists(islandsRoot))
		{
			continue;
		}

		for (const std::filesystem::directory_entry& rEntry : std::filesystem::directory_iterator(islandsRoot))
		{
			if (!rEntry.is_directory())
			{
				continue;
			}

			if (std::filesystem::exists(rEntry.path() / "Island.json"))
			{
				islandFolders.push_back(rEntry.path());
			}
			else
			{
				// An island folder without Island.json is a deleted island: its generated route
				// folders must go here, before ExportIsland / ExportTexture discovery claims their
				// leaves and packs chunks for an island that no longer exists. The island folder
				// itself stays — an empty directory claims nothing.
				RemoveNonRouteSubFolders(rEntry.path(), {});
			}
		}
	}

	if (islandFolders.empty())
	{
		return;
	}

	std::sort(islandFolders.begin(), islandFolders.end());

	for (const std::filesystem::path& rIslandFolder : islandFolders)
	{
		BakeOne(rIslandFolder);
	}
}
