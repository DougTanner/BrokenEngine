#pragma once

#if defined(BT_CLIENT)

namespace engine
{

class RenderTargetTextures
{
public:
	void Create();

	void DestroyLightingTextures();
	void CreateLightingTextures();
	// Clears lighting deposit, active spread, combine, and history targets to black (ambient alpha 1.0) and arms gbLightingTemporalReset. Callers have drained the graphics queue.
	void ClearLightingTextures();
	void RegisterDebugTextures();
	void CreateShadowTextures();
	void CreateSmokeTextures();
	void CreateWindTextures();
	// Zeroes both wind textures and their occupancy. Callers have drained the graphics queue.
	void ClearWindTextures();
	void CreateObjectShadowsTextures();
	void CreateTerrainTextures();
	void CreateWaterDisplacementTextures();
	void CreateWaterFftTextures();
	void CreateWaterFoamTextures();

	Texture mLogTexture;

	Texture mTerrainElevationTexture;

	Texture mSmokeGradientTexture;
	Texture mSmokeTextureOne;
	Texture mSmokeTextureTwo;

	Texture mWindTextureOne;
	Texture mWindTextureTwo;

	Texture mpLightingTextures[3];
	Texture* mppLightingDepositTextures[3] {};
	VkRenderPass mLightingVkRenderPass = VK_NULL_HANDLE;
	VkFramebuffer mLightingVkFramebuffer = VK_NULL_HANDLE;

	// Spread output textures [pass][color R/G/B], sized to active pass count (container size is the single source of truth)
	// mSpreadTextures: accumulated output fed into next pass
	// mSpreadOnlyTextures: pre-accumulation snapshot read by LightCombine
	std::vector<std::array<Texture, 3>> mSpreadTextures;
	std::vector<std::array<Texture, 3>> mSpreadOnlyTextures;
	VkRenderPass mSpreadVkRenderPass = VK_NULL_HANDLE;
	std::vector<VkFramebuffer> mSpreadVkFramebuffers;

	// Combine outputs and history persist across skipped lighting refreshes.
	Texture mpCombineTextures[3];
	Texture* mppLightingFinalTextures[3] {}; // Sampler-array binding

	// Direction-averaged 0.25*(E+W+N+S) of the finalized directional combine values, written by
	// LightingHistoryCopy.comp. Terrain/Water read it with one texture sample in the ambient path.
	Texture mAmbientCombineTexture;

	// Persistent last-refresh directional combined lighting (R/G/B), reprojected by LightingTemporal.comp to
	// de-flicker the texel-ramp resample (mirror of mShadowHistoryTexture). LightingHistoryCopy.comp publishes the
	// temporal result over the whole texture on refresh.
	Texture mpLightingHistoryTextures[3];

	// Debug texture array (channels A/B/C used by formats needing 3 textures per slot, e.g., spread direction combined)
	int64_t miDebugTextureCount = 0;
	Texture* mppDebugTextures[shaders::kiMaxDebugTextures] {};
	Texture* mppDebugTexturesB[shaders::kiMaxDebugTextures] {};
	Texture* mppDebugTexturesC[shaders::kiMaxDebugTextures] {};
	int64_t mpiDebugTextureFormats[shaders::kiMaxDebugTextures] {};

	Texture mShadowElevationTexture;
	Texture mShadowTexture;
	Texture mShadowBlurTexture;
	Texture mShadowBlurIntermediateTexture;
	Texture mShadowHistoryTexture; // Last-refresh final shadow, refreshed by ShadowHistoryCopy.comp for ShadowTemporal reprojection

	Texture mObjectShadowsTexture;
	Texture mObjectShadowsBlurTexture;
	Texture mObjectShadowsBlurIntermediateTexture;

	// Per-frame compute output: combined wave displacement and Jacobian normal sampled by Water.vert (kPipelineWater).
	// Storage matches the LOD0 water-mesh vertex grid; the active LOD writes only the top-left
	// (iWaterActiveQuadX + 1) by (iWaterActiveQuadY + 1) texel rectangle each frame.
	Texture mWaterDisplacementTexture;
	Texture mWaterDisplacementNormalTexture;

	// GPU FFT medium-wave textures (per-cascade power-of-two resolution): compute-only RGBA32F H0/scratch
	// stay in GENERAL (1 mip); RGBA16F Displacement/Derivatives write mip 0 via mStorageVkImageView and blit remaining mips in place.
	Texture mpWaterFftH0Textures[shaders::kiWaterFftCascadeCount];
	Texture mpWaterFftScratchATextures[shaders::kiWaterFftCascadeCount][2];
	Texture mpWaterFftScratchBTextures[shaders::kiWaterFftCascadeCount][2];
	Texture mpWaterFftDisplacementTextures[shaders::kiWaterFftCascadeCount];
	Texture mpWaterFftDerivativesTextures[shaders::kiWaterFftCascadeCount];
	Texture* mppWaterFftDisplacementTextures[shaders::kiWaterFftCascadeCount] {};
	Texture* mppWaterFftDerivativesTextures[shaders::kiWaterFftCascadeCount] {};

	// Simulated border texels on each side of a foam tile layer: the largest power of two not above the density, which keeps
	// filtered reads at the gameplay zoom ceiling inside the layer.
	static int64_t WaterFoamTileBorder(int64_t iTileTextureDensity);

	// Retained foam tiles: one R16F 2D-array layer per storage slot, updated in place at mip 0 with per-layer mips. The
	// tile counts, tile size, and texel density it was allocated with are kept so PopulateWaterFoam publishes values
	// matching the storage.
	Texture mWaterFoamTexture;
	int64_t miWaterFoamTilesX = 0;
	int64_t miWaterFoamTilesY = 0;
	int64_t miWaterFoamTileSize = 0;
	int64_t miWaterFoamTileTextureDensity = 0;

	std::vector<Texture*> mElevationTextures;
	std::vector<Texture*> mColorTextures;
	std::vector<Texture*> mNormalsTextures;
	std::vector<Texture*> mAmbientOcclusionTextures;
	std::vector<Texture*> mMasksTextures;
};

} // namespace engine

#endif // defined(BT_CLIENT)
