template<typename T>
inline DX12::ResourceBarriers DX12::ResourceBarriers::Transition(RWStructuredBuffer<T>& resource, D3D12_RESOURCE_STATES stateAfter)
{
	ResourceBarriers bs;
	auto stateBefore = resource.GetState();
	if (stateBefore == stateAfter) return bs;
	bs.structs.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, stateBefore, stateAfter));
	resource.SetState(stateAfter);
	return bs;
}