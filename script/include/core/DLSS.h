#pragma once
#include "core/directx/DX12Object.h"
#include <sl.h>

class DLSS
{
private:
	inline static sl::ViewportHandle viewport = 0;
	inline static DX12::RenderTarget dlssTarget;

public:
	static bool Initialize();
	static DX12::RenderTarget& Evaluate(UINT backBufferIndex, DX12::CommandList& commandList, DX12::RenderTarget& renderTarget);
	static DX12::RenderTarget& GetDLSSTarget() { return dlssTarget; }
};
