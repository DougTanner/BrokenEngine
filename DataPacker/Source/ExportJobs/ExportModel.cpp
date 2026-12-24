#include "ExportModel.h"

#include "FileManager.h"
#include "SourceReadValidation.h"


constexpr const char* kpcContext = "ExportModel::ReadModelFile";

static std::filesystem::path GetModelMetadataPath(const std::filesystem::path& rModelPath)
{
	std::filesystem::path metadataPath = rModelPath;
	metadataPath.replace_extension();
	metadataPath += ".model.json";
	return metadataPath;
}


std::optional<common::ChunkFlags_t> ExportModel::Handles(const std::filesystem::directory_entry& rDirectoryEntry)
{
	return rDirectoryEntry.path().extension() == ".MODEL" ? std::optional<common::ChunkFlags_t>(common::ChunkFlags::kModel) : std::nullopt;
}

bool ExportModel::CheckDirty(const std::filesystem::path& rPackFile)
{
	bool bDirty = ExportJob::CheckDirty(rPackFile);
	sContentKeys.insert_or_assign(mInputPath.native(), mContentKey);
	return bDirty;
}

void ExportModel::SetAlignment(common::ModelHeader& rModelHeader, const common::ModelMetadata& rMetadata)
{
	rModelHeader.f3RotationRadians = XMFLOAT3(XMConvertToRadians(rMetadata.f3RotationDegrees.x), XMConvertToRadians(rMetadata.f3RotationDegrees.y), XMConvertToRadians(rMetadata.f3RotationDegrees.z));
	rModelHeader.f3Scale = rMetadata.f3Scale;
	rModelHeader.f3Offset = rMetadata.f3Offset;
}

ExportModel::ModelFile ExportModel::ReadModelFile(const std::filesystem::path& rModelPath)
{
	ModelFile modelFile;
	std::vector<uint32_t> materialIndexPositions;

	size_t uiMaterialCount = 0;
	size_t uiIndexCount = 0;
	size_t uiVertexCount = 0;

	int64_t iFileSize = SourceFileSize(rModelPath, kpcContext);
	std::fstream fileStream(rModelPath, std::ios::in | std::ios::binary);
	if (!fileStream)
	{
		throw std::runtime_error("ExportModel::ReadModelFile failed to open source file");
	}
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), 0, sizeof(uiMaterialCount), kpcContext);
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(&uiMaterialCount), sizeof(uiMaterialCount)), kpcContext);

	if (!std::in_range<int64_t>(uiMaterialCount))
	{
		throw std::runtime_error("ExportModel::ReadModelFile material count is not representable");
	}
	int64_t iMaterialCountValue = static_cast<int64_t>(uiMaterialCount);
	uintmax_t uiMaterialIndexBytes = MultiplySourceBytes(static_cast<uintmax_t>(iMaterialCountValue), sizeof(uint32_t), kpcContext);
	uintmax_t uiMaterialInfoBytes = MultiplySourceBytes(static_cast<uintmax_t>(iMaterialCountValue), sizeof(common::MaterialInfo), kpcContext);
	int64_t iFileOffset = sizeof(uiMaterialCount);
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iFileOffset), uiMaterialIndexBytes, kpcContext);
	iFileOffset = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iFileOffset), uiMaterialIndexBytes, kpcContext));
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iFileOffset), uiMaterialInfoBytes, kpcContext);
	materialIndexPositions.resize(uiMaterialCount);
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(materialIndexPositions.data()), static_cast<size_t>(uiMaterialIndexBytes)), kpcContext);
	// Skip past material info data (not needed for model export)
	SkipSourceBytes(fileStream, uiMaterialInfoBytes, kpcContext);
	iFileOffset = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iFileOffset), uiMaterialInfoBytes, kpcContext));
	int64_t iCountsBytes = static_cast<int64_t>(AddSourceBytes(sizeof(uiIndexCount), sizeof(uiVertexCount), kpcContext));
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iFileOffset), static_cast<uintmax_t>(iCountsBytes), kpcContext);
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(&uiIndexCount), sizeof(uiIndexCount)), kpcContext);
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(&uiVertexCount), sizeof(uiVertexCount)), kpcContext);
	iFileOffset = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iFileOffset), static_cast<uintmax_t>(iCountsBytes), kpcContext));

	if (!std::in_range<int64_t>(uiVertexCount))
	{
		throw std::runtime_error("ExportModel::ReadModelFile vertex count is not representable");
	}
	bool bUsesU16Indices = common::ModelHeader::UsesU16Indices(static_cast<int64_t>(uiVertexCount));
	int64_t iIndexElementSize = bUsesU16Indices ? sizeof(uint16_t) : sizeof(uint32_t);
	if (!std::in_range<int64_t>(uiIndexCount))
	{
		throw std::runtime_error("ExportModel::ReadModelFile index count is not representable");
	}
	uintmax_t uiIndexBytes = MultiplySourceBytes(static_cast<uintmax_t>(uiIndexCount), static_cast<size_t>(iIndexElementSize), kpcContext);
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iFileOffset), uiIndexBytes, kpcContext);
	int64_t iVertexOffset = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iFileOffset), uiIndexBytes, kpcContext));
	uintmax_t uiVertexBytes = MultiplySourceBytes(static_cast<uintmax_t>(uiVertexCount), sizeof(common::ModelVertex), kpcContext);
	RequireSourceExtent(static_cast<uintmax_t>(iFileSize), static_cast<uintmax_t>(iVertexOffset), uiVertexBytes, kpcContext);
	int64_t iPositionOffset = static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iVertexOffset), uiVertexBytes, kpcContext));
	uintmax_t uiPositionBytes = MultiplySourceBytes(static_cast<uintmax_t>(uiVertexCount), sizeof(XMFLOAT3), kpcContext);
	// ExportScene::WriteModelFile appends the position section only for an animated scene
	bool bHasPositions = iFileSize == static_cast<int64_t>(AddSourceBytes(static_cast<uintmax_t>(iPositionOffset), uiPositionBytes, kpcContext));
	if (iFileSize != iPositionOffset && !bHasPositions)
	{
		throw std::runtime_error("ExportModel::ReadModelFile source file has trailing data");
	}
	if (bUsesU16Indices)
	{
		modelFile.indices16.resize(uiIndexCount);
		ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(modelFile.indices16.data()), static_cast<size_t>(uiIndexBytes)), kpcContext);
	}
	else
	{
		modelFile.indices32.resize(uiIndexCount);
		ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(modelFile.indices32.data()), static_cast<size_t>(uiIndexBytes)), kpcContext);
	}
	// Trust boundary: a decoded index at or past the vertex count would read outside the packed vertex
	// buffer at draw time, and the runtime validates only counts and byte extents.
	for (int64_t i = 0; i < static_cast<int64_t>(uiIndexCount); ++i)
	{
		int64_t iIndex = static_cast<int64_t>(bUsesU16Indices ? modelFile.indices16.at(static_cast<size_t>(i)) : modelFile.indices32.at(static_cast<size_t>(i)));
		if (iIndex >= static_cast<int64_t>(uiVertexCount))
		{
			throw std::runtime_error("ExportModel::ReadModelFile index is out of range");
		}
	}
	modelFile.vertices.resize(static_cast<size_t>(uiVertexBytes));
	ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(modelFile.vertices.data()), static_cast<size_t>(uiVertexBytes)), kpcContext);
	if (bHasPositions)
	{
		modelFile.positions.resize(uiVertexCount);
		ReadSourceBytes(fileStream, std::span<char>(reinterpret_cast<char*>(modelFile.positions.data()), static_cast<size_t>(uiPositionBytes)), kpcContext);
	}
	fileStream.close();
	return modelFile;
}

// Default-pose positions are aligned in the same authored alignment used to render the model.
ExportModel::AlignedPositions ExportModel::AlignPositions(const ModelFile& rModelFile, const common::ModelHeader& rModelHeader)
{
	XMMATRIX matAlignment = common::GetModelAlignment(rModelHeader);
	int64_t iVertexCount = std::ssize(rModelFile.vertices) / static_cast<int64_t>(sizeof(common::ModelVertex));
	const common::ModelVertex* pVertices = reinterpret_cast<const common::ModelVertex*>(rModelFile.vertices.data());
	AlignedPositions alignedPositions {.topDown = std::vector<XMFLOAT2>(static_cast<size_t>(iVertexCount)), .fMinimumZ = std::numeric_limits<float>::max(), .fMaximumZ = std::numeric_limits<float>::lowest()};
	for (int64_t i = 0; i < iVertexCount; ++i)
	{
		const XMFLOAT3& rf3DefaultPose = rModelFile.positions.empty() ? pVertices[i].f3Pos : rModelFile.positions.at(static_cast<size_t>(i));
		XMFLOAT3A f3Position {};
		XMStoreFloat3A(&f3Position, XMVector3Transform(XMLoadFloat3(&rf3DefaultPose), matAlignment));
		if (!std::isfinite(f3Position.x) || !std::isfinite(f3Position.y) || !std::isfinite(f3Position.z))
		{
			throw std::runtime_error("ExportModel::AlignPositions aligned vertex position is not finite");
		}
		alignedPositions.topDown.at(static_cast<size_t>(i)) = {f3Position.x, f3Position.y};
		alignedPositions.fMinimumZ = std::min(alignedPositions.fMinimumZ, f3Position.z);
		alignedPositions.fMaximumZ = std::max(alignedPositions.fMaximumZ, f3Position.z);
	}
	return alignedPositions;
}

common::ModelOutline ExportModel::BuildHull(const ModelFile& rModelFile, const common::ModelHeader& rModelHeader)
{
	AlignedPositions alignedPositions = AlignPositions(rModelFile, rModelHeader);
	common::ModelOutline outline {};
	outline.fMinimumZ = alignedPositions.fMinimumZ;
	outline.fMaximumZ = alignedPositions.fMaximumZ;
	std::vector<XMFLOAT2> hull = common::BuildConvexHull(alignedPositions.topDown);
	if (std::ssize(hull) < 3 || std::ssize(hull) > common::kiModelOutlineVertexMaximum)
	{
		throw std::runtime_error(std::format("ExportModel::BuildHull hull has {} vertices; it needs 3 to {}", std::ssize(hull), common::kiModelOutlineVertexMaximum));
	}
	if (!common::IsPolygonStrictlyConvexCcw(hull))
	{
		throw std::runtime_error("ExportModel::BuildHull hull is not strictly convex and counter-clockwise");
	}
	std::copy(hull.begin(), hull.end(), outline.pf2HullVertices);
	outline.iHullVertexCount = static_cast<int32_t>(std::ssize(hull));
	return outline;
}

void ExportModel::Export()
{
	common::ModelHeader modelHeader {};
	uint32_t uiNavigationObstacle = 0;
	std::vector<common::ModelHardpoint> hardpoints;
	std::filesystem::path metadataPath = GetModelMetadataPath(mInputPath);
	if (std::filesystem::exists(metadataPath))
	{
		gpFileManager->mpInputFingerprintCache->RequirePinned(metadataPath);
		common::ModelMetadata metadata = common::ReadModelMetadata(common::ReadModelMetadataJson(metadataPath), metadataPath);
		SetAlignment(modelHeader, metadata);
		uiNavigationObstacle = metadata.bNavigationObstacle ? 1ui32 : 0ui32;
		int64_t iMissileTubeCount = std::ranges::count(metadata.hardpoints, common::ModelHardpointKind::kMissileTube, &common::ModelHardpoint::eKind);
		int64_t iFighterLaunchBayCount = std::ssize(metadata.hardpoints) - iMissileTubeCount;
		modelHeader.uiMissileTubeCount = static_cast<uint32_t>(iMissileTubeCount);
		modelHeader.uiFighterLaunchBayCount = static_cast<uint32_t>(iFighterLaunchBayCount);
		hardpoints = std::move(metadata.hardpoints);
		// The packed sections hold missile tubes then fighter launch bays, each kind in authored order.
		std::ranges::stable_partition(hardpoints, [](common::ModelHardpointKind eKind)
		{
			return eKind == common::ModelHardpointKind::kMissileTube;
		}, &common::ModelHardpoint::eKind);
	}

	int64_t iStride = sizeof(common::ModelVertex);
	ModelFile modelFile = ReadModelFile(mInputPath);
	int64_t iIndexCount = std::ssize(modelFile.indices16) + std::ssize(modelFile.indices32);
	int64_t iVertexBytes = std::ssize(modelFile.vertices);

	XMMATRIX matAlignment = common::GetModelAlignment(modelHeader);
	std::vector<common::PackedModelHardpoint> packedHardpoints;
	packedHardpoints.reserve(static_cast<size_t>(std::ssize(hardpoints)));
	for (const common::ModelHardpoint& rHardpoint : hardpoints)
	{
		common::PackedModelHardpoint& rPackedHardpoint = packedHardpoints.emplace_back();
		XMStoreFloat3(&rPackedHardpoint.f3Position, XMVector3Transform(XMLoadFloat3A(&rHardpoint.f3Position), matAlignment));
		XMStoreFloat3(&rPackedHardpoint.f3Direction, XMVector3TransformNormal(XMLoadFloat3A(&rHardpoint.f3Direction), matAlignment));
		if (!std::isfinite(rPackedHardpoint.f3Position.x) || !std::isfinite(rPackedHardpoint.f3Position.y)
		 || !std::isfinite(rPackedHardpoint.f3Position.z) || !std::isfinite(rPackedHardpoint.f3Direction.x)
		 || !std::isfinite(rPackedHardpoint.f3Direction.y) || !std::isfinite(rPackedHardpoint.f3Direction.z)
		 || (rPackedHardpoint.f3Direction.x == 0.0f && rPackedHardpoint.f3Direction.y == 0.0f && rPackedHardpoint.f3Direction.z == 0.0f))
		{
			throw std::runtime_error("ExportModel::Export aligned hardpoint must be finite with nonzero direction");
		}
	}
	common::ModelOutline outline = BuildHull(modelFile, modelHeader);
	outline.uiNavigationObstacle = uiNavigationObstacle;

	int64_t iIndicesSize = std::ssize(modelFile.indices16) > 0 ? common::ModelHeader::VerticesOffset(iIndexCount, sizeof(uint16_t)) : common::ModelHeader::VerticesOffset(iIndexCount, sizeof(uint32_t));
	int64_t iDataSize = iIndicesSize + iVertexBytes;
	ASSERT(iDataSize <= std::numeric_limits<int64_t>::max() - common::kiChunkDataOffset - (common::kiAlignmentBytes - 1) - static_cast<int64_t>(sizeof(common::ModelOutline)));
	auto [pHeader, dataSpan] = AllocateHeaderAndData(iDataSize);
	modelHeader.iIndexCount = iIndexCount;
	modelHeader.iVertexCount = iVertexBytes / iStride;
	modelHeader.iStride = iStride;
	pHeader->modelHeader = modelHeader;
	if (std::ssize(modelFile.indices16) > 0)
	{
		std::memcpy(dataSpan.data(), modelFile.indices16.data(), common::VectorByteSize(modelFile.indices16));
	}
	else
	{
		std::memcpy(dataSpan.data(), modelFile.indices32.data(), common::VectorByteSize(modelFile.indices32));
	}
	std::memcpy(dataSpan.data() + iIndicesSize, modelFile.vertices.data(), common::VectorByteSize(modelFile.vertices));

	// The resize below invalidates pHeader and dataSpan.
	int64_t iOutlineOffset = common::kiChunkDataOffset + common::ModelHeader::OutlineOffset(iDataSize);
	int64_t iHardpointsOffset = common::kiChunkDataOffset + common::ModelHeader::MissileTubesOffset(iDataSize);
	int64_t iHardpointBytes = common::VectorByteSize(packedHardpoints);
	mHeaderAndData.resize(static_cast<size_t>(iHardpointsOffset + iHardpointBytes));
	std::memcpy(mHeaderAndData.data() + iOutlineOffset, &outline, sizeof(outline));
	if (!packedHardpoints.empty())
	{
		std::memcpy(mHeaderAndData.data() + iHardpointsOffset, packedHardpoints.data(), static_cast<size_t>(iHardpointBytes));
	}
}

static common::ModelOutline ChunkOutline(std::span<const std::byte> headerAndData)
{
	int64_t iChunkSize = reinterpret_cast<const common::ChunkHeader*>(headerAndData.data())->iSize;
	common::ModelOutline outline {};
	std::memcpy(&outline, headerAndData.data() + common::kiChunkDataOffset + common::ModelHeader::OutlineOffset(iChunkSize), sizeof(outline));
	return outline;
}

float ExportModel::HullReach() const
{
	common::ModelOutline outline = ChunkOutline(mHeaderAndData);
	return common::HullRadius(std::span<const XMFLOAT2>(outline.pf2HullVertices, static_cast<size_t>(outline.iHullVertexCount)));
}

float ExportModel::HullBottom() const
{
	return ChunkOutline(mHeaderAndData).fMinimumZ;
}

std::string ExportModel::InputFingerprint(const std::filesystem::path& rModelPath)
{
	std::filesystem::path metadataPath = GetModelMetadataPath(rModelPath);
	nlohmann::json fingerprint;
	fingerprint["model"] = gpFileManager->mpInputFingerprintCache->Get(rModelPath);
	fingerprint["metadata"] = std::filesystem::exists(metadataPath) ? nlohmann::json(gpFileManager->mpInputFingerprintCache->Get(metadataPath)) : nlohmann::json();
	return fingerprint.dump();
}

std::string ExportModel::GetInputFingerprint() const
{
	return InputFingerprint(mInputPath);
}
