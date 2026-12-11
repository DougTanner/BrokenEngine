#if defined(BT_CLIENT)

#include "Graphics/CameraBase.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/WaterWrappersBase.h"
#include "Render.h"
#include "WaterUniformsInternal.h"

namespace engine
{

bool WaterFoamActive()
{
	return gWaterFoamSystemEnabled.Get<bool>() && gWaterLevel.Get<int64_t>() > static_cast<int64_t>(GraphicsQualityLevel::kLow);
}

void PopulateWaterFoam(shaders::GlobalLayout& rGlobalLayout, std::chrono::duration<double> elapsedTime)
{
	static bool sbInitialized = false;
	static bool sbPreviousBeachEnabled = true;
	static bool sbHistoryMayContainBeachFoam = false;
	// Previous kept rectangle as inclusive lattice keys (min x, min y, max x, max y).
	static int64_t spiPreviousKept[4] {};
	// Armed once gameplay framing has chosen the kept rectangle since the last reset; see the hold below.
	static bool sbKeptHoldArmed = false;
	static std::chrono::duration<double> sPreviousElapsedTime(0.0);
	static std::chrono::steady_clock::time_point sPreviousUpdate {};

	if (!WaterFoamActive())
	{
		rGlobalLayout.water.iWaterFoamEnabled = 0;
		giWaterFoamKeptTilesX = 0;
		giWaterFoamKeptTilesY = 0;
		sbInitialized = false;
		sbHistoryMayContainBeachFoam = false;
		return;
	}

	std::chrono::steady_clock::time_point updateTime = std::chrono::steady_clock::now();
	bool bBeachEnabled = !gWaterDisableBeachWaves.Get<bool>();
	bool bBeachDisabledEdge = sbInitialized && sbPreviousBeachEnabled && !bBeachEnabled && sbHistoryMayContainBeachFoam;
	bool bClockReset = sbInitialized && (sPreviousElapsedTime - elapsedTime) > kWaterFoamRewindThreshold;
	bool bReset = !sbInitialized || gbWaterFoamReset || bClockReset || bBeachDisabledEdge;
	// Wave elapsedTime follows simulation time; foam lifetime uses wall time across render gaps and holds while gameplay is paused.
	float fWallDeltaTime = !bReset ? std::chrono::duration<float>(updateTime - sPreviousUpdate).count() : 0.0f;
	float fDeltaTime = !gbGameplayPaused ? fWallDeltaTime : 0.0f;

	// The storage's own tile size, density, and counts, so publication always matches what was allocated.
	const RenderTargetTextures& rRenderTargetTextures = gpTextureManager->mRenderTargetTextures;
	int64_t iTileSize = rRenderTargetTextures.miWaterFoamTileSize;
	int64_t iTileTextureDensity = rRenderTargetTextures.miWaterFoamTileTextureDensity;
	int64_t iAllocatedX = rRenderTargetTextures.miWaterFoamTilesX;
	int64_t iAllocatedY = rRenderTargetTextures.miWaterFoamTilesY;
	double fTileSize = static_cast<double>(iTileSize);

	// Lattice keys come from the absolute position, rebuilt in double from the camera cell, so a tile keeps its key and
	// slot across camera moves and cell changes; only camera-relative floats reach the GPU.
	auto [fCellX, fCellY] = CellCenterOffsetDouble(kOriginCoordinate, engine::gpCamera->mBasisCoordinate);
	XMFLOAT4A f4CameraPosition {};
	XMStoreFloat4A(&f4CameraPosition, engine::gpCamera->mVecPosition);
	double fCameraX = fCellX + static_cast<double>(f4CameraPosition.x);
	double fCameraY = fCellY + static_cast<double>(f4CameraPosition.y);
	const XMFLOAT4& rf4VisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	double fLeft = fCellX + static_cast<double>(rf4VisibleArea.x);
	double fTop = fCellY + static_cast<double>(rf4VisibleArea.y);
	double fRight = fCellX + static_cast<double>(rf4VisibleArea.z);
	double fBottom = fCellY + static_cast<double>(rf4VisibleArea.w);

	// Tiles overlapping the visible area, grown by one tile on every side.
	int64_t iMinX = static_cast<int64_t>(std::floor(fLeft / fTileSize)) - 1;
	int64_t iMaxX = static_cast<int64_t>(std::floor(fRight / fTileSize)) + 1;
	int64_t iMinY = static_cast<int64_t>(std::floor(fBottom / fTileSize)) - 1;
	int64_t iMaxY = static_cast<int64_t>(std::floor(fTop / fTileSize)) + 1;
	bool bGameplayFraming = engine::gpCamera->RenderFraming() <= game::kfFramingMaximum;
	sbKeptHoldArmed = bGameplayFraming || (sbKeptHoldArmed && !bReset);

	// Where the view needs more tiles than storage holds, the kept rectangle holds the allocated count centred on the
	// visible area, so no two kept tiles share a slot; presentation fades foam across the kept rectangle's outer tile ring.
	auto ClampToAllocated = [fTileSize](int64_t& riMin, int64_t& riMax, int64_t iAllocated, double fCenter)
	{
		if (riMax - riMin + 1 > iAllocated)
		{
			riMin = static_cast<int64_t>(std::floor(fCenter / fTileSize - 0.5 * static_cast<double>(iAllocated) + 0.5));
			riMax = riMin + iAllocated - 1;
		}
	};
	ClampToAllocated(iMinX, iMaxX, iAllocatedX, 0.5 * (fLeft + fRight));
	ClampToAllocated(iMinY, iMaxY, iAllocatedY, 0.5 * (fBottom + fTop));
	// Smallest margin in meters between the visible area and the kept rectangle, negative where the view extends past it.
	auto KeptMargin = [&]()
	{
		return std::min(std::min(fLeft - static_cast<double>(iMinX) * fTileSize, static_cast<double>(iMaxX + 1) * fTileSize - fRight), std::min(fBottom - static_cast<double>(iMinY) * fTileSize, static_cast<double>(iMaxY + 1) * fTileSize - fTop));
	};
	double fMargin = KeptMargin();
	// Above the gameplay framing ceiling the whole view fades with the margin. Once foam has fully faded, the previous
	// kept rectangle is held rather than following the view centre, so a map closed before the world-hidden clear returns
	// to the tiles gameplay framing shows. A reset disarms the hold until gameplay framing chooses the rectangle again,
	// so after the world-hidden clear foam re-forms around the view rather than the map's rectangle, and a held
	// rectangle always lies within the current storage, since a rebuild also resets.
	if (!bGameplayFraming && sbKeptHoldArmed && fMargin <= 0.0)
	{
		iMinX = spiPreviousKept[0];
		iMinY = spiPreviousKept[1];
		iMaxX = spiPreviousKept[2];
		iMaxY = spiPreviousKept[3];
		fMargin = KeptMargin();
	}
	int64_t iKeptX = iMaxX - iMinX + 1;
	int64_t iKeptY = iMaxY - iMinY + 1;

	// The previous kept rectangle clipped to the current one, as offsets from the current reference; empty on reset.
	int32_t piPreviousTiles[4] = {0, 0, -1, -1};
	if (!bReset)
	{
		int64_t iOverlapMinX = std::max(spiPreviousKept[0], iMinX);
		int64_t iOverlapMinY = std::max(spiPreviousKept[1], iMinY);
		int64_t iOverlapMaxX = std::min(spiPreviousKept[2], iMaxX);
		int64_t iOverlapMaxY = std::min(spiPreviousKept[3], iMaxY);
		if (iOverlapMinX <= iOverlapMaxX && iOverlapMinY <= iOverlapMaxY)
		{
			piPreviousTiles[0] = static_cast<int32_t>(iOverlapMinX - iMinX);
			piPreviousTiles[1] = static_cast<int32_t>(iOverlapMinY - iMinY);
			piPreviousTiles[2] = static_cast<int32_t>(iOverlapMaxX - iMinX);
			piPreviousTiles[3] = static_cast<int32_t>(iOverlapMaxY - iMinY);
		}
	}

	int64_t iTileTexels = iTileSize * iTileTextureDensity;
	int64_t iTileBorder = RenderTargetTextures::WaterFoamTileBorder(iTileTextureDensity);
	float fLayerSideInverse = 1.0f / static_cast<float>(iTileTexels + 2 * iTileBorder);
	float fTexelSpacing = 1.0f / static_cast<float>(iTileTextureDensity);
	rGlobalLayout.water.f2WaterFoamReferenceOrigin.x = static_cast<float>(static_cast<double>(iMinX) * fTileSize - fCameraX);
	rGlobalLayout.water.f2WaterFoamReferenceOrigin.y = static_cast<float>(static_cast<double>(iMinY) * fTileSize - fCameraY);
	rGlobalLayout.water.puiWaterFoamReferenceSlot[0] = static_cast<uint32_t>((iMinX % iAllocatedX + iAllocatedX) % iAllocatedX);
	rGlobalLayout.water.puiWaterFoamReferenceSlot[1] = static_cast<uint32_t>((iMinY % iAllocatedY + iAllocatedY) % iAllocatedY);
	rGlobalLayout.water.puiWaterFoamPool[0] = static_cast<uint32_t>(iAllocatedX);
	rGlobalLayout.water.puiWaterFoamPool[1] = static_cast<uint32_t>(iAllocatedY);
	rGlobalLayout.water.puiWaterFoamKeptTiles[0] = static_cast<uint32_t>(iKeptX);
	rGlobalLayout.water.puiWaterFoamKeptTiles[1] = static_cast<uint32_t>(iKeptY);
	std::ranges::copy(piPreviousTiles, rGlobalLayout.water.piWaterFoamPreviousTiles);
	rGlobalLayout.water.fWaterFoamTileSize = static_cast<float>(iTileSize);
	rGlobalLayout.water.fWaterFoamTileInverseSize = 1.0f / static_cast<float>(iTileSize);
	rGlobalLayout.water.fWaterFoamTexelSpacing = fTexelSpacing;
	rGlobalLayout.water.fWaterFoamTexelWavenumber = XM_2PI * static_cast<float>(iTileTextureDensity);
	rGlobalLayout.water.uiWaterFoamTileBorder = static_cast<uint32_t>(iTileBorder);
	rGlobalLayout.water.fWaterFoamLayerBorderUv = static_cast<float>(iTileBorder) * fLayerSideInverse;
	rGlobalLayout.water.fWaterFoamLayerInteriorUv = static_cast<float>(iTileTexels) * fLayerSideInverse;
	rGlobalLayout.water.fWaterFoamLayerUvPerMeter = static_cast<float>(iTileTextureDensity) * fLayerSideInverse;
	rGlobalLayout.water.fWaterFoamPresentationWeight = bGameplayFraming ? 1.0f : static_cast<float>(std::clamp(fMargin / fTileSize, 0.0, 1.0));
	giWaterFoamKeptTilesX = iKeptX;
	giWaterFoamKeptTilesY = iKeptY;

	float fJStart = gWaterFoamJStart.mfCurrent;
	float fJFull = std::min(gWaterFoamJFull.mfCurrent, fJStart - 0.001f);
	float fHalfLife = gWaterFoamHalfLife.mfCurrent;
	float fEmissionRate = gWaterFoamEmissionRate.mfCurrent;
	rGlobalLayout.water.fWaterFoamEmissionRate = fEmissionRate;
	rGlobalLayout.water.fWaterFoamJStart = fJStart;
	rGlobalLayout.water.fWaterFoamJInverseRange = 1.0f / (fJStart - fJFull);
	rGlobalLayout.water.fWaterFoamDecayRate = std::log(2.0f) / fHalfLife;
	rGlobalLayout.water.fWaterFoamDeltaTime = fDeltaTime;
	rGlobalLayout.water.iWaterFoamReset = bReset ? 1 : 0;
	rGlobalLayout.water.iWaterFoamEnabled = 1;
	spiPreviousKept[0] = iMinX;
	spiPreviousKept[1] = iMinY;
	spiPreviousKept[2] = iMaxX;
	spiPreviousKept[3] = iMaxY;
	sPreviousElapsedTime = bReset ? elapsedTime : std::max(sPreviousElapsedTime, elapsedTime);
	sPreviousUpdate = updateTime;
	sbPreviousBeachEnabled = bBeachEnabled;
	if (bReset)
	{
		sbHistoryMayContainBeachFoam = false;
	}
	else if (bBeachEnabled && gWaterBeachSurfFoamEmission.mfCurrent > 0.0f && fEmissionRate > 0.0f && fDeltaTime > 0.0f)
	{
		sbHistoryMayContainBeachFoam = true;
	}
	sbInitialized = true;
	gbWaterFoamReset = false;
}

} // namespace engine

#endif // defined(BT_CLIENT)
