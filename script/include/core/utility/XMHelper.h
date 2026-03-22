#pragma once

// ===== サードパーティ =====
#include <DirectXMath.h>

// ===== 標準ライブラリ =====
#include <limits>

namespace DirectX
{
	struct XMTransformComponents
	{
		XMVECTOR Scale;
		XMVECTOR RotationQuaternion;
		XMVECTOR Translation;
	};

	XMVECTOR XMQuaternionDivide(FXMVECTOR Q1, FXMVECTOR Q2) noexcept;
	XMMATRIX XMMatrixTransformDelta(CXMMATRIX M1, CXMMATRIX M2) noexcept;
	XMMATRIX XMMatrixRelativeTransform(CXMMATRIX M1, CXMMATRIX M2) noexcept;
	XMMATRIX XMMatrixInterpolateForAnimations(CXMMATRIX M1, CXMMATRIX M2, float t) noexcept;
	XMTransformComponents XMMatrixTransformComponents(CXMMATRIX M) noexcept;
	XMMATRIX XMMatrixTranslationFromMatrix(CXMMATRIX M) noexcept;
	XMMATRIX XMMatrixRotationQuaternionFromMatrix(CXMMATRIX M) noexcept;
	XMMATRIX XMMatrixScalingFromMatrix(CXMMATRIX M) noexcept;
	XMVECTOR XMVectorTranslationFromMatrix(CXMMATRIX M) noexcept;
	XMVECTOR XMVectorRotationQuaternionFromMatrix(CXMMATRIX M) noexcept;
	XMVECTOR XMVectorScalingFromMatrix(CXMMATRIX M) noexcept;
	void XMDecomposeRotation(FXMVECTOR quaternion, XMVECTOR& outAxis, float& outAngle, float epsilon = std::numeric_limits<float>::epsilon()) noexcept;
}



