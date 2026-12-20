#include "File/PackChunks.h"

#include "Graphics/Camera.h"
#include "ModelViewerApplication.h"

namespace game
{

std::filesystem::path FindExecutableCheckout()
{
	std::wstring executable(32'768, L'\0');
	int64_t iLength = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
	if (iLength == 0 || std::cmp_equal(iLength, executable.size()))
	{
		throw std::runtime_error("Cannot resolve ModelViewer executable path");
	}
	executable.resize(static_cast<std::size_t>(iLength));
	std::filesystem::path path = std::filesystem::canonical(std::filesystem::path(executable).parent_path());
	while (true)
	{
		std::filesystem::path gitPath = path / ".git";
		if (std::filesystem::is_regular_file(gitPath) || std::filesystem::is_directory(gitPath))
		{
			return path;
		}
		if (path == path.parent_path())
		{
			throw std::runtime_error("ModelViewer executable is outside a checkout");
		}
		path = path.parent_path();
	}
}

// Visits the rest position of every drawn index in draw order, so each consecutive triple is one drawn triangle.
template <typename VISITOR>
static void ForEachRestPosition(const ModelViewerApplication::Preview& rPreview, VISITOR&& rVisitor)
{
	const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunks = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
	const engine::EagerChunk& rScene = rChunks.at(rPreview.crc);
	const common::SceneHeader& rSceneHeader = rScene.pHeader->sceneHeader;
	const engine::EagerChunk& rModel = rChunks.at(rSceneHeader.modelCrc);
	const common::ModelHeader& rModelHeader = rModel.pHeader->modelHeader;
	int64_t iIndexSize = common::ModelHeader::UsesU16Indices(rModelHeader.iVertexCount) ? sizeof(uint16_t) : sizeof(uint32_t);
	if (!(rModel.pHeader->flags & common::ChunkFlags::kModel) || !std::in_range<uint32_t>(rModelHeader.iIndexCount) || rModelHeader.iVertexCount <= 0 || std::cmp_not_equal(rModelHeader.iStride, sizeof(common::ModelVertex)))
	{
		throw std::ios_base::failure("ModelViewer model layout");
	}
	int64_t iVerticesOffset = common::ModelHeader::VerticesOffset(rModelHeader.iIndexCount, iIndexSize);
	if (iVerticesOffset > rModel.iDataSize || rModelHeader.iVertexCount > (rModel.iDataSize - iVerticesOffset) / rModelHeader.iStride)
	{
		throw std::ios_base::failure("ModelViewer model extent");
	}
	int64_t iStartsOffset = common::SceneHeader::IndexStartsOffset(rSceneHeader.uiTextureCount);
	if (iStartsOffset + rSceneHeader.uiMaterialCount * static_cast<int64_t>(sizeof(uint32_t)) > rScene.iDataSize)
	{
		throw std::ios_base::failure("ModelViewer material extent");
	}
	const uint32_t* puiStarts = reinterpret_cast<const uint32_t*>(rScene.pData + iStartsOffset);
	for (int64_t i = 0; std::cmp_less(i, rSceneHeader.uiMaterialCount); ++i)
	{
		int64_t iEnd = std::cmp_equal(i + 1, rSceneHeader.uiMaterialCount) ? rModelHeader.iIndexCount : puiStarts[i + 1];
		if (std::cmp_greater(puiStarts[i], iEnd) || iEnd > rModelHeader.iIndexCount)
		{
			throw std::ios_base::failure("ModelViewer material indices");
		}
		for (int64_t j = puiStarts[i]; j < iEnd; ++j)
		{
			uint32_t uiIndex = std::cmp_equal(iIndexSize, sizeof(uint16_t)) ? reinterpret_cast<const uint16_t*>(rModel.pData)[j] : reinterpret_cast<const uint32_t*>(rModel.pData)[j];
			if (std::cmp_greater_equal(uiIndex, rModelHeader.iVertexCount))
			{
				throw std::ios_base::failure("ModelViewer vertex index");
			}
			common::ModelVertex vertex;
			std::memcpy(&vertex, rModel.pData + iVerticesOffset + uiIndex * rModelHeader.iStride, sizeof(vertex));
			XMVECTOR vecPosition = XMVectorSetW(XMLoadFloat3(&vertex.f3Pos), 1.0f);
			if (rSceneHeader.bHasAnimation)
			{
				const common::MeshData& rMesh = rPreview.meshData.at(i);
				if (rMesh.uiJointCount > 0)
				{
					float pfJoints[] = {vertex.f4Joint0.x, vertex.f4Joint0.y, vertex.f4Joint0.z, vertex.f4Joint0.w};
					float pfWeights[] = {vertex.f4Weight0.x, vertex.f4Weight0.y, vertex.f4Weight0.z, vertex.f4Weight0.w};
					XMVECTOR pVecRows[3] = {XMVectorZero(), XMVectorZero(), XMVectorZero()};
					for (int64_t k = 0; k < 4; ++k)
					{
						if (!std::isfinite(pfWeights[k]))
						{
							throw std::ios_base::failure("ModelViewer vertex skin");
						}
						if (pfWeights[k] == 0.0f)
						{
							continue;
						}
						if (!std::isfinite(pfJoints[k]) || pfJoints[k] < 0.0f || pfJoints[k] >= rMesh.uiJointCount || std::floor(pfJoints[k]) != pfJoints[k])
						{
							throw std::ios_base::failure("ModelViewer vertex skin");
						}
						const common::JointMatrix& rJoint = rPreview.jointMatrices.at(rMesh.uiJointMatrixOffset + static_cast<uint32_t>(pfJoints[k]));
						for (int64_t iRow = 0; iRow < 3; ++iRow)
						{
							pVecRows[iRow] = XMVectorAdd(pVecRows[iRow], XMVectorScale(XMLoadFloat4(&rJoint.pf4Rows[iRow]), pfWeights[k]));
						}
					}
					// Compact joint rows store translation in w; restore the row-vector translation row.
					XMMATRIX matSkin(XMVectorSetW(pVecRows[0], 0.0f), XMVectorSetW(pVecRows[1], 0.0f), XMVectorSetW(pVecRows[2], 0.0f), XMVectorSet(XMVectorGetW(pVecRows[0]), XMVectorGetW(pVecRows[1]), XMVectorGetW(pVecRows[2]), 1.0f));
					vecPosition = XMVector4Transform(vecPosition, matSkin);
				}
				vecPosition = XMVector4Transform(vecPosition, XMLoadFloat4x4(&rMesh.matrix));
			}
			if (XMVector3IsNaN(vecPosition) || XMVector3IsInfinite(vecPosition))
			{
				throw std::ios_base::failure("ModelViewer bounds position");
			}
			rVisitor(vecPosition);
		}
	}
}

void GetAlignedPreviewBounds(const ModelViewerApplication& rApplication, FXMMATRIX matAlignment, XMFLOAT3A& rf3Center, float& rfRadius)
{
	const ModelViewerApplication::Preview& rPreview = rApplication.mPreviews.at(rApplication.miSelected);
	XMStoreFloat3A(&rf3Center, XMVector3TransformCoord(XMLoadFloat3A(&rPreview.f3Center), matAlignment));
	float fMaximumScale = std::max({XMVectorGetX(XMVector3Length(matAlignment.r[0])), XMVectorGetX(XMVector3Length(matAlignment.r[1])), XMVectorGetX(XMVector3Length(matAlignment.r[2]))});
	rfRadius = rPreview.fRadius * fMaximumScale;
}

void ValidateModelAlignment(ModelViewerApplication& rApplication)
{
	rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kMetadataValid, false);
	rApplication.mModelAlignmentError.clear();
	for (const XMFLOAT3A* pf3Value : {&rApplication.mf3ModelScale, &rApplication.mf3ModelRotation, &rApplication.mf3ModelOffset})
	{
		if (!std::isfinite(pf3Value->x) || !std::isfinite(pf3Value->y) || !std::isfinite(pf3Value->z))
		{
			rApplication.mModelAlignmentError = "Alignment components must be finite";
			return;
		}
	}
	if (rApplication.mf3ModelScale.x <= 0.0f || rApplication.mf3ModelScale.y <= 0.0f || rApplication.mf3ModelScale.z <= 0.0f)
	{
		rApplication.mModelAlignmentError = "Scale XYZ must be positive";
		return;
	}
	common::ModelHeader modelHeader
	{
		.f3RotationRadians = {XMConvertToRadians(rApplication.mf3ModelRotation.x), XMConvertToRadians(rApplication.mf3ModelRotation.y), XMConvertToRadians(rApplication.mf3ModelRotation.z)},
		.f3Scale = rApplication.mf3ModelScale,
		.f3Offset = rApplication.mf3ModelOffset,
	};
	XMMATRIX matAlignment = common::GetModelAlignment(modelHeader);
	XMVECTOR vecDeterminant;
	XMMATRIX matNormal = XMMatrixTranspose(XMMatrixInverse(&vecDeterminant, matAlignment));
	float fDeterminant = XMVectorGetX(vecDeterminant);
	if (XMMatrixIsNaN(matAlignment) || XMMatrixIsInfinite(matAlignment) || XMMatrixIsNaN(matNormal) || XMMatrixIsInfinite(matNormal) || !std::isfinite(fDeterminant) || fDeterminant == 0.0f)
	{
		rApplication.mModelAlignmentError = "Derived alignment and normal matrix must be finite and invertible";
		return;
	}
	XMFLOAT3A f3Center {};
	float fRadius = 0.0f;
	GetAlignedPreviewBounds(rApplication, matAlignment, f3Center, fRadius);
	if (!std::isfinite(f3Center.x) || !std::isfinite(f3Center.y) || !std::isfinite(f3Center.z) || !std::isfinite(fRadius) || fRadius <= 0.0f)
	{
		rApplication.mModelAlignmentError = "Derived preview bounds must be finite with a positive radius";
		return;
	}
	rApplication.mMatModelAlignment = matAlignment;
	rApplication.miFittedSelection = -1;
	rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kMetadataValid);
}

void LoadModelMetadata(ModelViewerApplication& rApplication)
{
	// Heap: selection loads checkout paths, JSON and status strings.
	ScopedSuppressAllocationTracking suppress;
	rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kMetadataLoaded, false);
	rApplication.mf3ModelScale = {1.0f, 1.0f, 1.0f};
	rApplication.mf3ModelRotation = {};
	rApplication.mf3ModelOffset = {};
	rApplication.meModelHitboxLevel = common::ModelHitboxLevel::kSphere;
	rApplication.mfOutlineOffset = common::ModelMetadata {}.fOutlineOffsetMeters;
	rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kNavigationObstacle, false);
	rApplication.mOutlineVertices.clear();
	rApplication.mModelOutlineError.clear();
	rApplication.mHardpoints.clear();
	rApplication.meSelectedHardpointKind = common::ModelHardpointKind::kMissileTube;
	rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kResetHardpointTab);
	ValidateModelAlignment(rApplication);
	rApplication.mModelMetadataPath.clear();
	try
	{
		std::filesystem::path checkoutPath = FindExecutableCheckout();
		const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunks = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
		const common::SceneHeader& rScene = rChunks.at(rApplication.mPreviews.at(rApplication.miSelected).crc).pHeader->sceneHeader;
		std::filesystem::path sourceRelativePath(rChunks.at(rScene.modelCrc).pHeader->pcPath);
		sourceRelativePath.replace_extension();
		int64_t iMatches = 0;
		std::filesystem::path sourcePath;
		std::filesystem::path project = gDataSets.pActive == nullptr ? std::filesystem::path(kDefaultDataProject) : gDataSets.pActive->projectName;
		for (const std::filesystem::path& rData : {checkoutPath / "Engine/Data", checkoutPath / "Projects" / project / "Data"})
		{
			std::filesystem::path candidatePath = rData / sourceRelativePath;
			if (std::filesystem::is_regular_file(candidatePath))
			{
				++iMatches;
				sourcePath = candidatePath;
			}
		}
		if (iMatches != 1)
		{
			throw std::runtime_error(std::format("Expected one source for {} under {}; found {}", sourceRelativePath.string(), checkoutPath.string(), iMatches));
		}
		rApplication.mModelMetadataPath = sourcePath;
		rApplication.mModelMetadataPath += ".model.json";
		if (std::filesystem::exists(rApplication.mModelMetadataPath))
		{
			common::ModelMetadata metadata = common::ReadModelMetadata(rApplication.mModelMetadataPath);
			rApplication.mf3ModelScale = metadata.f3Scale;
			rApplication.mf3ModelRotation = metadata.f3RotationDegrees;
			rApplication.mf3ModelOffset = metadata.f3Offset;
			rApplication.meModelHitboxLevel = metadata.eHitboxLevel;
			rApplication.mfOutlineOffset = metadata.fOutlineOffsetMeters;
			rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kNavigationObstacle, metadata.bNavigationObstacle);
			rApplication.mHardpoints = std::move(metadata.hardpoints);
			ValidateModelAlignment(rApplication);
			if (!(rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataValid))
			{
				throw std::runtime_error(rApplication.mModelAlignmentError);
			}
			rApplication.mModelMetadataStatus = "Loaded source metadata";
		}
		else
		{
			rApplication.mModelMetadataStatus = "No sidecar: identity defaults; Save creates source metadata";
		}
		rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kMetadataLoaded);
	}
	catch (const std::exception& rException)
	{
		rApplication.mf3ModelScale = {1.0f, 1.0f, 1.0f};
		rApplication.mf3ModelRotation = {};
		rApplication.mf3ModelOffset = {};
		rApplication.meModelHitboxLevel = common::ModelHitboxLevel::kSphere;
		rApplication.mfOutlineOffset = common::ModelMetadata {}.fOutlineOffsetMeters;
		rApplication.mFlags.Set(ModelViewerApplication::ViewerFlags::kNavigationObstacle, false);
		rApplication.mHardpoints.clear();
		ValidateModelAlignment(rApplication);
		rApplication.mModelMetadataStatus = std::format("Load failed: {}", rException.what());
	}
	UpdateModelOutline(rApplication);
}

const common::ModelOutline& GetSelectedModelOutline(const ModelViewerApplication& rApplication)
{
	const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunkMap = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
	const common::SceneHeader& rSceneHeader = rChunkMap.at(rApplication.mPreviews.at(rApplication.miSelected).crc).pHeader->sceneHeader;
	const engine::EagerChunk& rModelChunk = rChunkMap.at(rSceneHeader.modelCrc);
	return *reinterpret_cast<const common::ModelOutline*>(rModelChunk.pData + common::ModelHeader::OutlineOffset(rModelChunk.pHeader->iSize));
}

void UpdateModelOutline(ModelViewerApplication& rApplication)
{
	const common::ModelOutline& rOutline = GetSelectedModelOutline(rApplication);
	// A pack that is not kOutline holds the convex hull in its outline array, so a preview from it would look real.
	if (rOutline.eHitboxLevel != common::ModelHitboxLevel::kOutline)
	{
		return;
	}
	ASSERT(rOutline.iOutlineVertexCount >= 3 && rOutline.iOutlineVertexCount <= common::kiModelOutlineVertexMaximum);
	std::vector<XMFLOAT2> vertices = common::OffsetPolygon(std::span<const XMFLOAT2>(rOutline.pf2OutlineVertices, static_cast<size_t>(rOutline.iOutlineVertexCount)), rApplication.mfOutlineOffset - rOutline.fOutlineOffsetMeters, common::kfModelOutlineSimplifyEpsilonMeters);
	if (std::ssize(vertices) < 3 || std::ssize(vertices) > common::kiModelOutlineVertexMaximum)
	{
		rApplication.mModelOutlineError = std::format("Outline has {} vertices; it needs 3 to {}", std::ssize(vertices), common::kiModelOutlineVertexMaximum);
		return;
	}
	if (!common::PointInPolygon({0.0f, 0.0f}, vertices))
	{
		rApplication.mModelOutlineError = "Outline does not contain the model origin";
		return;
	}
	rApplication.mOutlineVertices = std::move(vertices);
	rApplication.mModelOutlineError.clear();
}

void SaveModelMetadata(ModelViewerApplication& rApplication)
{
	// Heap: explicit source Save formats and writes the sidecar.
	ScopedSuppressAllocationTracking suppress;
	// The tracked sidecars' layout: fixed key order, tab indentation and shortest round-trip floats.
	std::string content = std::format("{{\n\t\"version\": 7,\n\t\"rotationDegrees\": [{}, {}, {}],\n\t\"scale\": [{}, {}, {}],\n\t\"offset\": [{}, {}, {}],\n\t\"hitbox\": \"{}\",\n\t\"outlineOffset\": {},\n\t\"navigationObstacle\": {},\n\t\"hardpoints\": [", rApplication.mf3ModelRotation.x, rApplication.mf3ModelRotation.y, rApplication.mf3ModelRotation.z, rApplication.mf3ModelScale.x, rApplication.mf3ModelScale.y, rApplication.mf3ModelScale.z, rApplication.mf3ModelOffset.x, rApplication.mf3ModelOffset.y, rApplication.mf3ModelOffset.z, common::kpcModelHitboxLevelNames[static_cast<size_t>(rApplication.meModelHitboxLevel)], rApplication.mfOutlineOffset, rApplication.mFlags & ModelViewerApplication::ViewerFlags::kNavigationObstacle);
	for (const auto& [i, rHardpoint] : std::views::enumerate(std::as_const(rApplication.mHardpoints)))
	{
		std::format_to(std::back_inserter(content), "{}\n\t\t{{\"kind\": \"{}\", \"position\": [{}, {}, {}], \"direction\": [{}, {}, {}]}}", i == 0 ? "" : ",", common::kpcModelHardpointKindNames[static_cast<size_t>(rHardpoint.eKind)], rHardpoint.f3Position.x, rHardpoint.f3Position.y, rHardpoint.f3Position.z, rHardpoint.f3Direction.x, rHardpoint.f3Direction.y, rHardpoint.f3Direction.z);
	}
	content += rApplication.mHardpoints.empty() ? "]\n}\n" : "\n\t]\n}\n";
	std::filesystem::path stagingPath = rApplication.mModelMetadataPath;
	stagingPath += ".tmp";
	std::ofstream stream(stagingPath, std::ios::binary);
	stream.write(content.data(), std::ssize(content));
	stream.close();
	std::error_code errorCode;
	if (!stream.fail())
	{
		std::filesystem::rename(stagingPath, rApplication.mModelMetadataPath, errorCode);
	}
	if (stream.fail() || errorCode)
	{
		std::error_code removeErrorCode;
		std::filesystem::remove(stagingPath, removeErrorCode);
		rApplication.mModelMetadataStatus = std::format("Save failed: {}", errorCode ? common::ErrorMessage(errorCode) : "cannot write staging file");
		return;
	}
	rApplication.mModelMetadataStatus = "Saved source metadata. Game packs update on the next data build.";
}

void PreparePreview(ModelViewerApplication::Preview& rPreview)
{
	const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunks = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
	const engine::EagerChunk& rScene = rChunks.at(rPreview.crc);
	const common::SceneHeader& rSceneHeader = rScene.pHeader->sceneHeader;
	if (std::cmp_greater(rSceneHeader.uiTextureCount, common::SceneHeader::kiMaxTextures) || std::cmp_greater(rSceneHeader.uiMaterialCount, common::SceneHeader::kiMaxMaterials))
	{
		throw std::ios_base::failure("ModelViewer scene counts");
	}
	if (rSceneHeader.bHasAnimation)
	{
		const engine::AnimationData& rAnimation = engine::gAnimationDataMap.at(rPreview.crc);
		auto matrices = common::gpThreadLocal->mWorkbuffer.PushBuffer<XMMATRIX*>(rAnimation.mHeader.skeleton.uiNodeCount * static_cast<int64_t>(sizeof(XMMATRIX)));
		for (int64_t i = 0; std::cmp_less(i, rAnimation.mHeader.skeleton.uiNodeCount); ++i)
		{
			int64_t iParent = rAnimation.mpNodes[i].iParentIndex;
			matrices.mpData[i] = iParent < 0 ? rAnimation.mpBindPoseLocalMatrices[i] : rAnimation.mpBindPoseLocalMatrices[i] * matrices.mpData[iParent];
		}
		rPreview.meshData.resize(rSceneHeader.uiMaterialCount);
		rPreview.jointMatrices.resize(rAnimation.miJointsPerInstance);
		int64_t iJointOffset = 0;
		for (int64_t i = 0; std::cmp_less(i, rSceneHeader.uiMaterialCount); ++i)
		{
			rAnimation.EvaluateMaterial(i, matrices.mpData, &rPreview.meshData.at(i), rPreview.jointMatrices.data(), iJointOffset);
			iJointOffset += rPreview.meshData.at(i).uiJointCount;
		}
	}
	XMVECTOR vecMin = XMVectorReplicate(std::numeric_limits<float>::max());
	XMVECTOR vecMax = XMVectorReplicate(-std::numeric_limits<float>::max());
	int64_t iDrawnVertices = 0;
	ForEachRestPosition(rPreview, [&vecMin, &vecMax, &iDrawnVertices](FXMVECTOR vecPosition)
	{
		vecMin = XMVectorMin(vecMin, vecPosition);
		vecMax = XMVectorMax(vecMax, vecPosition);
		++iDrawnVertices;
	});
	XMVECTOR vecCenter = XMVectorScale(XMVectorAdd(vecMin, vecMax), 0.5f);
	XMStoreFloat3A(&rPreview.f3Center, vecCenter);
	rPreview.fRadius = XMVectorGetX(XMVector3Length(XMVectorSubtract(vecMax, vecCenter)));
	if (iDrawnVertices == 0 || !std::isfinite(rPreview.fRadius) || rPreview.fRadius <= 0.0f)
	{
		throw std::ios_base::failure("ModelViewer empty bounds");
	}
	LOG(kGraphics, kInfo, "ModelViewer rest preview {}: materials {}, joints {}, center ({}, {}, {}), radius {}", rPreview.pcPath, rSceneHeader.uiMaterialCount, std::ssize(rPreview.jointMatrices), rPreview.f3Center.x, rPreview.f3Center.y, rPreview.f3Center.z, rPreview.fRadius);
}

void PickHardpoint(ModelViewerApplication& rApplication)
{
	const ImGuiViewport* pViewport = ImGui::GetMainViewport();
	const Camera* pCamera = static_cast<const Camera*>(engine::gpCamera);
	const ModelViewerApplication::Preview& rPreview = rApplication.mPreviews.at(rApplication.miSelected);
	XMMATRIX matWorld = rApplication.mMatModelAlignment;
	const ImVec2& rMousePosition = ImGui::GetIO().MousePos;
	XMVECTOR vecOrigin = XMVector3Unproject(XMVectorSet(rMousePosition.x, rMousePosition.y, 0.0f, 1.0f), pViewport->Pos.x, pViewport->Pos.y, pViewport->Size.x, pViewport->Size.y, 0.0f, 1.0f, pCamera->mMatModelPerspective, pCamera->mMatModelView, matWorld);
	XMVECTOR vecFar = XMVector3Unproject(XMVectorSet(rMousePosition.x, rMousePosition.y, 1.0f, 1.0f), pViewport->Pos.x, pViewport->Pos.y, pViewport->Size.x, pViewport->Size.y, 0.0f, 1.0f, pCamera->mMatModelPerspective, pCamera->mMatModelView, matWorld);
	XMVECTOR vecDirection = XMVector3Normalize(XMVectorSubtract(vecFar, vecOrigin));
	XMVECTOR pVecTriangle[3] {};
	int64_t iCorner = 0;
	float fNearestDistance = std::numeric_limits<float>::max();
	XMVECTOR vecNearestCross = XMVectorZero();
	ForEachRestPosition(rPreview, [&](FXMVECTOR vecPosition)
	{
		pVecTriangle[iCorner] = vecPosition;
		iCorner = (iCorner + 1) % 3;
		if (iCorner != 0)
		{
			return;
		}
		// Counter-clockwise winding is the front face the kCullBack model pipelines draw.
		XMVECTOR vecCross = XMVector3Cross(XMVectorSubtract(pVecTriangle[1], pVecTriangle[0]), XMVectorSubtract(pVecTriangle[2], pVecTriangle[0]));
		float fDistance = 0.0f;
		if (XMVectorGetX(XMVector3Dot(vecCross, vecDirection)) < 0.0f && TriangleTests::Intersects(vecOrigin, vecDirection, pVecTriangle[0], pVecTriangle[1], pVecTriangle[2], fDistance) && fDistance < fNearestDistance)
		{
			fNearestDistance = fDistance;
			vecNearestCross = vecCross;
		}
	});
	if (fNearestDistance == std::numeric_limits<float>::max())
	{
		return;
	}
	common::ModelHardpoint& rHardpoint = rApplication.mHardpoints.emplace_back();
	rHardpoint.eKind = rApplication.meSelectedHardpointKind;
	XMStoreFloat3A(&rHardpoint.f3Position, XMVectorMultiplyAdd(XMVectorReplicate(fNearestDistance), vecDirection, vecOrigin));
	XMStoreFloat3A(&rHardpoint.f3Direction, XMVector3Normalize(vecNearestCross));
	if (rApplication.mFlags & ModelViewerApplication::ViewerFlags::kMetadataLoaded)
	{
		rApplication.mModelMetadataStatus = "Unsaved source edits";
	}
}

} // namespace game
