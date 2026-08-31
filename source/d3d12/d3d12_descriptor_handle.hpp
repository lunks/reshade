/*
 * Copyright (C) 2026 Patrick Mours
 * SPDX-License-Identifier: BSD-3-Clause
 */

#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

// This header deliberately only depends on the standard library, so that the descriptor handle
// encoding can be exercised by tests without a Direct3D 12 device (see 'tests/d3d12_descriptor_handle_test.cpp').

namespace reshade::d3d12
{
	// Internal CPU descriptor handles are generated in 'D3D12DescriptorHeap::initialize_descriptor_base_handle' with the following format:
	//   Bit  0 -  1: Heap type
	//   Bit  2 -  2: Heap flags
	//   Bit  3 - 27: Descriptor offset in bytes
	//   Bit 28 - 55: Heap index
	//   Bit 56 - 63: Extra data
#if SIZE_MAX > 0xFFFFFFFFull
	constexpr size_t heap_index_start = 28;
#else
	// Make a bit more space for the heap index in descriptor handles, at the cost of less space for the descriptor index, due to overall limit of only 32-bit being available
	constexpr size_t heap_index_start = 24;
#endif

	// Guard against the preprocessor condition above disagreeing with the actual pointer size
	static_assert(heap_index_start == (sizeof(size_t) > 4 ? 28 : 24), "Descriptor handle heap index does not match pointer size");

	// Mask selecting the descriptor offset bits of an internal CPU descriptor handle (the heap type and flag bits are excluded)
	constexpr uint64_t descriptor_offset_mask = ((1ull << heap_index_start) - 1) ^ 0x7;

	// Everything needed to translate an internal CPU descriptor handle of a single descriptor heap back to the original one
	struct descriptor_heap_handle_info
	{
		// Value of 'D3D12DescriptorHeap::_internal_base_cpu_handle'
		uint64_t internal_base_handle;
		// Value of 'D3D12DescriptorHeap::_orig_base_cpu_handle'
		uint64_t orig_base_handle;
		// Size of a single descriptor in this heap, in bytes
		uint64_t handle_size;
		// Size of the entire heap, in bytes
		uint64_t size_in_bytes;
	};

	inline size_t extract_descriptor_heap_index(uint64_t handle)
	{
		return static_cast<size_t>((handle >> heap_index_start) & 0xFFFFFFF);
	}

	/// <summary>
	/// Converts an internal CPU descriptor handle back to the original one.
	/// </summary>
	/// <param name="handle">Internal CPU descriptor handle to convert.</param>
	/// <param name="get_heap">Callback of the form <c>bool(size_t heap_index, descriptor_heap_handle_info &amp;out)</c> looking up a registered descriptor heap by index.</param>
	/// <param name="out_handle">Pointer to a variable that is set to the original CPU descriptor handle.</param>
	/// <returns><see langword="true"/> if the conversion succeeded, <see langword="false"/> otherwise.</returns>
	template <typename GetHeap>
	inline bool convert_internal_cpu_descriptor_handle(uint64_t handle, GetHeap &&get_heap, uint64_t *out_handle)
	{
		const size_t heap_index = extract_descriptor_heap_index(handle);

		descriptor_heap_handle_info heap = {};
		const bool heap_exists = get_heap(heap_index, heap);
		assert(heap_exists);
		static_cast<void>(heap_exists);

		*out_handle = heap.orig_base_handle + (handle & descriptor_offset_mask);
		return true;
	}
}
