#pragma once

#include "Frame/CellStaticData.h"

#include "Game.h"

namespace game
{

class ModelViewerApplication : public common::Singleton<ModelViewerApplication>
{
public:
	enum class ViewerFlags : uint16_t
	{
		kComparingDefaults = 0x01,
		kPlaying = 0x02,
		kFlying = 0x04,
		kMetadataLoaded = 0x08,
		kMetadataValid = 0x10,
		kPaused = 0x20,
		kPicking = 0x40,
		kResetHardpointTab = 0x80,
		// Not editable; Save writes back the loaded tag.
		kNavigationObstacle = 0x100,
		kInitialStreamingDone = 0x200,
	};
	struct CapturedFrameMetadata
	{
		glm::vec3 cameraRight {};
		glm::vec3 cameraUp {};
		glm::vec3 cameraToEye {};
		int64_t iAnimationIndex = -1;
		// Aliases eager pack memory in engine::gAnimationDataMap, which outlives ModelViewerApplication.
		const char* pcAnimationName = nullptr;
		float fAnimationTime = 0.0f;
		float fAnimationDuration = 0.0f;
	};
	struct Preview
	{
		common::crc_t crc = 0;
		const char* pcPath = nullptr;
		// Cache rest output once for bounds and rest-pose publication.
		std::vector<common::MeshData> meshData;
		std::vector<common::JointMatrix> jointMatrices;
		XMFLOAT3A f3Center {};
		float fRadius = 0.0f;
	};

	ModelViewerApplication();
	void ToggleFlight();
	void SetFlight(bool bEnabled);
	void TogglePause();
	void SelectModel(int64_t iStep);
	bool WorldVisible() const;
	void ResetDisplayTime();
	bool Render();
	void CreateGraphicsResources();
	void RenderModel(int64_t iCommandBuffer);
	void GenerateIslands();

	bool mbWorldBackground = true;
	float mfBackgroundGray = kVkHdrClearColor.float32[0];
	std::vector<Preview> mPreviews;
	int64_t miSelected = 0;
	int64_t miFittedSelection = -1;
	int64_t miSelectedAnimation = -1;
	std::chrono::duration<float> mAnimationTime {};
	common::Flags<ViewerFlags> mFlags;
	std::array<float, 21> mLightingTweaks {};
	int64_t miSelectedLightingPreset = 0;
	uint32_t muiLightingRevision = 0;
	int64_t miDragButton = -1;
	glm::vec2 mPreviousMousePosition {};
	XMFLOAT3A mf3ModelScale {1.0f, 1.0f, 1.0f};
	XMFLOAT3A mf3ModelRotation {};
	XMFLOAT3A mf3ModelOffset {};
	// Not editable; Save writes back the loaded setting.
	common::ModelHitboxLevel meModelHitboxLevel = common::ModelHitboxLevel::kSphere;
	float mfOutlineOffset = 0.0f;
	// The packed outline adjusted to mfOutlineOffset, an approximation of the next bake. Invalid edits retain the last
	// valid line and leave their reason in mModelOutlineError.
	std::vector<XMFLOAT2> mOutlineVertices;
	std::string mModelOutlineError;
	std::vector<common::ModelHardpoint> mHardpoints;
	common::ModelHardpointKind meSelectedHardpointKind = common::ModelHardpointKind::kMissileTube;
	// Invalid edits retain the last complete renderable authored alignment.
	XMMATRIX mMatModelAlignment = XMMatrixIdentity();
	std::filesystem::path mModelMetadataPath;
	std::string mModelMetadataStatus;
	std::string mModelAlignmentError;
	engine::GridCoord mIslandSeed = engine::kOriginCoordinate;
	common::RandomEngine mSeedRandomEngine;
	CapturedFrameMetadata mCapturedFrameMetadata {};

private:
	struct FlightBody
	{
		XMVECTOR vecPosition {};
		XMVECTOR vecDirection {1.0f, 0.0f, 0.0f, 0.0f};
		XMVECTOR vecVelocity {};
		XMVECTOR vecDestination {};
		float fDeltaRotation = 0.0f;
	};
	bool DiscClear(FXMVECTOR vecPosition, float fHeight) const;
	void ResetFlight();
	void SelectDestination();
	void UpdateFlight(float fDeltaTime);

	common::Timer mTimer;
	// Shader elapsed time advances only while unpaused, so resuming does not jump.
	std::chrono::nanoseconds mElapsedTime {};
	common::Timer mDisplayTimer;
	FlightBody mFlightBody;
	XMVECTOR mVecWaterAnchor {};
	common::crc_t mTallestIslandCrc = 0;
	engine::FrameInterpolateBase mCameraFrame;
	engine::CellStaticData mIslandCell {.coordinate = engine::kOriginCoordinate};
	std::vector<FrameInterpolate> mRenderInterpolates;
	std::vector<engine::GridCoord> mActiveCoordinates;
	int64_t miFrame = 0;
};

inline ModelViewerApplication* gpModelViewerApplication = nullptr;

// The project whose Data root holds the compiled default set's sources, and an unlisted --data-directory's.
inline constexpr std::string_view kDefaultDataProject = "BrokenEngineSandbox";

struct DataSet
{
	std::filesystem::path projectName;
	// As found at startup, never canonicalized: the remembered pick must equal it exactly.
	std::filesystem::path directory;
};

// Process-lifetime: listed once at startup and kept across data-set switches.
struct DataSets
{
	// Never changed after startup discovery, so pointers to entries stay valid.
	std::vector<DataSet> entries;
	// The loaded entry, or null for a --data-directory or compiled default that is not listed.
	const DataSet* pActive = nullptr;
	// The pending pick the main loop switches to after a completed render, or null.
	const DataSet* pPending = nullptr;
	std::string saveError;
};

inline DataSets gDataSets {};

void PreparePreview(ModelViewerApplication::Preview& rPreview);
void PickHardpoint(ModelViewerApplication& rApplication);
void LoadModelMetadata(ModelViewerApplication& rApplication);
void SaveModelMetadata(ModelViewerApplication& rApplication);
const common::ModelOutline& GetSelectedModelOutline(const ModelViewerApplication& rApplication);
void UpdateModelOutline(ModelViewerApplication& rApplication);
void GetAlignedPreviewBounds(const ModelViewerApplication& rApplication, FXMMATRIX matAlignment, XMFLOAT3A& rf3Center, float& rfRadius);
void ValidateModelAlignment(ModelViewerApplication& rApplication);

void UpdateDefaultComparison(ModelViewerApplication& rApplication, bool bHeld);
void SelectLightingPreset(ModelViewerApplication& rApplication, int64_t iSlot);
void ResetLightingPreset(ModelViewerApplication& rApplication);
void RenderModelViewerUi(ModelViewerApplication& rApplication);

std::filesystem::path FindExecutableCheckout();

int RunModelViewer(HINSTANCE hinstance, HWND hwnd, bool bSwitched);

} // namespace game
