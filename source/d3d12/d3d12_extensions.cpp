/*
 * Copyright (C) 2026 Patrick Mours
 * SPDX-License-Identifier: BSD-3-Clause
 */

#if RESHADE_ADDON >= 2

#include "d3d12_device.hpp"
#include "d3d12_extensions.hpp"
#include "com_utils.hpp"
#include "hook_manager.hpp"

// These hooks are installed on the vtable of vkd3d-proton's 'ID3D12DeviceExt' interface, which is a single static
// vtable shared by every consumer in the process, so they are also entered for calls made by components that hold
// the original device rather than the ReShade proxy (NVIDIA's "nvngx_dlss.dll" being the one that matters here).
// The proxy lookup below succeeds either way, because the proxy registers itself on the original device.
//
// Descriptor handles from such a caller are real vkd3d handles and must be passed through untouched, so only
// convert handles that ReShade actually generated.

HRESULT ID3D12DeviceExt_GetCudaTextureObject(IUnknown *device_ext, D3D12_CPU_DESCRIPTOR_HANDLE srv_handle, D3D12_CPU_DESCRIPTOR_HANDLE sampler_handle, UINT32 *cuda_texture_handle)
{
	com_ptr<ID3D12Device> device;
	device_ext->QueryInterface(IID_PPV_ARGS(&device));
	assert(device != nullptr);

	if (const auto device_proxy = get_private_pointer_d3dx<D3D12Device>(device.get()))
	{
		device_proxy->try_convert_to_original_cpu_descriptor_handle(&srv_handle);
		device_proxy->try_convert_to_original_cpu_descriptor_handle(&sampler_handle);
	}

	return reshade::hooks::call(ID3D12DeviceExt_GetCudaTextureObject, reshade::hooks::vtable_from_instance(device_ext) + 7)(device_ext, srv_handle, sampler_handle, cuda_texture_handle);
}

HRESULT ID3D12DeviceExt_GetCudaSurfaceObject(IUnknown *device_ext, D3D12_CPU_DESCRIPTOR_HANDLE uav_handle, UINT32 *cuda_surface_handle)
{
	com_ptr<ID3D12Device> device;
	device_ext->QueryInterface(IID_PPV_ARGS(&device));
	assert(device != nullptr);

	if (const auto device_proxy = get_private_pointer_d3dx<D3D12Device>(device.get()))
	{
		device_proxy->try_convert_to_original_cpu_descriptor_handle(&uav_handle);
	}

	return reshade::hooks::call(ID3D12DeviceExt_GetCudaSurfaceObject, reshade::hooks::vtable_from_instance(device_ext) + 8)(device_ext, uav_handle, cuda_surface_handle);
}

HRESULT ID3D12DeviceExt2_GetCudaMergedTextureSamplerObject(IUnknown *device_ext, D3D12_GET_CUDA_MERGED_TEXTURE_SAMPLER_OBJECT_PARAMS *params)
{
	com_ptr<ID3D12Device> device;
	device_ext->QueryInterface(IID_PPV_ARGS(&device));
	assert(device != nullptr);

	if (const auto device_proxy = get_private_pointer_d3dx<D3D12Device>(device.get()))
	{
		device_proxy->try_convert_to_original_cpu_descriptor_handle(&params->texDesc);
		device_proxy->try_convert_to_original_cpu_descriptor_handle(&params->smpDesc);
	}

	return reshade::hooks::call(ID3D12DeviceExt2_GetCudaMergedTextureSamplerObject, reshade::hooks::vtable_from_instance(device_ext) + 14)(device_ext, params);
}

HRESULT ID3D12DeviceExt2_GetCudaIndependentDescriptorObject(IUnknown *device_ext, D3D12_GET_CUDA_INDEPENDENT_DESCRIPTOR_OBJECT_PARAMS *params)
{
	com_ptr<ID3D12Device> device;
	device_ext->QueryInterface(IID_PPV_ARGS(&device));
	assert(device != nullptr);

	if (const auto device_proxy = get_private_pointer_d3dx<D3D12Device>(device.get()))
	{
		device_proxy->try_convert_to_original_cpu_descriptor_handle(&params->desc);
	}

	return reshade::hooks::call(ID3D12DeviceExt2_GetCudaIndependentDescriptorObject, reshade::hooks::vtable_from_instance(device_ext) + 15)(device_ext, params);
}

#endif
