#if defined(BT_CLIENT)

#include "Islands.h"

#include "Frame/CellStaticData.h"
#include "Frame/IslandChainPlacement.h"

namespace engine
{

Islands::Islands()
: common::Singleton<Islands>(gpIslands, this)
{
	// The record-once terrain CB binds this arena once. Template mesh residency changes only its
	// sub-allocation offsets in indirect commands, never this VkBuffer handle. Its size must hold every island template
	// mesh resident at once.
	mIslandMeshArena.Create(
	{
		.name = "IslandMeshArena",
		.flags = {BufferFlags::kIndexVertex, BufferFlags::kDeviceLocal},
		.vkIndexType = VK_INDEX_TYPE_UINT32,
		.iVertexStride = static_cast<int64_t>(2 * sizeof(float)),
		.iDataSize = game::kiIslandMeshArenaBytes,
	});
	VmaVirtualBlockCreateInfo vmaVirtualBlockCreateInfo
	{
		.size = static_cast<VkDeviceSize>(game::kiIslandMeshArenaBytes),
	};
	CHECK_VK(vmaCreateVirtualBlock(&vmaVirtualBlockCreateInfo, &mIslandMeshVirtualBlock));

	miTemplateCount = std::ssize(gpIslandTerrain->mIslandCrcsSorted);
	ASSERT(miTemplateCount > 0);
	// Slot 0 is the reserved neutral placeholder (miNextTextureSlot starts at 1), so the usable budget
	// is kiMaxIslands - 1 real templates.
	ASSERT(miTemplateCount < shaders::kiMaxIslands);

	// SSBO + indirect buffers are buffered per framebuffer: one instance per framebuffer index (kiMaxFramebuffers),
	// all created once here and indexed by gpSwapchainManager->miFramebufferIndex thereafter. This keeps the
	// per-frame host rewrite in UpdateActiveIslands off the memory an in-flight frame is still GPU-reading.
	// All kiMaxFramebuffers instances are allocated regardless of the live framebuffer count so any index
	// stays valid across a swapchain recreation that changes the count (mpIslands is not rebuilt then).
	int64_t iStorageBufferEntryCount = kiMaxActivePlacements;
	int64_t iIndirectSize = miTemplateCount * static_cast<int64_t>(sizeof(VkDrawIndexedIndirectCommand));

	for (int64_t i = 0; i < kiMaxFramebuffers; ++i)
	{
		// SSBO: one shared kiMaxActivePlacements-entry arena. Zero-initialized — every slot is a zero-width
		// quad until UpdateActiveIslands writes a real placement, which produces a degenerate triangle the
		// vertex shader culls.
		mIslandsStorageBuffers.at(i).Create(
		{
			.name = "Islands",
			.flags = {BufferFlags::kStorage, BufferFlags::kHostVisible},
			.iCount = iStorageBufferEntryCount,
			.iVertexStride = sizeof(shaders::AxisAlignedQuadLayout),
			.iDataSize = iStorageBufferEntryCount * static_cast<int64_t>(sizeof(shaders::AxisAlignedQuadLayout)),
		});
		std::memset(mIslandsStorageBuffers.at(i).mpMappedMemory, 0, static_cast<size_t>(iStorageBufferEntryCount) * sizeof(shaders::AxisAlignedQuadLayout));

		// Per-template VkDrawIndexedIndirectCommand buffer, rewritten per frame by UpdateActiveIslands.
		VmaAllocationInfo vmaAllocationInfo {};
		Buffer::CreateBuffer("IslandsIndirect", iIndirectSize, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, mIslandsIndirectVkBuffers.at(i), mIslandsIndirectVmaAllocations.at(i), &vmaAllocationInfo);
		mppIslandsIndirectMappedVkDrawIndexedIndirectCommands.at(i) = static_cast<VkDrawIndexedIndirectCommand*>(vmaAllocationInfo.pMappedData);

		for (int64_t j = 0; j < miTemplateCount; ++j)
		{
			mppIslandsIndirectMappedVkDrawIndexedIndirectCommands.at(i)[j] = VkDrawIndexedIndirectCommand
			{
				.indexCount = 0,
				.instanceCount = 0,
				.firstIndex = 0,
				.vertexOffset = 0,
			};
		}
	}
}

Islands::~Islands()
{
	vmaClearVirtualBlock(mIslandMeshVirtualBlock);
	vmaDestroyVirtualBlock(mIslandMeshVirtualBlock);
	mIslandMeshArena.Destroy();

	// SSBO buffers (std::array<Buffer>) free via RAII; the manually-allocated indirect buffers do not.
	for (int64_t i = 0; i < kiMaxFramebuffers; ++i)
	{
		vmaDestroyBuffer(gpDeviceManager->mpAllocator, mIslandsIndirectVkBuffers.at(i), mIslandsIndirectVmaAllocations.at(i));
	}
}

bool Islands::AllocateMeshRanges(int64_t iIndexSize, int64_t iVertexSize, VmaVirtualAllocation& rIndexAllocation, int64_t& riIndexOffset, VmaVirtualAllocation& rVertexAllocation, int64_t& riVertexOffset)
{
	VmaVirtualAllocation vmaIndexAllocation = VK_NULL_HANDLE;
	VkDeviceSize vkIndexOffset = 0;
	VmaVirtualAllocationCreateInfo indexAllocationCreateInfo
	{
		.size = static_cast<VkDeviceSize>(iIndexSize),
		.alignment = sizeof(uint32_t),
	};
	if (vmaVirtualAllocate(mIslandMeshVirtualBlock, &indexAllocationCreateInfo, &vmaIndexAllocation, &vkIndexOffset) != VK_SUCCESS)
	{
		return false;
	}

	VmaVirtualAllocation vmaVertexAllocation = VK_NULL_HANDLE;
	VkDeviceSize vkVertexOffset = 0;
	VmaVirtualAllocationCreateInfo vertexAllocationCreateInfo
	{
		.size = static_cast<VkDeviceSize>(iVertexSize),
		.alignment = 2 * sizeof(float),
	};
	if (vmaVirtualAllocate(mIslandMeshVirtualBlock, &vertexAllocationCreateInfo, &vmaVertexAllocation, &vkVertexOffset) != VK_SUCCESS)
	{
		vmaVirtualFree(mIslandMeshVirtualBlock, vmaIndexAllocation);
		return false;
	}

	rIndexAllocation = vmaIndexAllocation;
	riIndexOffset = static_cast<int64_t>(vkIndexOffset);
	rVertexAllocation = vmaVertexAllocation;
	riVertexOffset = static_cast<int64_t>(vkVertexOffset);
	return true;
}

void Islands::FreeMeshRanges(VmaVirtualAllocation vmaIndexAllocation, VmaVirtualAllocation vmaVertexAllocation)
{
	ASSERT(vmaIndexAllocation != VK_NULL_HANDLE);
	ASSERT(vmaVertexAllocation != VK_NULL_HANDLE);
	vmaVirtualFree(mIslandMeshVirtualBlock, vmaIndexAllocation);
	vmaVirtualFree(mIslandMeshVirtualBlock, vmaVertexAllocation);
	++miMeshArenaCapacityGeneration;
}

std::unique_ptr<StagingBuffer> Islands::UploadMesh(VkCommandBuffer vkCommandBuffer, int64_t iIndexOffset, std::span<const std::byte> indexData, int64_t iVertexOffset, std::span<const std::byte> vertexData)
{
	ASSERT(iIndexOffset >= 0 && iIndexOffset <= game::kiIslandMeshArenaBytes && std::ssize(indexData) <= game::kiIslandMeshArenaBytes - iIndexOffset);
	ASSERT(iVertexOffset >= 0 && iVertexOffset <= game::kiIslandMeshArenaBytes && std::ssize(vertexData) <= game::kiIslandMeshArenaBytes - iVertexOffset);
	DeviceLocalBufferUpload pUploads[]
	{
		{.pData = indexData.data(), .iDestinationOffset = iIndexOffset, .iSize = std::ssize(indexData)},
		{.pData = vertexData.data(), .iDestinationOffset = iVertexOffset, .iSize = std::ssize(vertexData)},
	};
	return Buffer::RecordUploadToDeviceLocal(vkCommandBuffer, mIslandMeshArena.mDeviceLocalVkBuffer, pUploads);
}

void Islands::RetireMeshRanges(VmaVirtualAllocation vmaIndexAllocation, VmaVirtualAllocation vmaVertexAllocation)
{
	// Heap: the entry persists across frames; retired inside Graphics::UpdateFrameResidency.
	ScopedSuppressAllocationTracking suppress;
	uint32_t uiAllFramebuffersMask = (1ui32 << static_cast<uint32_t>(std::ssize(gpSwapchainManager->mFramebuffers))) - 1ui32;
	mRetiredMeshRanges.push_back({.vmaIndexAllocation = vmaIndexAllocation, .vmaVertexAllocation = vmaVertexAllocation, .uiFramebufferMask = uiAllFramebuffersMask});
}

bool Islands::HasRetiredMeshRanges() const
{
	return !mRetiredMeshRanges.empty();
}

void Islands::MarkFramebufferWaited(int64_t iFramebuffer)
{
	uint32_t uiClearMask = ~(1ui32 << static_cast<uint32_t>(iFramebuffer));
	for (RetiredMeshRanges& rRetired : mRetiredMeshRanges)
	{
		rRetired.uiFramebufferMask &= uiClearMask;
	}
}

void Islands::FreeUnheldRetiredMeshRanges()
{
	std::erase_if(mRetiredMeshRanges, [this](const RetiredMeshRanges& rRetired)
	{
		if (rRetired.uiFramebufferMask != 0)
		{
			return false;
		}
		FreeMeshRanges(rRetired.vmaIndexAllocation, rRetired.vmaVertexAllocation);
		return true;
	});
}

void Islands::FreeAllRetiredMeshRanges()
{
	for (const RetiredMeshRanges& rRetired : mRetiredMeshRanges)
	{
		FreeMeshRanges(rRetired.vmaIndexAllocation, rRetired.vmaVertexAllocation);
	}
	mRetiredMeshRanges.clear();
}

void Islands::UpdateActiveIslands(std::span<const CellStaticData* const> activeCells)
{
	// Write only the framebuffer instance the current frame's world draw consumes; a world-hidden frame writes it but draws nothing.
	// miFramebufferIndex was set by the trailing AcquireNextImage of the prior render (Graphics.cpp); it is the index RenderGlobal
	// reads on a world frame and the record-once CB for that framebuffer binds, and is stable until this frame's
	// submission. The caller, RenderGlobal or RenderUiPresentAcquire, has just waited this framebuffer's fence, so the prior
	// frame's GPU read of this instance has finished; this frame's render is not yet submitted — hence no host/GPU race.
	int64_t iFramebuffer = gpSwapchainManager->miFramebufferIndex;
	Buffer& rStorageBuffer = mIslandsStorageBuffers.at(iFramebuffer);
	VkDrawIndexedIndirectCommand* pVkIndirect = mppIslandsIndirectMappedVkDrawIndexedIndirectCommands.at(iFramebuffer);

	// Per-template reference counts reset each frame. Templates with reference count zero for
	// kiGraceRenderFrames become eviction candidates in Graphics::UpdateFrameResidency's next post-fence EvictionSweep.
	// Mesh draw ranges come from residency state, so a range retired by eviction leaves this framebuffer's
	// record before its next submission, and a restored range enters it only after the frame that recorded its copy.
	for (auto& [rCrc, rTemplate] : gpIslandTerrain->mIslands)
	{
		rTemplate.iReferenceCount = 0;
		bool bMeshResident = rTemplate.eMeshResidency == IslandMeshResidency::kResident;
		VkDrawIndexedIndirectCommand& rVkIndirect = pVkIndirect[rTemplate.iTemplateArrayIndex];
		rVkIndirect.indexCount = bMeshResident ? static_cast<uint32_t>(rTemplate.iMeshIndexCount) : 0;
		rVkIndirect.firstIndex = bMeshResident ? static_cast<uint32_t>(rTemplate.iMeshIndexOffset / static_cast<int64_t>(sizeof(uint32_t))) : 0;
		rVkIndirect.vertexOffset = bMeshResident ? static_cast<int32_t>(rTemplate.iMeshVertexOffset / static_cast<int64_t>(2 * sizeof(float))) : 0;
	}

	auto pStorageBufferQuads = reinterpret_cast<shaders::AxisAlignedQuadLayout*>(rStorageBuffer.mpMappedMemory);
	int64_t iPreviousWrittenTotal = mLastWrittenCounts.at(iFramebuffer);

	// Counting, prefix, and emission cursors are per-frame scratch in one contiguous thread-workbuffer
	// reservation. Keeping them in one reservation ensures a possible workbuffer grow happens before any
	// derived pointer is taken; the first two counts then stay immutable through emission so the indirect
	// record and final stale-tail clear use the same totals that established each run's base.
	int64_t iTemplateArrayBytes = miTemplateCount * static_cast<int64_t>(sizeof(uint32_t));
	auto perTemplateScratch = common::gpThreadLocal->mWorkbuffer.PushBuffer<uint32_t*>(5 * iTemplateArrayBytes);
	uint32_t* puiPerTemplateMeshVisibleCount = perTemplateScratch.mpData;
	uint32_t* puiPerTemplateTotalCount = perTemplateScratch.mpData + miTemplateCount;
	uint32_t* puiPerTemplateBase = puiPerTemplateTotalCount + miTemplateCount;
	uint32_t* puiPerTemplateVisibleEmitCount = puiPerTemplateBase + miTemplateCount;
	uint32_t* puiPerTemplateOffscreenEmitCount = puiPerTemplateVisibleEmitCount + miTemplateCount;
	std::memset(puiPerTemplateMeshVisibleCount, 0, static_cast<size_t>(iTemplateArrayBytes));
	std::memset(puiPerTemplateTotalCount, 0, static_cast<size_t>(iTemplateArrayBytes));
	std::memset(puiPerTemplateBase, 0, static_cast<size_t>(iTemplateArrayBytes));
	std::memset(puiPerTemplateVisibleEmitCount, 0, static_cast<size_t>(iTemplateArrayBytes));
	std::memset(puiPerTemplateOffscreenEmitCount, 0, static_cast<size_t>(iTemplateArrayBytes));

	// mf4RenderVisibleArea bounds Z=0 and above; scaling it about the eye XY maps it onto the sea floor. Under tilt the
	// eye XY can lie outside the rectangle, so each edge takes the outer of both, covering every vertex in between.
	XMFLOAT4A f4EyePosition {};
	XMStoreFloat4A(&f4EyePosition, engine::gpCamera->mVecEyePosition);
	float fSeaFloorScale = (f4EyePosition.z - gpIslandTerrain->mfSeaFloorElevation) / f4EyePosition.z;
	XMFLOAT4 f4MeshVisibleArea = engine::gpCamera->mf4RenderVisibleArea;
	f4MeshVisibleArea.x = std::min(f4MeshVisibleArea.x, f4EyePosition.x + (f4MeshVisibleArea.x - f4EyePosition.x) * fSeaFloorScale);
	f4MeshVisibleArea.y = std::max(f4MeshVisibleArea.y, f4EyePosition.y + (f4MeshVisibleArea.y - f4EyePosition.y) * fSeaFloorScale);
	f4MeshVisibleArea.z = std::max(f4MeshVisibleArea.z, f4EyePosition.x + (f4MeshVisibleArea.z - f4EyePosition.x) * fSeaFloorScale);
	f4MeshVisibleArea.w = std::min(f4MeshVisibleArea.w, f4EyePosition.y + (f4MeshVisibleArea.w - f4EyePosition.y) * fSeaFloorScale);

	// Placement positions are local to the cell that owns them, so every pass below resolves that cell's offset from
	// the camera cell once and hands it to the visibility test and the emission that consume the position.
	auto IsMeshVisible = [&](const IslandPlacement& rPlacement, const IslandTemplate& rTemplate, XMFLOAT2 f2Offset)
	{
		float fRadius = 0.5f * std::hypot(rTemplate.fQuadFootprintX, rTemplate.fQuadFootprintY);
		XMFLOAT4 f4Position {rPlacement.f2WorldPosition.x + f2Offset.x, rPlacement.f2WorldPosition.y + f2Offset.y, 0.0f, 1.0f};
		return engine::gpCamera->InVisibleArea(f4MeshVisibleArea, f4Position, fRadius, fRadius, fRadius, fRadius);
	};

	// Count each active placement, and the mesh-visible ones with the visibility predicate the emission pass uses.
	// Acquire residency and texture slots once per placement; write placements after all per-template bases are known.
	for (const CellStaticData* pStaticData : activeCells)
	{
		const CellStaticData& rStaticData = *pStaticData;
		XMFLOAT2 f2Offset = MakeRenderBasis(rStaticData.coordinate, engine::gpCamera->mBasisCoordinate).f2Offset;
		for (const IslandPlacement& rPlacement : rStaticData.islands)
		{
			IslandTemplate& rTemplate = gpIslandTerrain->mIslands.at(rPlacement.islandCrc);
			int64_t iTemplate = rTemplate.iTemplateArrayIndex;
			ASSERT(iTemplate >= 0 && iTemplate < miTemplateCount);
			++rTemplate.iReferenceCount;
			rTemplate.iLastUsedRenderFrame = gpGraphics->miFrameCounter;
			std::ignore = gpIslandTerrainResidency->AcquireTextureSlot(rPlacement.islandCrc);
			++puiPerTemplateTotalCount[iTemplate];
			if (IsMeshVisible(rPlacement, rTemplate, f2Offset))
			{
				++puiPerTemplateMeshVisibleCount[iTemplate];
			}
		}
	}

	// Check the aggregate before publishing any indirect command. A malformed placement set must not expose
	// a firstInstance/instanceCount pair that addresses beyond the shared SSBO arena.
	int64_t iCurrentWrittenTotal = 0;
	for (int64_t i = 0; i < miTemplateCount; ++i)
	{
		iCurrentWrittenTotal += puiPerTemplateTotalCount[i];
	}
	ASSERT(iCurrentWrittenTotal <= kiMaxActivePlacements);

	// Exclusive prefix sum of per-template totals establishes each contiguous run in the shared arena.
	// firstInstance and the mesh-visible instanceCount are refreshed for every template, including zero-count
	// templates, in the acquired framebuffer's indirect buffer only.
	int64_t iCurrentWrittenOffset = 0;
	for (int64_t i = 0; i < miTemplateCount; ++i)
	{
		puiPerTemplateBase[i] = static_cast<uint32_t>(iCurrentWrittenOffset);
		pVkIndirect[i].firstInstance = puiPerTemplateBase[i];
		pVkIndirect[i].instanceCount = puiPerTemplateMeshVisibleCount[i];
		iCurrentWrittenOffset += puiPerTemplateTotalCount[i];
	}

	// A mesh-visible placement takes the next slot of its template's mesh-visible prefix, so the indirect terrain draw consumes
	// exactly that prefix; an offscreen one takes the next slot after it. Mesh-visible placements always remain in the prefix so
	// TerrainElevation covers every terrain mesh instance, while the full subscribed set remains available to ShadowElevation.
	auto EmitPlacement = [&](const IslandPlacement& rPlacement, const IslandTemplate& rTemplate, XMFLOAT2 f2Offset, bool bMeshVisible)
	{
		int64_t iTemplate = rTemplate.iTemplateArrayIndex;
		ASSERT(iTemplate >= 0 && iTemplate < miTemplateCount);
		uint32_t& ruiEmitCount = bMeshVisible ? puiPerTemplateVisibleEmitCount[iTemplate] : puiPerTemplateOffscreenEmitCount[iTemplate];
		int64_t iSlotInTemplate = bMeshVisible ? ruiEmitCount : puiPerTemplateMeshVisibleCount[iTemplate] + ruiEmitCount;
		int64_t iStorageBufferIndex = static_cast<int64_t>(puiPerTemplateBase[iTemplate]) + iSlotInTemplate;
		if (iStorageBufferIndex >= kiMaxActivePlacements)
		{
			// Placement indices must stay below kiMaxActivePlacements to keep writes within the shared arena.
			ASSERT(false);
			std::unreachable();
		}

		shaders::AxisAlignedQuadLayout& rQuad = pStorageBufferQuads[iStorageBufferIndex];

		rQuad.f4VertexRect.x = rPlacement.f2WorldPosition.x + f2Offset.x - 0.5f * rTemplate.fQuadFootprintX;
		rQuad.f4VertexRect.y = rPlacement.f2WorldPosition.y + f2Offset.y + 0.5f * rTemplate.fQuadFootprintY;
		rQuad.f4VertexRect.z = rTemplate.fQuadFootprintX;
		rQuad.f4VertexRect.w = -rTemplate.fQuadFootprintY;

		rQuad.f4TextureRect.x = 0.0f;
		rQuad.f4TextureRect.z = 1.0f;
		rQuad.f4TextureRect.y = 0.0f;
		rQuad.f4TextureRect.w = 1.0f;

		// TerrainElevation.frag reads .x as height bias (0) and .yz as the island footprint in meters for crop-edge masking.
		rQuad.f4Parameters = XMFLOAT4 {0.0f, rTemplate.fQuadFootprintX, rTemplate.fQuadFootprintY, 0.0f};
		rQuad.fRotation = rPlacement.fRotation;
		// Texture slots were acquired in the counting loop; reuse the template-owned slot without touching residency.
		rQuad.uiTextureSlot = static_cast<uint32_t>(rTemplate.iTextureSlot);

		++ruiEmitCount;
	};

	for (const CellStaticData* pStaticData : activeCells)
	{
		const CellStaticData& rStaticData = *pStaticData;
		XMFLOAT2 f2Offset = MakeRenderBasis(rStaticData.coordinate, engine::gpCamera->mBasisCoordinate).f2Offset;
		for (const IslandPlacement& rPlacement : rStaticData.islands)
		{
			const IslandTemplate& rTemplate = gpIslandTerrain->mIslands.at(rPlacement.islandCrc);
			EmitPlacement(rPlacement, rTemplate, f2Offset, IsMeshVisible(rPlacement, rTemplate, f2Offset));
		}
	}

	for (int64_t i = 0; i < miTemplateCount; ++i)
	{
		ASSERT(puiPerTemplateVisibleEmitCount[i] == puiPerTemplateMeshVisibleCount[i] && puiPerTemplateMeshVisibleCount[i] + puiPerTemplateOffscreenEmitCount[i] == puiPerTemplateTotalCount[i]);
	}

	if (iCurrentWrittenTotal < iPreviousWrittenTotal)
	{
		// The current run overwrote [0, iCurrentWrittenTotal). Clear only the stale tail from this frame's
		// total through the previous total; the prepasses draw the entire fixed arena and would otherwise see
		// placements left by the prior population of this framebuffer instance.
		std::memset(&pStorageBufferQuads[static_cast<size_t>(iCurrentWrittenTotal)], 0, static_cast<size_t>(iPreviousWrittenTotal - iCurrentWrittenTotal) * sizeof(shaders::AxisAlignedQuadLayout));
	}
	mLastWrittenCounts.at(iFramebuffer) = iCurrentWrittenTotal;
}

} // namespace engine

#endif // BT_CLIENT
