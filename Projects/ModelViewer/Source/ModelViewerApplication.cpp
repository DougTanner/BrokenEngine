#include "ModelViewerApplication.h"

#include "File/PackChunks.h"
#include "Frame/TerrainCollisionUtils.h"
#include "Ui/Screens/TweaksScreen/TweaksScreen.h"

#include "Graphics/Camera.h"
#include "Profile/ProfileRows.h"
#include "Game.h"

namespace game
{

constexpr int64_t kiDynamicBufferInitialCapacity = 1;
constexpr float kfFlightRadius = 1.5f;

bool ModelViewerApplication::WorldVisible() const
{
	return (mFlags & ViewerFlags::kFlying) || mbWorldBackground;
}

void ModelViewerApplication::ResetDisplayTime()
{
	mDisplayTimer.Reset();
	engine::gpGraphics->mRenderFrameTimer.Reset();
	engine::gpProfileManager->DiscardSkippedFrameSamples();
}

void ModelViewerApplication::ToggleFlight()
{
	mFlags.Set(ViewerFlags::kFlying, !(mFlags & ViewerFlags::kFlying));
	if (mFlags & ViewerFlags::kFlying)
	{
		// Each flight starts at the engine's initial zoom, as a new TestGame client does.
		engine::gpCamera->RestoreFraming(engine::CameraBase::kfCameraFramingInitial);
		engine::gpCamera->mbZooming = false;
	}
	miDragButton = -1;
	ResetDisplayTime();
}

void ModelViewerApplication::SetFlight(bool bEnabled)
{
	if ((mFlags & ViewerFlags::kFlying) != bEnabled)
	{
		ToggleFlight();
	}
}

void ModelViewerApplication::PoseCheckView(FXMVECTOR vecNoseDirection)
{
	SetFlight(true);
	ResetFlight();
	mFlightBody.vecDirection = vecNoseDirection;
	engine::gpCamera->RestoreFraming(kfFramingMinimum);
	// Shadows refresh only every few frames and the texel grids contract gradually, so the next frame would otherwise
	// show those of the previous pose and zoom.
	engine::gpCamera->mfShadowTexelFraming = 0.0f;
	engine::gpCamera->mfLightingTexelFraming = 0.0f;
	engine::gbObjectShadowsReset = true;
	engine::gbShadowTemporalReset = true;
}

void ModelViewerApplication::TogglePause()
{
	mFlags.Toggle(ViewerFlags::kPaused);
}

void ModelViewerApplication::SelectModel(int64_t iStep)
{
	int64_t iSelection = miSelected + iStep;
	if (iSelection < 0 || iSelection >= std::ssize(mPreviews))
	{
		return;
	}

	if (iStep == 0)
	{
		return;
	}
	miSelected = iSelection;
	miSelectedAnimation = -1;
	mAnimationTime = 0s;
	mFlags.Set(ViewerFlags::kPlaying, false);
	engine::gpCamera->mModelSunRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	LoadModelMetadata(*this);
}

ModelViewerApplication::ModelViewerApplication()
: common::Singleton<ModelViewerApplication>(gpModelViewerApplication, this)
{
	mSeedRandomEngine.TimeSeed();
	// Strict comparison over the CRC-sorted list keeps the lowest CRC on a tie.
	float fTallestHeight = -std::numeric_limits<float>::infinity();
	for (common::crc_t islandCrc : engine::gpIslandTerrain->mIslandCrcsSorted)
	{
		float fPeakHeight = engine::gpIslandTerrain->mIslands.at(islandCrc).fPeakHeightMeters;
		if (fPeakHeight > fTallestHeight)
		{
			fTallestHeight = fPeakHeight;
			mTallestIslandCrc = islandCrc;
		}
	}
	GenerateIslands();
	mRenderInterpolates.emplace_back();
	mActiveCoordinates.push_back(engine::kOriginCoordinate);
	engine::LoadAnimationDataFromEagerChunks();
	const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunks = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
	for (const auto& [rCrc, rChunk] : rChunks)
	{
		if (!(rChunk.pHeader->flags & common::ChunkFlags::kScene))
		{
			continue;
		}
		if (rChunk.pHeader->sceneHeader.uiMaterialCount == 0)
		{
			continue;
		}
		Preview& rPreview = mPreviews.emplace_back();
		rPreview.crc = rCrc;
		rPreview.pcPath = rChunk.pHeader->pcPath;
	}
	std::sort(mPreviews.begin(), mPreviews.end(), [](const Preview& rLeft, const Preview& rRight)
	{
		return std::strcmp(rLeft.pcPath, rRight.pcPath) < 0;
	});
	if (!engine::gLaunchOptions.scenePath.empty())
	{
		auto it = std::find_if(mPreviews.begin(), mPreviews.end(), [](const Preview& rPreview)
		{
			return engine::gLaunchOptions.scenePath == rPreview.pcPath;
		});
		if (it == mPreviews.end())
		{
			throw std::runtime_error(std::format("ModelViewer packed scene not found: {}", engine::gLaunchOptions.scenePath));
		}
		miSelected = std::distance(mPreviews.begin(), it);
	}
	for (Preview& rPreview : mPreviews)
	{
		PreparePreview(rPreview);
	}
	if (!mPreviews.empty())
	{
		LoadModelMetadata(*this);
	}
	SelectLightingPreset(*this, 0);
}

void ModelViewerApplication::GenerateIslands()
{
	// Heap: island generation builds placement and hull vectors on seed changes.
	ScopedSuppressAllocationTracking suppress;
	// Steps the seed forward until the cell's centred placements hold the tallest template. It ends by probability, not
	// guarantee: no seed is certain to centre the tallest template in the cell.
	while (true)
	{
		engine::GenerateIslandChain(mIslandSeed, mIslandCell.islands);
		std::span<const engine::IslandPlacement> centredIslands = engine::CentredIslands(mIslandCell.islands);
		if (std::ranges::contains(centredIslands, mTallestIslandCrc, &engine::IslandPlacement::islandCrc))
		{
			break;
		}
		mIslandSeed = engine::GridCoord::FromKey(mIslandSeed.ToKey() + 1);
	}
	engine::gpIslandTerrain->BuildElevationGrid(mIslandCell.islands, mIslandCell.elevationGrid);
	const XMFLOAT2& rf2Island = mIslandCell.islands.at(0).f2WorldPosition;
	float fBestScore = std::numeric_limits<float>::max();
	for (float fY = -engine::kfCellHalfHeight; fY < engine::kfCellHalfHeight; fY += 8.0f)
	{
		for (float fX = -engine::kfCellHalfWidth; fX < engine::kfCellHalfWidth; fX += 8.0f)
		{
			XMVECTOR vecCandidate = XMVectorSet(fX, fY, kfBaseHeightMeters, 1.0f);
			if (!DiscClear(vecCandidate, 0.0f))
			{
				continue;
			}
			float fDistance = std::hypot(fX - rf2Island.x, fY - rf2Island.y);
			float fScore = std::abs(fDistance - 140.0f);
			if (fScore < fBestScore)
			{
				fBestScore = fScore;
				mVecWaterAnchor = vecCandidate;
			}
		}
	}
	if (fBestScore == std::numeric_limits<float>::max())
	{
		throw std::runtime_error("ModelViewer generated cell has no clear-water flight anchor");
	}
	ResetFlight();
}

bool ModelViewerApplication::DiscClear(FXMVECTOR vecPosition, float fHeight) const
{
	if (!common::IsInsideHex(vecPosition, engine::kCellDirections, kfFlightRadius + 0.01f))
	{
		return false;
	}
	engine::NavData navigation;
	engine::DiscTerrainResult result = engine::ResolveDiscAgainstTerrain(mIslandCell, navigation, vecPosition, vecPosition, kfFlightRadius, fHeight, false);
	return !(result.flags & engine::DiscTerrainFlags::kStartOverlap);
}

void ModelViewerApplication::ResetFlight()
{
	mFlightBody = {.vecPosition = mVecWaterAnchor};
	SelectDestination();
	mDisplayTimer.Reset();
}

void ModelViewerApplication::SelectDestination()
{
	// Random is inclusive, so size - 1 draws any centred placement.
	int64_t iPlacement = common::Random(std::ssize(engine::CentredIslands(mIslandCell.islands)) - 1, mSeedRandomEngine);
	const engine::IslandPlacement& rPlacement = mIslandCell.islands.at(iPlacement);
	const engine::IslandTemplate& rTemplate = engine::gpIslandTerrain->mIslands.at(rPlacement.islandCrc);
	float fLocalX = -0.5f * rTemplate.fQuadFootprintX + common::Random(rTemplate.fQuadFootprintX, mSeedRandomEngine);
	float fLocalY = -0.5f * rTemplate.fQuadFootprintY + common::Random(rTemplate.fQuadFootprintY, mSeedRandomEngine);
	XMFLOAT2 f2Destination = engine::IslandTerrain::IslandLocalToCellPosition(rPlacement, XMFLOAT2 {fLocalX, fLocalY});
	XMVECTOR vecDestination = XMVectorSet(f2Destination.x, f2Destination.y, kfBaseHeightMeters, 1.0f);
	// A blocked draw targets the body's own clear position, so the body keeps moving and the arrival test draws again
	// when it next passes.
	mFlightBody.vecDestination = DiscClear(vecDestination, kfBaseHeightMeters) ? vecDestination : mFlightBody.vecPosition;
}

void ModelViewerApplication::UpdateFlight(float fDeltaTime)
{
	FlightBody& rBody = mFlightBody;
	XMVECTOR vecToDestination = XMVectorSubtract(rBody.vecDestination, rBody.vecPosition);
	if (XMVectorGetX(XMVector3LengthSq(vecToDestination)) < 20.0f * 20.0f)
	{
		SelectDestination();
		vecToDestination = XMVectorSubtract(rBody.vecDestination, rBody.vecPosition);
	}
	if (XMVectorGetX(XMVector3LengthSq(vecToDestination)) > 0.0f)
	{
		// Turning in proportion to the heading error keeps small errors from chattering; gain 6 critically damps the 6/s
		// response and decay.
		float fHeadingError = std::atan2(XMVectorGetZ(XMVector3Cross(rBody.vecDirection, vecToDestination)), XMVectorGetX(XMVector3Dot(rBody.vecDirection, vecToDestination)));
		float fWantedTurn = std::clamp(6.0f * fHeadingError, -4.0f, 4.0f);
		rBody.fDeltaRotation = std::lerp(fWantedTurn, rBody.fDeltaRotation, common::ExponentialDecay(6.0f, fDeltaTime));
	}
	rBody.fDeltaRotation *= common::ExponentialDecay(6.0f, fDeltaTime);
	rBody.vecDirection = common::RotateDirectionAboutZ(rBody.vecDirection, fDeltaTime * rBody.fDeltaRotation);
	rBody.vecVelocity = engine::ApplyMovement<true>(rBody.vecVelocity, rBody.vecDirection, fDeltaTime, 10.0f, 0.25f, 40.0f, 4.0f);
	XMVECTOR vecNext = XMVectorMultiplyAdd(XMVectorReplicate(fDeltaTime), rBody.vecVelocity, rBody.vecPosition);
	// Sweep the disc against the inset cell so every accepted segment stays in the original cell.
	static constexpr common::HexDirections kFlightCell = common::MakeHexDirections(kfCellApothem - kfFlightRadius - 0.01f);
	XMVECTOR vecEdgeNormal = XMVectorZero();
	std::optional<float> optionalExit = common::TraceHexExit(rBody.vecPosition, vecNext, kFlightCell);
	if (optionalExit)
	{
		int64_t iEdge = common::HexExitDirection(vecNext, kFlightCell);
		vecEdgeNormal = XMVectorNegate(XMVector2Normalize(XMLoadFloat2(&kFlightCell.pEntries[iEdge].f2CenterOffset)));
		// The clip point rounds onto or just past the edge. Nudging toward the cell centre clears it, since coordinates
		// within the cell round to under 0.1 mm: at a corner that direction points inward from both edges meeting there,
		// so the point moves inside both. z and w stay zero so the nudge moves neither the height nor W.
		XMVECTOR vecClip = XMVectorLerp(rBody.vecPosition, vecNext, *optionalExit);
		XMVECTOR vecToCenterNormal = XMVectorNegate(XMVector2Normalize(XMVectorSelect(XMVectorZero(), vecClip, g_XMSelect1100)));
		vecNext = XMVectorMultiplyAdd(XMVectorReplicate(0.001f), vecToCenterNormal, vecClip);
	}
	engine::NavData navigation;
	engine::DiscTerrainResult result = engine::ResolveDiscAgainstTerrain(mIslandCell, navigation, rBody.vecPosition, vecNext, kfFlightRadius, kfBaseHeightMeters, false);
	bool bContact = result.flags & engine::DiscTerrainFlags::kContact;
	// Rounding in a contact's push away from the hit square can leave the result just outside the inset, where the next
	// step's exit trace would find no edge; the clear pre-step position stands in for it.
	if (common::IsInsideHex(result.vecPosition, kFlightCell, 0.0f))
	{
		rBody.vecPosition = result.vecPosition;
	}
	// The body stops at a terrain contact before reaching the inset edge, so the contact alone reflects it.
	if (bContact)
	{
		rBody.vecVelocity = XMVector3Reflect(rBody.vecVelocity, result.vecNormal);
		rBody.vecDirection = common::ReflectDirection(rBody.vecDirection, result.vecNormal);
		SelectDestination();
	}
	else if (optionalExit)
	{
		rBody.vecVelocity = XMVector3Reflect(rBody.vecVelocity, vecEdgeNormal);
		rBody.vecDirection = common::ReflectDirection(rBody.vecDirection, vecEdgeNormal);
	}
}

void ModelViewerApplication::CreateGraphicsResources()
{
	for (const Preview& rPreview : mPreviews)
	{
		engine::gpPipelineManager->mDynamicPipelines.CreateModelPipelines(rPreview.crc, rPreview.pcPath, rPreview.crc, kiDynamicBufferInitialCapacity);
	}
}

void FrameInterpolate::GraphicsResources()
{
	gpModelViewerApplication->CreateGraphicsResources();
}

void ModelViewerApplication::RenderModel(int64_t iCommandBuffer)
{
	for (int64_t i = 0; i < std::ssize(mPreviews); ++i)
	{
		const Preview& rPreview = mPreviews.at(i);
		engine::gpPipelineManager->mDynamicPipelines.RenderModelPipelines(rPreview.crc, rPreview.pcPath, iCommandBuffer, kiDynamicBufferInitialCapacity, [&](shaders::ModelLayout* pLayouts) -> int64_t
		{
			if (i != miSelected)
			{
				return 0;
			}
			shaders::ModelLayout& rLayout = pLayouts[0];
			rLayout = {};
			const std::unordered_map<common::crc_t, engine::EagerChunk>& rChunkMap = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
			const common::SceneHeader& rSceneHeader = rChunkMap.at(rPreview.crc).pHeader->sceneHeader;
			const engine::EagerChunk& rModelChunk = rChunkMap.at(rSceneHeader.modelCrc);
			engine::ModelShadowBounds shadowBounds = engine::ComputeModelShadowBounds(rModelChunk);
			XMMATRIX matPackedAlignment = common::GetModelAlignment(rModelChunk.pHeader->modelHeader);
			XMMATRIX matAlignmentDelta = XMMatrixInverse(nullptr, matPackedAlignment) * mMatModelAlignment;
			XMMATRIX matInstanceTransform = XMMatrixIdentity();
			XMVECTOR vecPosition = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
			if (mFlags & ViewerFlags::kFlying)
			{
				XMMATRIX matFlightRotation = XMMatrixRotationX(-0.2f * mFlightBody.fDeltaRotation) * common::RotationMatrixFromDirection(mFlightBody.vecDirection, XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f));
				matInstanceTransform = matFlightRotation * XMMatrixTranslationFromVector(mFlightBody.vecPosition);
				vecPosition = mFlightBody.vecPosition;
				XMStoreFloat4(&rLayout.f4Position, mFlightBody.vecPosition);
			}
			XMMATRIX matTransform = mMatModelAlignment * matInstanceTransform;
			rLayout.f2ShadowWorldXRange = {engine::ComputeModelShadowRange(shadowBounds, matAlignmentDelta * matInstanceTransform, vecPosition)};
			XMStoreFloat3x4(reinterpret_cast<XMFLOAT3X4*>(&rLayout.f3x4Transform[0]), matTransform);
			XMStoreFloat3x4(reinterpret_cast<XMFLOAT3X4*>(&rLayout.f3x4TransformNormal[0]), XMMatrixTranspose(XMMatrixInverse(nullptr, matTransform)));
			if (!rPreview.meshData.empty())
			{
				const engine::AnimationData& rAnimation = engine::gAnimationDataMap.at(rPreview.crc);
				engine::SkinningReservation reservation = rAnimation.ReserveSkinning(iCommandBuffer, 1);
				if (miSelectedAnimation >= 0)
				{
					float fAnimationTime = mAnimationTime.count();
					rAnimation.EvaluateAnimation(miSelectedAnimation, fAnimationTime, std::span(reservation.pMeshData + reservation.iMeshDataBase, static_cast<size_t>(reservation.iMaterialCount)), reservation.pJointMatrices, reservation.iJointBase);
					if (engine::gpGraphics->mOptionalScreenshotRequest.has_value())
					{
						const common::AnimationClip& rClip = rAnimation.mpAnimations[miSelectedAnimation];
						mCapturedFrameMetadata.iAnimationIndex = miSelectedAnimation;
						mCapturedFrameMetadata.pcAnimationName = rClip.pcName;
						mCapturedFrameMetadata.fAnimationTime = fAnimationTime;
						mCapturedFrameMetadata.fAnimationDuration = rClip.fDuration;
					}
				}
				else
				{
					for (int64_t j = 0; j < reservation.iMaterialCount; ++j)
					{
						common::MeshData meshData = rPreview.meshData.at(j);
						meshData.uiJointMatrixOffset += static_cast<uint32_t>(reservation.iJointBase);
						reservation.pMeshData[reservation.iMeshDataBase + j] = meshData;
					}
					std::copy(rPreview.jointMatrices.begin(), rPreview.jointMatrices.end(), reservation.pJointMatrices + reservation.iJointBase);
				}
				rLayout.uiMeshDataBase = static_cast<uint32_t>(reservation.iMeshDataBase);
				rLayout.uiMaterialCount = static_cast<uint32_t>(reservation.iMaterialCount);
			}
			return 1;
		});
		if (i == miSelected && !(mFlags & ViewerFlags::kFlying))
		{
			engine::gpPipelineManager->mDynamicPipelines.mpModelPipelineMaps[engine::kDynamicModelPipelineModelShadow].at(rPreview.crc)->WriteIndirectBuffer(iCommandBuffer, 0);
		}
	}
}

bool ModelViewerApplication::Render()
{
	engine::ScopedCpuProfile scopedCpuProfile(kCpuTimerFrameUpdate);
	bool bDrawOverWorld = !(mFlags & ViewerFlags::kFlying);
	if ((engine::gpGraphics->mFlags & engine::GraphicsFlags::kDrawModelsOverWorld) != bDrawOverWorld)
	{
		engine::gpGraphics->mFlags.Set(engine::GraphicsFlags::kDrawModelsOverWorld, bDrawOverWorld);
		engine::gpGraphics->meDestroyType = std::max(engine::gpGraphics->meDestroyType, engine::DestroyType::kCommandBuffers);
	}
	VkClearColorValue& rVkHdrClearColor = engine::gpGraphics->mHdrVkClearColorValue;
	if (rVkHdrClearColor.float32[0] != mfBackgroundGray)
	{
		// Alpha keeps its initial ungraded marker.
		rVkHdrClearColor.float32[0] = mfBackgroundGray;
		rVkHdrClearColor.float32[1] = mfBackgroundGray;
		rVkHdrClearColor.float32[2] = mfBackgroundGray;
		engine::gpGraphics->meDestroyType = std::max(engine::gpGraphics->meDestroyType, engine::DestroyType::kCommandBuffers);
	}
	engine::gpGraphics->Refresh();
	if (engine::gpGraphics->mbSwapchainRecreateDeferred || engine::gpGraphics->meDestroyType != engine::DestroyType::kNone)
	{
		bool bAcquire = engine::gpGraphics->mbSwapchainRecreateDeferred || engine::gpGraphics->meDestroyType >= engine::DestroyType::kSwapchain;
		engine::gpGraphics->Create();
		ResetDisplayTime();
		if (engine::gpGraphics->mbSwapchainRecreateDeferred)
		{
			engine::gpTextureUploadManager->SignalFrame();
			return false;
		}
		if (bAcquire)
		{
			engine::gpSwapchainManager->AcquireNextImage();
			ResetDisplayTime();
		}
		if (engine::gpGraphics->meDestroyType >= engine::DestroyType::kSwapchain)
		{
			engine::gpTextureUploadManager->SignalFrame();
			return false;
		}
	}
	float fDeltaTime = std::chrono::duration<float>(mDisplayTimer.GetDeltaNs(true)).count();
	Camera* pCamera = static_cast<Camera*>(engine::gpCamera);
	if (!mPreviews.empty() && miFittedSelection != miSelected)
	{
		XMFLOAT3A f3Center {};
		float fRadius = 0.0f;
		GetAlignedPreviewBounds(*this, mMatModelAlignment, f3Center, fRadius);
		pCamera->Fit(f3Center, fRadius);
		miFittedSelection = miSelected;
	}
	if (mFlags & ViewerFlags::kFlying)
	{
		// A captured frame shows the body where it was placed.
		if (!(mFlags & ViewerFlags::kPaused) && !engine::gpGraphics->mOptionalScreenshotRequest.has_value())
		{
			UpdateFlight(fDeltaTime);
		}
		mCameraFrame.iTick = miFrame;
		mCameraFrame.renderBasis = engine::MakeRenderBasis(engine::kOriginCoordinate, engine::kOriginCoordinate);
		pCamera->UpdateFlight(mCameraFrame, mFlightBody.vecPosition, fDeltaTime);
	}
	else
	{
		pCamera->mVecPosition = mVecWaterAnchor;
		pCamera->Update();
	}
	FrameInterpolate& rFrame = mRenderInterpolates.front();
	rFrame.iFrame = miFrame++;
	std::chrono::nanoseconds frameTime = mTimer.GetDeltaNs(true);
	if (!(mFlags & ViewerFlags::kPaused))
	{
		mElapsedTime += frameTime;
	}
	std::chrono::duration<double> elapsedTime(mElapsedTime);
	const engine::CellStaticData* pIslandCell = &mIslandCell;
	engine::gpGraphics->RenderGlobal(std::span<const engine::CellStaticData* const>(&pIslandCell, WorldVisible() ? 1 : 0), elapsedTime);
	if ((mFlags & ViewerFlags::kPlaying) && !(mFlags & ViewerFlags::kPaused))
	{
		const engine::AnimationData& rAnimation = engine::gAnimationDataMap.at(mPreviews.at(miSelected).crc);
		float fDuration = rAnimation.mpAnimations[miSelectedAnimation].fDuration;
		std::chrono::duration<float> deltaTime(engine::gpGraphics->mRenderFrameDeltaNanoseconds);
		mAnimationTime = fDuration > 0.0f ? std::chrono::duration<float>(std::fmod((mAnimationTime + deltaTime).count(), fDuration)) : 0s;
	}
	if (engine::gpGraphics->mOptionalScreenshotRequest.has_value())
	{
		glm::mat3 cameraBasis = pCamera->ModelViewBasis();
		mCapturedFrameMetadata = CapturedFrameMetadata
		{
			.cameraRight = cameraBasis[0],
			.cameraUp = cameraBasis[1],
			.cameraToEye = cameraBasis[2],
		};
	}
	engine::gpGraphics->RenderMainPresentAcquire(engine::gpSwapchainManager->miFramebufferIndex, mRenderInterpolates, mActiveCoordinates, engine::kOriginCoordinate, elapsedTime);
	if (engine::gpGraphics->mFlags & engine::GraphicsFlags::kRecreated)
	{
		ResetDisplayTime();
	}
	return true;
}

void RenderLightingTweakExtensions([[maybe_unused]] engine::TweaksScreen& rScreen, [[maybe_unused]] int64_t iFirstSubtab)
{
}

void RenderSmokeTweakExtensions([[maybe_unused]] engine::TweaksScreen& rScreen, [[maybe_unused]] int64_t iFirstSubtab)
{
}

void RenderWindTweakExtensions([[maybe_unused]] engine::TweaksScreen& rScreen, [[maybe_unused]] int64_t iFirstSubtab)
{
}

void RenderSoundTweakExtensions([[maybe_unused]] engine::TweaksScreen& rScreen)
{
}

} // namespace game

namespace engine
{

void RenderFrameMain(int64_t iCommandBuffer, std::span<const game::FrameInterpolate> renderInterpolates, [[maybe_unused]] const std::vector<GridCoord>& rActiveCoordinates, [[maybe_unused]] GridCoord cameraCoordinate, std::chrono::duration<double> currentTime)
{
	engine::gpBufferManager->ResetSkinningAllocations(iCommandBuffer);
	engine::RenderLightingMain(iCommandBuffer);
	if (game::gpModelViewerApplication->WorldVisible())
	{
		engine::RenderWaterMain(iCommandBuffer, currentTime);
	}
	else
	{
		engine::ClearWaterMain(iCommandBuffer);
	}
	engine::RenderLightingSpreadIndirect(iCommandBuffer);
	shaders::MainLayout& rMainLayout = *reinterpret_cast<shaders::MainLayout*>(engine::gpBufferManager->mMainLayoutUniformBuffers.at(iCommandBuffer).mpMappedMemory);
	XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(&rMainLayout.f4x4ViewProjection[0]), XMMatrixTranspose(engine::gpCamera->mMatView * engine::gpCamera->mMatProjection));
	XMStoreFloat4(&rMainLayout.f4EyePosition, engine::gpCamera->mVecEyePosition);
	XMStoreFloat4(&rMainLayout.f4WaterEyePosition, engine::gpCamera->mVecWaterEyePosition);
	XMStoreFloat4(&rMainLayout.f4ToEyeNormal, XMVectorSetW(engine::gpCamera->mVecToEyeNormal, engine::gpCamera->mbOrthographicProjection ? 1.0f : 0.0f));
	game::Camera* pCamera = static_cast<game::Camera*>(engine::gpCamera);
	XMStoreFloat4x4(reinterpret_cast<XMFLOAT4X4*>(&rMainLayout.f4x4ModelViewProjection[0]), XMMatrixTranspose(pCamera->mMatModelView * pCamera->mMatModelPerspective));
	XMStoreFloat4(&rMainLayout.f4ModelEyePosition, pCamera->mVecModelEyePosition);
	rMainLayout.iFrameNumber = static_cast<int32_t>(renderInterpolates.front().iFrame);
	rMainLayout.iRenderNumber = static_cast<int32_t>(engine::gpGraphics->miFrameCounter);
	if (engine::gpGraphics->mFlags & engine::GraphicsFlags::kDrawModelsOverWorld)
	{
		rMainLayout.fPbrLightingSpecular = 0.0f;
		rMainLayout.fPbrSmoke = 0.0f;
		rMainLayout.fPbrShadowFloor = 1.0f;
	}
	game::gpModelViewerApplication->RenderModel(iCommandBuffer);
}

// The viewer panel keeps its state in ModelViewerApplication, so creating and destroying the UI screens has nothing to do.
void CreateUiScreens()
{
}

void RenderUiScreens()
{
	game::RenderModelViewerUi(*game::gpModelViewerApplication);
}

void DestroyUiScreens()
{
}

} // namespace engine
