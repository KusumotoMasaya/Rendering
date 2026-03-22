#include "core/utility/XMHelper.h"

// ===== 標準ライブラリ =====
#include <algorithm>
#include <utility>

using namespace DirectX;

XMVECTOR DirectX::XMQuaternionDivide(FXMVECTOR Q1, FXMVECTOR Q2) noexcept
{
	return XMQuaternionMultiply(XMQuaternionInverse(Q2), Q1);
}

XMMATRIX DirectX::XMMatrixTransformDelta(CXMMATRIX M1, CXMMATRIX M2) noexcept
{
	// 行列を分解してコンポーネントを取得
	XMTransformComponents C1 = XMMatrixTransformComponents(M1);

	XMTransformComponents C2 = XMMatrixTransformComponents(M2);

	// 各コンポーネントの差を計算 
	XMVECTOR sV = XMVectorDivide(C1.Scale, C2.Scale);
	XMVECTOR rV = XMQuaternionDivide(C1.RotationQuaternion, C2.RotationQuaternion);
	XMVECTOR tV = XMVectorSubtract(C1.Translation, C2.Translation);

	// 各コンポーネントを行列に変換
	XMMATRIX sM = XMMatrixScalingFromVector(sV);
	XMMATRIX rM = XMMatrixRotationQuaternion(rV);
	XMMATRIX tM = XMMatrixTranslationFromVector(tV);

	// 差のコンポーネントから行列を再構築 
	XMMATRIX differenceMatrix = sM * rM * tM;

	return differenceMatrix;
}

XMMATRIX DirectX::XMMatrixRelativeTransform(CXMMATRIX M1, CXMMATRIX M2) noexcept
{
	return XMMatrixInverse(nullptr, M2) * M1;
}

XMMATRIX DirectX::XMMatrixInterpolateForAnimations(CXMMATRIX M1, CXMMATRIX M2, float t) noexcept
{
	// スケール、回転、位置を分解

	XMTransformComponents C1 = XMMatrixTransformComponents(M1);
	XMTransformComponents C2 = XMMatrixTransformComponents(M2);

	// 各成分を補完
	XMVECTOR interpolatedScale = XMVectorLerp(C1.Scale, C2.Scale, t);
	XMVECTOR interpolatedRotation = XMQuaternionSlerp(C1.RotationQuaternion, C2.RotationQuaternion, t);
	XMVECTOR interpolatedTranslation = XMVectorLerp(C1.Translation, C2.Translation, t);

	// 新しい変換行列を生成
	XMMATRIX interpolatedMatrix =
		XMMatrixScalingFromVector(interpolatedScale) *
		XMMatrixRotationQuaternion(interpolatedRotation) *
		XMMatrixTranslationFromVector(interpolatedTranslation);

	return interpolatedMatrix;
}

XMTransformComponents DirectX::XMMatrixTransformComponents(CXMMATRIX M) noexcept
{
	XMTransformComponents C;
	XMMatrixDecompose(&C.Scale, &C.RotationQuaternion, &C.Translation, M);
	return C;
}

XMMATRIX DirectX::XMMatrixTranslationFromMatrix(CXMMATRIX M) noexcept
{
	return XMMatrixTranslationFromVector(XMMatrixTransformComponents(M).Translation);
}

XMMATRIX DirectX::XMMatrixRotationQuaternionFromMatrix(CXMMATRIX M) noexcept
{
	return XMMatrixRotationQuaternion(XMMatrixTransformComponents(M).RotationQuaternion);
}

XMMATRIX DirectX::XMMatrixScalingFromMatrix(CXMMATRIX M) noexcept
{
	return XMMatrixScalingFromVector(XMMatrixTransformComponents(M).Scale);
}

XMVECTOR DirectX::XMVectorTranslationFromMatrix(CXMMATRIX M) noexcept
{
	return M.r[3];
}

XMVECTOR DirectX::XMVectorRotationQuaternionFromMatrix(CXMMATRIX M) noexcept
{
	// 回転行列の上位3x3部分を取得
	XMMATRIX rotationMatrix = M;
	rotationMatrix.r[3] = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

	// 回転行列からクォータニオンを取得
	return XMQuaternionRotationMatrix(rotationMatrix);

}

XMVECTOR DirectX::XMVectorScalingFromMatrix(CXMMATRIX M) noexcept
{
	// 各軸のスケーリング値を抽出
	XMVECTOR scaleX = XMVector3Length(M.r[0]);
	XMVECTOR scaleY = XMVector3Length(M.r[1]);
	XMVECTOR scaleZ = XMVector3Length(M.r[2]);

	return XMVectorSet(XMVectorGetX(scaleX), XMVectorGetY(scaleY), XMVectorGetZ(scaleZ), 1.0f);
}

void DirectX::XMDecomposeRotation(FXMVECTOR quaternion, XMVECTOR& outAxis, float& outAngle, float epsilon) noexcept
{
	// 行列からクォータを抜き出し
	// normalize
	XMVECTOR quat = XMQuaternionNormalize(quaternion);
	XMFLOAT4 qf; XMStoreFloat4(&qf, quat);

	// acos の入力を [-1,1] にクランプ
	qf.w = std::clamp(qf.w, -1.0f, 1.0f);
	outAngle = 2.0f * acosf(qf.w);

	// sqrt の引数を非負に
	float s2 = 1.0f - qf.w * qf.w;
	s2 = std::max(s2, 0.0f);
	float s = sqrtf(s2);

	if (s > epsilon) {
		outAxis = XMVectorSet(qf.x / s, qf.y / s, qf.z / s, 0.0f);
	}
	else {
		outAxis = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
	}
}


