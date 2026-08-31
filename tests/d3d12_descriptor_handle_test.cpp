/*
 * Copyright (C) 2026 Patrick Mours
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Tests for the Direct3D 12 internal CPU descriptor handle encoding in
 * "source/d3d12/d3d12_descriptor_handle.hpp".
 *
 * These cover the conversion performed by 'device_impl::convert_to_original_cpu_descriptor_handle',
 * which is reached from the vkd3d extension interface hooks in "source/d3d12/d3d12_extensions.cpp".
 * Those hooks are entered with descriptor handles that were NOT necessarily created through the
 * ReShade device proxy, so the conversion has to be able to recognize a foreign handle.
 */

#include "d3d12_descriptor_handle.hpp"

#include <cinttypes>
#include <cstdio>
#include <vector>

using namespace reshade::d3d12;

static int g_failures = 0;

#define CHECK(cond) \
	do { \
		if (!(cond)) { \
			std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			++g_failures; \
		} \
	} while (false)

// Heap type values (D3D12_DESCRIPTOR_HEAP_TYPE)
constexpr uint64_t heap_type_cbv_srv_uav = 0;
constexpr uint64_t heap_type_sampler = 1;
// Heap flag values (D3D12_DESCRIPTOR_HEAP_FLAGS)
constexpr uint64_t heap_flag_shader_visible = 1;

// Stand-in for 'D3D12DescriptorHeap', built the same way 'D3D12DescriptorHeap::initialize_descriptor_base_handle' does
struct test_heap
{
	uint64_t internal_base_handle;
	uint64_t orig_base_handle;
	uint32_t handle_size;
	uint32_t num_descriptors;

	static test_heap create(size_t heap_index, uint64_t heap_type, uint64_t heap_flags, uint64_t orig_base_handle, uint32_t handle_size, uint32_t num_descriptors)
	{
		test_heap heap = {};
		heap.internal_base_handle = (static_cast<uint64_t>(heap_index) << heap_index_start) | heap_type | (heap_flags << 2);
		heap.orig_base_handle = orig_base_handle;
		heap.handle_size = handle_size;
		heap.num_descriptors = num_descriptors;
		return heap;
	}

	uint64_t handle_at(uint32_t descriptor_index) const
	{
		return internal_base_handle + static_cast<uint64_t>(descriptor_index) * handle_size;
	}
	uint64_t orig_handle_at(uint32_t descriptor_index) const
	{
		return orig_base_handle + static_cast<uint64_t>(descriptor_index) * handle_size;
	}
};

// Stand-in for 'device_impl::_descriptor_heaps'
struct test_device
{
	std::vector<test_heap> heaps;

	// Set when the conversion asked for a heap index that is not in 'heaps'. The equivalent lookup in
	// 'device_impl::convert_to_original_cpu_descriptor_handle' subscripts '_descriptor_heaps' directly,
	// so an index this lookup has to reject is an out-of-bounds read there unless the conversion both
	// bounds checks the index and honors the result.
	mutable bool unregistered_heap_lookup = false;
	mutable size_t unregistered_heap_index = 0;

	bool convert(uint64_t handle, uint64_t *out_handle) const
	{
		return convert_internal_cpu_descriptor_handle(handle,
			[this](size_t heap_index, descriptor_heap_handle_info &out_heap) {
				if (heap_index >= heaps.size())
				{
					unregistered_heap_lookup = true;
					unregistered_heap_index = heap_index;
					return false;
				}
				const test_heap &heap = heaps[heap_index];
				out_heap = { heap.internal_base_handle, heap.orig_base_handle, heap.handle_size, static_cast<uint64_t>(heap.num_descriptors) * heap.handle_size };
				return true;
			}, out_handle);
	}
};

// A device set up the way ReShade sets one up in a game: a couple of descriptor heaps of different types and sizes
static test_device create_test_device()
{
	test_device device;
	// Heap index 0 and 1 are the ones ReShade itself creates in 'device_impl::device_impl'
	device.heaps.push_back(test_heap::create(0, heap_type_cbv_srv_uav, heap_flag_shader_visible, 0x0000024A1C000000ull, 32, 50000));
	device.heaps.push_back(test_heap::create(1, heap_type_sampler, heap_flag_shader_visible, 0x0000024A1D000000ull, 32, 2048));
	device.heaps.push_back(test_heap::create(2, heap_type_cbv_srv_uav, 0, 0x0000024A1E000000ull, 32, 4096));
	device.heaps.push_back(test_heap::create(3, heap_type_cbv_srv_uav, 0, 0x0000024A1F000000ull, 32, 256));
	return device;
}

// Descriptor handles as vkd3d-proton hands them out: 'ID3D12DescriptorHeap::GetCPUDescriptorHandleForHeapStart'
// returns a pointer into a host allocation, so these are ordinary 64-bit pointers.
//
// This is what the vkd3d extension hooks see when a component that holds the ORIGINAL device (rather than the
// ReShade proxy) calls into them, which is what NVIDIA's "nvngx_dlss.dll" does under Proton. vkd3d-proton uses a
// single static vtable for 'ID3D12DeviceExt', so ReShade's hook is installed for every consumer in the process,
// not just for the ones that went through the proxy.
static const uint64_t native_vkd3d_handles[] = {
	0x00007F9C4A3B2000ull, // typical Wine/Linux mmap region
	0x00007F1234567890ull,
	0x000001A2B3C40000ull, // typical Windows heap allocation
	0x0000000140021000ull, // low allocation
	0x0000000000410000ull, // decodes to heap index 0, so there is no out-of-bounds access to notice
};

static void test_minted_handles_round_trip()
{
	std::printf("test_minted_handles_round_trip\n");

	const test_device device = create_test_device();

	for (const test_heap &heap : device.heaps)
	{
		const uint32_t indices[] = { 0, 1, 7, 255, heap.num_descriptors - 1 };
		for (const uint32_t descriptor_index : indices)
		{
			uint64_t converted = 0;
			CHECK(device.convert(heap.handle_at(descriptor_index), &converted));
			CHECK(converted == heap.orig_handle_at(descriptor_index));
		}
	}

	CHECK(!device.unregistered_heap_lookup);
}

static void test_heap_index_is_extracted_correctly()
{
	std::printf("test_heap_index_is_extracted_correctly\n");

	const test_device device = create_test_device();

	for (size_t heap_index = 0; heap_index < device.heaps.size(); ++heap_index)
	{
		CHECK(extract_descriptor_heap_index(device.heaps[heap_index].handle_at(0)) == heap_index);
		CHECK(extract_descriptor_heap_index(device.heaps[heap_index].handle_at(17)) == heap_index);
	}
}

// This is the reproduction.
//
// The vkd3d extension hooks convert every handle they are given, so a handle that ReShade never
// minted is decoded as if it had ReShade's internal layout. The resulting heap index is meaningless:
// it either points past the end of 'device_impl::_descriptor_heaps' (an out-of-bounds read, which
// only an assert catches, so release builds read whatever happens to be there), or it happens to
// land on an unrelated heap and the conversion silently returns a handle for the wrong descriptor.
//
// Either way the caller ends up with a handle that does not refer to the resource it asked about.
static void test_foreign_handles_are_not_converted()
{
	std::printf("test_foreign_handles_are_not_converted\n");

	for (const uint64_t native_handle : native_vkd3d_handles)
	{
		test_device device = create_test_device();

		uint64_t converted = 0;
		const bool did_convert = device.convert(native_handle, &converted);

		std::printf("  handle 0x%016" PRIx64 " -> heap index %zu (of %zu registered heaps)%s\n",
			native_handle,
			extract_descriptor_heap_index(native_handle),
			device.heaps.size(),
			device.unregistered_heap_lookup ? " (would be an out-of-bounds read of _descriptor_heaps)" : "");

		// A handle ReShade did not mint must be reported as unconvertible, so that callers can pass it through untouched
		CHECK(!did_convert);

		// It must certainly never be turned into a different, plausible looking handle
		CHECK(converted == 0);
	}
}

// A foreign handle whose bits happen to decode to a valid heap index is the dangerous case: there is
// no out-of-bounds access to notice, just a wrong handle. Check that such a handle is rejected too.
static void test_foreign_handle_with_in_range_heap_index()
{
	std::printf("test_foreign_handle_with_in_range_heap_index\n");

	test_device device = create_test_device();

	// Sits inside heap index 2's bit range, but is not a descriptor of that heap:
	// the offset is past the end of the heap and is not a multiple of the descriptor size
	const uint64_t foreign_handle = (uint64_t { 2 } << heap_index_start) | 0x00FFFFF4ull;

	CHECK(extract_descriptor_heap_index(foreign_handle) < device.heaps.size());

	uint64_t converted = 0;
	CHECK(!device.convert(foreign_handle, &converted));
	CHECK(!device.unregistered_heap_lookup);
	CHECK(converted == 0);
}

int main()
{
	std::printf("heap_index_start = %zu, descriptor_offset_mask = 0x%016" PRIx64 "\n\n", heap_index_start, descriptor_offset_mask);

	test_minted_handles_round_trip();
	test_heap_index_is_extracted_correctly();
	test_foreign_handles_are_not_converted();
	test_foreign_handle_with_in_range_heap_index();

	if (g_failures != 0)
	{
		std::printf("\n%d check(s) FAILED\n", g_failures);
		return 1;
	}

	std::printf("\nall checks passed\n");
	return 0;
}
