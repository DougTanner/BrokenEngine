#include "Puffs.h"

#if defined(BT_CLIENT)

#include "Ui/WrapperBase.h"

namespace engine
{

void PuffsInterpolate::Update([[maybe_unused]] game::FrameInterpolate& __restrict rFrameInterpolate, [[maybe_unused]] const game::Frame& __restrict rPreviousFrame)
{
	PuffsInterpolate& __restrict rCurrent = rFrameInterpolate.puffs;
	const PuffsInterpolate& rPrevious = rPreviousFrame.interpolate.puffs;
	SimulationTime currentTime = TickToSimulationTime(rPreviousFrame.interpolate.iTick) + common::FloatSecondsToNanoseconds(std::chrono::duration<float>(rFrameInterpolate.fDeltaTime));

	for (int64_t i = 0; i < rCurrent.iCount; ++i)
	{
		XMVECTOR vecPosition = rPrevious.pVecPositions[i];

		// Load controller fields (copied in AllocateAndCopy)
		int64_t iControllerTypeIndex = rCurrent.puiControllerTypeIndices[i];

		std::chrono::duration<float> elapsedTime(common::NanosecondsToFloatSeconds<float>(currentTime - rCurrent.pStartTimes[i]));
		const PuffControllerType& rController = PuffsInterpolate::sControllerTypes.at(static_cast<size_t>(iControllerTypeIndex));

		PuffKeyframe interpolated = InterpolateScaledKeyframes(rController, elapsedTime, [](PuffControllerType& rScaledController, const PuffControllerType& rOriginalController, int64_t j)
		{
			if (rOriginalController.ppAreaScales[j] != nullptr)
			{
				rScaledController.pKeyframes[j].fArea *= rOriginalController.ppAreaScales[j]->mfCurrent;
			}
			if (rOriginalController.ppIntensityScales[j] != nullptr)
			{
				rScaledController.pKeyframes[j].fIntensity *= rOriginalController.ppIntensityScales[j]->mfCurrent;
			}
		});

		rCurrent.pVecPositions[i] = vecPosition;
		rCurrent.pfIntensities[i] = interpolated.fIntensity;
		rCurrent.pfAreas[i] = interpolated.fArea * rCurrent.pfAreaScales[i];
		rCurrent.pfRotations[i] = interpolated.fRotation;
	}
}

void PuffsPostRender::Update([[maybe_unused]] game::Frame& __restrict rFrame, [[maybe_unused]] const game::Frame& __restrict rPreviousFrame, [[maybe_unused]] const CellStaticData& rStaticData)
{
}

void XM_CALLCONV PuffsPostRender::AddControlled(game::Frame& __restrict rFrame, GridCoord coordinate, SimulationTime currentTime, int64_t iControllerTypeIndex, FXMVECTOR vecPosition, float fAreaScale)
{
	if (!gpCamera->InSpawnVisibleArea(coordinate, vecPosition))
	{
		return;
	}

	PuffsInterpolate& rInterpolate = rFrame.interpolate.puffs;
	PuffsPostRender& rPostRender = rFrame.postRender.puffs;

	const PuffControllerType& rController = PuffsInterpolate::sControllerTypes.at(static_cast<size_t>(iControllerTypeIndex));

	AddControlledElement(rInterpolate, currentTime, iControllerTypeIndex, vecPosition, [&rInterpolate, &rPostRender]()
	{
		return AddElement(rInterpolate, rPostRender);
	}, [&rInterpolate, &rController, fAreaScale](int64_t iSpawnIndex)
	{
		rInterpolate.pfAreaScales[iSpawnIndex] = fAreaScale;
		rInterpolate.pfAreas[iSpawnIndex] = rController.pKeyframes[0].fArea * (rController.ppAreaScales[0] != nullptr ? rController.ppAreaScales[0]->mfCurrent : 1.0f) * fAreaScale;
		rInterpolate.pfIntensities[iSpawnIndex] = rController.pKeyframes[0].fIntensity * (rController.ppIntensityScales[0] != nullptr ? rController.ppIntensityScales[0]->mfCurrent : 1.0f);
		rInterpolate.pfRotations[iSpawnIndex] = rController.pKeyframes[0].fRotation;
	});
}

} // namespace engine

#endif // BT_CLIENT
