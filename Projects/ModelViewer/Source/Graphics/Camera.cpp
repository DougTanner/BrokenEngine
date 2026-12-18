#include "Camera.h"

#if defined(BT_CLIENT)

namespace game
{

Camera::Camera()
: engine::CameraBase({.vecInitialPosition = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f)})
{
	mfSunAngle = 1.15f;
}

void Camera::Update()
{
	float fHalfFov = std::min(XM_PIDIV4 * 0.5f, std::atan(std::tan(XM_PIDIV4 * 0.5f) * engine::gpSwapchainManager->mfAspectRatio));
	float fDistance = mfZoom * 1.1f * mfRadius / std::sin(fHalfFov);
	glm::mat3 orientation = mOrbitBaseOrientation * glm::mat3(mArcBall.getTransformation());
	glm::vec3 toEye = orientation[2];
	glm::vec3 up = orientation[1];
	XMVECTOR vecToEyeNormal = XMVectorSet(toEye.x, toEye.y, toEye.z, 0.0f);
	mVecModelEyePosition = XMVectorAdd(mVecModelCenter, XMVectorScale(vecToEyeNormal, fDistance));
	mMatModelView = XMMatrixLookAtRH(mVecModelEyePosition, mVecModelCenter, XMVectorSet(up.x, up.y, up.z, 0.0f));
	mMatModelPerspective = XMMatrixPerspectiveFovRH(XM_PIDIV4, engine::gpSwapchainManager->mfAspectRatio, std::max(0.001f * mfRadius, fDistance - 1.5f * mfRadius), fDistance + 2.0f * mfRadius);

	mVecPosition = XMVectorSetZ(mVecPosition, kfBaseHeightMeters);
	mfCameraFraming = kfCameraFramingDefault;
	mfShadowTexelFraming = mfCameraFraming;
	mfLightingTexelFraming = mfCameraFraming;
	CalculateMatricesAndVisibleArea();
}

void Camera::Fit(const XMFLOAT3A& rf3Center, float fRadius)
{
	mVecModelCenter = XMVectorSetW(XMLoadFloat3A(&rf3Center), 1.0f);
	mfRadius = fRadius;
	mfZoom = 1.0f;
	mModelSunRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

void Camera::SetOrbitView(OrbitView eView)
{
	mArcBall = arc_ball::ArcBall(glm::vec3(0.0f), 0.75f, glm::mat4(1.0f));
	mfZoom = 1.0f;
	// Columns are [right, up, toEye] forming a right-handed orthonormal basis (det = +1) with aligned front +x, left +y, up +z.
	switch (eView)
	{
		case OrbitView::kTopDown:
			mOrbitBaseOrientation = glm::mat3(1.0f);
			break;
		case OrbitView::kFront:
			mOrbitBaseOrientation = glm::mat3(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
			break;
		case OrbitView::kSide:
			mOrbitBaseOrientation = glm::mat3(glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, -1.0f, 0.0f));
			break;
		case OrbitView::kThreeQuarter:
		{
			static constexpr float kfAzimuth = -XM_PIDIV4;
			static constexpr float kfElevation = XM_PI / 6.0f;
			float fCosElevation = std::cos(kfElevation);
			glm::vec3 toEye(fCosElevation * std::cos(kfAzimuth), fCosElevation * std::sin(kfAzimuth), std::sin(kfElevation));
			glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), toEye));
			glm::vec3 up = glm::cross(toEye, right);
			mOrbitBaseOrientation = glm::mat3(right, up, toEye);
			break;
		}
	}
}

void Camera::UpdateFlight(const engine::FrameInterpolateBase& rFrame, FXMVECTOR vecTarget, float fDeltaTime)
{
	engine::CameraBase::Update(rFrame, fDeltaTime, 0.0f, false, engine::CameraTarget::Tracked(vecTarget, XMVectorZero(), false));
	mMatModelView = mMatView;
	mMatModelPerspective = mMatProjection;
	mVecModelEyePosition = mVecEyePosition;
}

void Camera::Zoom(float fWheelDelta)
{
	mfZoom = std::clamp(mfZoom * std::exp(-0.15f * fWheelDelta), 0.5f, 5.0f);
}

glm::mat3 Camera::ModelViewBasis() const
{
	XMFLOAT4X4A f4x4View {};
	XMStoreFloat4x4A(&f4x4View, mMatModelView);
	return glm::mat3(glm::vec3(f4x4View._11, f4x4View._21, f4x4View._31), glm::vec3(f4x4View._12, f4x4View._22, f4x4View._32), glm::vec3(f4x4View._13, f4x4View._23, f4x4View._33));
}

void Camera::RotateSun(const glm::vec2& rAnchor, const glm::vec2& rPosition)
{
	arc_ball::ArcBall increment(glm::vec3(0.0f), 0.75f, glm::mat4(1.0f));
	increment.beginDrag(rAnchor);
	increment.drag(rPosition);
	glm::mat3 cameraBasis = ModelViewBasis();
	// ArcBall rotates the camera basis; a direction follows the inverse rotation in that basis.
	glm::mat3 screenRotation = glm::transpose(glm::mat3(increment.getTransformation()));
	glm::quat worldRotation = glm::quat_cast(cameraBasis * screenRotation * glm::transpose(cameraBasis));
	mModelSunRotation = glm::normalize(worldRotation * mModelSunRotation);
}

float Camera::SunAngle() const
{
	return mfSunAngle;
}

} // namespace game

#endif // defined(BT_CLIENT)
