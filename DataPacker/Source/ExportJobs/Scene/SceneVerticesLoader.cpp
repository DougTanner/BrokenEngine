#include "SceneVerticesLoader.h"

#include "ExportJobs/SourceReadValidation.h"


// Fetches a primitive vertex attribute as a typed pointer + element stride (in units of T).
// Returns {nullptr, 0} when the attribute is absent. Throws when the accessor's component count or element
// count differs from iComponentCount or uiVertexCount, or when reading iComponentCount values of T for each
// of uiVertexCount vertices would leave the accessor's buffer view or buffer.
template <typename T>
static std::pair<const T*, int64_t> FindAttribute(const tinygltf::Primitive& rPrimitive, const tinygltf::Model& rModel, std::string_view attributeName, size_t uiVertexCount, int64_t iComponentCount)
{
	static_assert(std::is_trivially_copyable_v<T>, "Type must be trivially copyable");
	auto it = rPrimitive.attributes.find(std::string(attributeName));
	if (it == rPrimitive.attributes.end())
	{
		return {nullptr, 0};
	}

	const tinygltf::Accessor& rAccessor = rModel.accessors.at(it->second);
	if (tinygltf::GetNumComponentsInType(static_cast<uint32_t>(rAccessor.type)) != iComponentCount)
	{
		throw std::runtime_error(std::format("{} accessor type {} does not have {} components", attributeName, rAccessor.type, iComponentCount));
	}
	if (rAccessor.count != uiVertexCount)
	{
		throw std::runtime_error(std::format("{} accessor count {} differs from the vertex count {}", attributeName, rAccessor.count, uiVertexCount));
	}
	if constexpr (std::is_same_v<T, float>)
	{
		ASSERT(rAccessor.componentType == TINYGLTF_COMPONENT_TYPE_FLOAT);
	}
	else if constexpr (std::is_same_v<T, uint16_t>)
	{
		ASSERT(rAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT);
	}
	const tinygltf::BufferView& rBufferView = rModel.bufferViews.at(rAccessor.bufferView);

	int64_t iByteStride = rAccessor.ByteStride(rBufferView);
	if (iByteStride == -1)
	{
		throw std::runtime_error(std::format("{} accessor has an invalid byte stride", attributeName));
	}
	RequireSourceExtent(rModel.buffers.at(rBufferView.buffer).data.size(), rBufferView.byteOffset, rBufferView.byteLength, attributeName);
	uintmax_t uiAccessorBytes = 0;
	if (uiVertexCount != 0)
	{
		uiAccessorBytes = AddSourceBytes(MultiplySourceBytes(uiVertexCount - 1, static_cast<size_t>(iByteStride), attributeName), static_cast<uintmax_t>(iComponentCount * static_cast<int64_t>(sizeof(T))), attributeName);
	}
	RequireSourceExtent(rBufferView.byteLength, rAccessor.byteOffset, uiAccessorBytes, attributeName);

	const T* pData = reinterpret_cast<const T*>(&(rModel.buffers.at(rBufferView.buffer).data.at(rAccessor.byteOffset + rBufferView.byteOffset)));
	return {pData, iByteStride / static_cast<int64_t>(sizeof(T))};
}

// Composes a glTF node's local transform: either the TRS triple (scale * rotation * translation) or
// the explicit 16-element matrix (glTF stores column-major; loading as row-major puts translation in
// row 3, which is correct for DirectXMath). Identity when the node carries neither.
static XMMATRIX NodeLocalMatrix(const tinygltf::Node& rNode)
{
	bool bHasTRS = std::ssize(rNode.translation) == 3 || std::ssize(rNode.rotation) == 4 || std::ssize(rNode.scale) == 3;
	bool bHasMatrix = std::ssize(rNode.matrix) == 16;

	if (bHasTRS)
	{
		XMVECTOR vecTranslation = std::ssize(rNode.translation) == 3 ? XMVectorSet(static_cast<float>(rNode.translation.at(0)), static_cast<float>(rNode.translation.at(1)), static_cast<float>(rNode.translation.at(2)), 0.0f) : XMVectorZero();
		XMVECTOR vecRotation = std::ssize(rNode.rotation) == 4 ? XMVectorSet(static_cast<float>(rNode.rotation.at(0)), static_cast<float>(rNode.rotation.at(1)), static_cast<float>(rNode.rotation.at(2)), static_cast<float>(rNode.rotation.at(3))) : XMQuaternionIdentity();
		XMVECTOR vecScale = std::ssize(rNode.scale) == 3 ? XMVectorSet(static_cast<float>(rNode.scale.at(0)), static_cast<float>(rNode.scale.at(1)), static_cast<float>(rNode.scale.at(2)), 1.0f) : XMVectorSet(1.0f, 1.0f, 1.0f, 1.0f);

		return XMMatrixScalingFromVector(vecScale) * XMMatrixRotationQuaternion(vecRotation) * XMMatrixTranslationFromVector(vecTranslation);
	}

	if (bHasMatrix)
	{
		// glTF stores matrices in column-major order, DirectXMath uses row-major
		// Loading column-major data as row-major puts translation into row 3, which is correct for DirectXMath
		return XMMATRIX(static_cast<float>(rNode.matrix.at(0)), static_cast<float>(rNode.matrix.at(1)), static_cast<float>(rNode.matrix.at(2)), static_cast<float>(rNode.matrix.at(3)), static_cast<float>(rNode.matrix.at(4)), static_cast<float>(rNode.matrix.at(5)), static_cast<float>(rNode.matrix.at(6)), static_cast<float>(rNode.matrix.at(7)), static_cast<float>(rNode.matrix.at(8)), static_cast<float>(rNode.matrix.at(9)), static_cast<float>(rNode.matrix.at(10)), static_cast<float>(rNode.matrix.at(11)), static_cast<float>(rNode.matrix.at(12)), static_cast<float>(rNode.matrix.at(13)), static_cast<float>(rNode.matrix.at(14)), static_cast<float>(rNode.matrix.at(15)));
	}

	return XMMatrixIdentity();
}

// Primitives sharing a source material need separate entries when their mesh nodes or skinning modes differ,
// so each draw uses one mesh transform and one deformation path.
int64_t ResolveEffectiveMaterial(std::vector<Material>& rMaterials, std::vector<MaterialNodeInfo>& rMaterialNodeInfos, MaterialNodeMap& rMaterialNodeMap, int64_t iOriginalMaterial, int64_t iCurrentNodeIndex, bool bHasSkinning, const XMMATRIX& rMatMeshWorld)
{
	std::tuple<int64_t, int64_t, bool> key = std::make_tuple(iOriginalMaterial, iCurrentNodeIndex, bHasSkinning);
	auto it = rMaterialNodeMap.find(key);

	if (it != rMaterialNodeMap.end())
	{
		return it->second;
	}

	if (rMaterialNodeInfos.at(static_cast<size_t>(iOriginalMaterial)).iNodeIndex < 0)
	{
		// Original material not yet used - use it directly
		rMaterialNodeMap.insert_or_assign(key, iOriginalMaterial);
		rMaterialNodeInfos.at(static_cast<size_t>(iOriginalMaterial)).bHasSkinning = bHasSkinning;
		rMaterialNodeInfos.at(static_cast<size_t>(iOriginalMaterial)).iNodeIndex = iCurrentNodeIndex;
		rMaterialNodeInfos.at(static_cast<size_t>(iOriginalMaterial)).matMeshWorld = rMatMeshWorld;
		return iOriginalMaterial;
	}

	// Original material claimed by another node or deformation mode - create a new split material
	int64_t iEffectiveMaterial = std::ssize(rMaterials);
	rMaterialNodeMap.insert_or_assign(key, iEffectiveMaterial);
	rMaterials.emplace_back();
	MaterialNodeInfo newInfo;
	newInfo.bHasSkinning = bHasSkinning;
	newInfo.iNodeIndex = iCurrentNodeIndex;
	newInfo.matMeshWorld = rMatMeshWorld;
	newInfo.iOriginalMaterialIndex = iOriginalMaterial;
	rMaterialNodeInfos.push_back(newInfo);
	LOG(kDefault, kVerbose, "  Split material {} for node {} -> new material {}", iOriginalMaterial, iCurrentNodeIndex, iEffectiveMaterial);
	return iEffectiveMaterial;
}

// NORMAL and TANGENT pass the packed value, not the source: a finite source whose squared length overflows also
// normalizes to NaN, and NaN reaches the shaders. TEXCOORD_n and WEIGHTS_0 are packed unchanged, so they pass the source.
static void RequireFiniteComponents(std::span<const float> components, std::string_view attributeName, int64_t iPrimitive, int64_t iVertex)
{
	for (const auto& [k, rfComponent] : std::views::enumerate(components))
	{
		if (!std::isfinite(rfComponent))
		{
			throw std::runtime_error(std::format("Scene primitive {} vertex {} packed {} component {} is not finite", iPrimitive, iVertex, attributeName, k));
		}
	}
}

static void BuildVertices(std::vector<common::ModelVertex>& rVertices, std::vector<int64_t>& rIndexRemap, const tinygltf::Primitive& rPrimitive, const tinygltf::Model& rModel, bool bHasSkeleton, const XMMATRIX& rMatMeshWorld, bool bMirrored, int64_t iPrimitive, int64_t iSkinJointCount)
{
	// Position (required) - accessor also supplies the vertex count that drives the loop below
	const tinygltf::Accessor& rPositionAccessor = rModel.accessors.at(rPrimitive.attributes.find("POSITION")->second);
	auto [pfPositions, iPositionStride] = FindAttribute<float>(rPrimitive, rModel, "POSITION", rPositionAccessor.count, 3);

	auto [pfNormals, iNormalStride] = FindAttribute<float>(rPrimitive, rModel, "NORMAL", rPositionAccessor.count, 3);
	auto [pfTangents, iTangentStride] = FindAttribute<float>(rPrimitive, rModel, "TANGENT", rPositionAccessor.count, 4);
	auto [pfTexcoords0, iTexcoordStride0] = FindAttribute<float>(rPrimitive, rModel, "TEXCOORD_0", rPositionAccessor.count, 2);
	auto [pfTexcoords1, iTexcoordStride1] = FindAttribute<float>(rPrimitive, rModel, "TEXCOORD_1", rPositionAccessor.count, 2);
	auto [pfTexcoords2, iTexcoordStride2] = FindAttribute<float>(rPrimitive, rModel, "TEXCOORD_2", rPositionAccessor.count, 2);
	auto [pfTexcoords3, iTexcoordStride3] = FindAttribute<float>(rPrimitive, rModel, "TEXCOORD_3", rPositionAccessor.count, 2);
	auto [pfTexcoords4, iTexcoordStride4] = FindAttribute<float>(rPrimitive, rModel, "TEXCOORD_4", rPositionAccessor.count, 2);
	auto [pfWeights, iWeightsStride] = FindAttribute<float>(rPrimitive, rModel, "WEIGHTS_0", rPositionAccessor.count, 4);

	// Joints are read as uint16_t; the runtime skinning path requires that component type
	auto [puiJoints, iJointsStride] = FindAttribute<uint16_t>(rPrimitive, rModel, "JOINTS_0", rPositionAccessor.count, 4);

	int64_t iVertexStart = std::ssize(rVertices);

	// The inverse transpose keeps a normal perpendicular to its surface under non-uniform scale or shear. A singular
	// matrix inverts to non-finite elements, so the packed NORMAL check below rejects a primitive under a flattening node
	XMMATRIX matNormal = bHasSkeleton ? XMMatrixIdentity() : XMMatrixTranspose(XMMatrixInverse(nullptr, rMatMeshWorld));

	// Build raw per-primitive vertices into a temp buffer, then dedup via meshoptimizer's byte-identity remap.
	// ModelVertex's size assertion keeps the raw-byte comparison free of uninitialized padding.
	std::vector<common::ModelVertex> rawVertices(rPositionAccessor.count);
	for (int64_t j = 0; j < static_cast<int64_t>(rPositionAccessor.count); ++j)
	{
		common::ModelVertex& rVertex = rawVertices.at(j);

		auto vecPosition = XMVectorSet(pfPositions[j * iPositionStride + 0], pfPositions[j * iPositionStride + 1], pfPositions[j * iPositionStride + 2], 1.0f);
		auto vecNormal = pfNormals != nullptr ? XMVectorSet(pfNormals[j * iNormalStride], pfNormals[j * iNormalStride + 1], pfNormals[j * iNormalStride + 2], 0.0f) : XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);

		if (!bHasSkeleton)
		{
			// Without a skeleton nothing poses these vertices at runtime - the static shader applies no matrix -
			// so every primitive bakes here, JOINTS_0 or not, or one model would ship two vertex-space conventions
			vecPosition = XMVector4Transform(vecPosition, rMatMeshWorld);
			vecNormal = common::TransformDirection(vecNormal, matNormal);
		}
		else
		{
			// With a skeleton the vertices stay mesh-local: runtime skinning or node matrices place them
			vecNormal = XMVector3Normalize(vecNormal);
		}

		XMStoreFloat3(&rVertex.f3Pos, vecPosition);
		XMStoreFloat3(&rVertex.f3Normal, vecNormal);
		RequireFiniteComponents(std::array {rVertex.f3Normal.x, rVertex.f3Normal.y, rVertex.f3Normal.z}, "NORMAL", iPrimitive, j);

		if (pfTangents != nullptr)
		{
			auto vecTangent = XMVectorSet(pfTangents[j * iTangentStride], pfTangents[j * iTangentStride + 1], pfTangents[j * iTangentStride + 2], 0.0f);
			if (!bHasSkeleton)
			{
				// The mesh-world matrix itself, not its inverse transpose: the forward transform a surface direction takes
				vecTangent = common::TransformDirection(vecTangent, rMatMeshWorld);
			}
			else
			{
				vecTangent = XMVector3Normalize(vecTangent);
			}
			// A mirroring matrix flips the baked normal's side of the tangent-bitangent plane, so the bitangent sign flips with it
			float fBitangentSign = bMirrored ? -pfTangents[j * iTangentStride + 3] : pfTangents[j * iTangentStride + 3];
			XMStoreFloat4(&rVertex.f4Tangent, XMVectorSetW(vecTangent, fBitangentSign));
			RequireFiniteComponents(std::array {rVertex.f4Tangent.x, rVertex.f4Tangent.y, rVertex.f4Tangent.z, rVertex.f4Tangent.w}, "TANGENT", iPrimitive, j);
		}

		if (pfTexcoords0 != nullptr)
		{
			RequireFiniteComponents(std::span(&pfTexcoords0[j * iTexcoordStride0], 2), "TEXCOORD_0", iPrimitive, j);
		}
		if (pfTexcoords1 != nullptr)
		{
			RequireFiniteComponents(std::span(&pfTexcoords1[j * iTexcoordStride1], 2), "TEXCOORD_1", iPrimitive, j);
		}
		if (pfTexcoords2 != nullptr)
		{
			RequireFiniteComponents(std::span(&pfTexcoords2[j * iTexcoordStride2], 2), "TEXCOORD_2", iPrimitive, j);
		}
		if (pfTexcoords3 != nullptr)
		{
			RequireFiniteComponents(std::span(&pfTexcoords3[j * iTexcoordStride3], 2), "TEXCOORD_3", iPrimitive, j);
		}
		if (pfTexcoords4 != nullptr)
		{
			RequireFiniteComponents(std::span(&pfTexcoords4[j * iTexcoordStride4], 2), "TEXCOORD_4", iPrimitive, j);
		}
		rVertex.f2Uv = pfTexcoords0 != nullptr ? XMFLOAT2(&pfTexcoords0[j * iTexcoordStride0]) : XMFLOAT2(0.0f, 0.0f);
		rVertex.f2Uv1 = pfTexcoords1 != nullptr ? XMFLOAT2(&pfTexcoords1[j * iTexcoordStride1]) : rVertex.f2Uv;
		rVertex.f2Uv2 = pfTexcoords2 != nullptr ? XMFLOAT2(&pfTexcoords2[j * iTexcoordStride2]) : rVertex.f2Uv;
		rVertex.f2Uv3 = pfTexcoords3 != nullptr ? XMFLOAT2(&pfTexcoords3[j * iTexcoordStride3]) : rVertex.f2Uv;
		rVertex.f2Uv4 = pfTexcoords4 != nullptr ? XMFLOAT2(&pfTexcoords4[j * iTexcoordStride4]) : rVertex.f2Uv;

		if (puiJoints != nullptr)
		{
			if (pfWeights != nullptr)
			{
				RequireFiniteComponents(std::span(&pfWeights[j * iWeightsStride], 4), "WEIGHTS_0", iPrimitive, j);
			}

			rVertex.fJoint = static_cast<float>(puiJoints[j * iJointsStride]);
			rVertex.f4Joint0 = XMFLOAT4(static_cast<float>(puiJoints[j * iJointsStride + 0]), static_cast<float>(puiJoints[j * iJointsStride + 1]), static_cast<float>(puiJoints[j * iJointsStride + 2]), static_cast<float>(puiJoints[j * iJointsStride + 3]));
			if (pfWeights != nullptr)
			{
				rVertex.f4Weight0 = XMFLOAT4(pfWeights[j * iWeightsStride + 0], pfWeights[j * iWeightsStride + 1], pfWeights[j * iWeightsStride + 2], pfWeights[j * iWeightsStride + 3]);
			}

			if (iSkinJointCount > 0)
			{
				float fWeightSum = XMVectorGetX(XMVector4Dot(XMLoadFloat4(&rVertex.f4Weight0), XMVectorReplicate(1.0f)));
				// Huge finite weights can sum to NaN, which only the negated comparison rejects
				if (!(std::abs(fWeightSum - 1.0f) <= kfWeightSumTolerance))
				{
					throw std::runtime_error(std::format("Scene primitive {} vertex {} has skin weights that sum to {} instead of 1", iPrimitive, j, fWeightSum));
				}

				// An index at or above the skin's joint count reads the next material's or instance's joint-matrix stride at runtime.
				// A zero-weight slot influences nothing and routinely holds an arbitrary index, so it goes unchecked
				float pfPackedWeights[] = {rVertex.f4Weight0.x, rVertex.f4Weight0.y, rVertex.f4Weight0.z, rVertex.f4Weight0.w};
				for (int64_t k = 0; k < 4; ++k)
				{
					if (pfPackedWeights[k] == 0.0f)
					{
						continue;
					}

					if (puiJoints[j * iJointsStride + k] >= iSkinJointCount)
					{
						throw std::runtime_error(std::format("Scene primitive {} vertex {} joint component {} references joint {}, but the skin declares only {} joints", iPrimitive, j, k, puiJoints[j * iJointsStride + k], iSkinJointCount));
					}
				}
			}
		}
		else
		{
			// The shader will use mesh matrix from slot 64+materialIndex instead of skinning
			rVertex.fJoint = 0.0f;
			rVertex.f4Joint0 = XMFLOAT4(0.0f, 0.0f, 0.0f, 0.0f);
			rVertex.f4Weight0 = XMFLOAT4(1.0f, 0.0f, 0.0f, 0.0f);
		}

	}

	// Generate a byte-identity dedup remap over the raw vertices (NULL indices => identity 0..count-1
	// sequence), append the unique vertices to the shared scene-wide buffer at iVertexStart, then
	// translate each original-vertex slot to its final scene index for AppendIndices.
	std::vector<uint32_t> remap(rPositionAccessor.count);
	int64_t iUniqueCount = static_cast<int64_t>(meshopt_generateVertexRemap(remap.data(), nullptr, rPositionAccessor.count, rawVertices.data(), rPositionAccessor.count, sizeof(common::ModelVertex)));

	rVertices.resize(static_cast<size_t>(iVertexStart + iUniqueCount));
	meshopt_remapVertexBuffer(rVertices.data() + iVertexStart, rawVertices.data(), rPositionAccessor.count, sizeof(common::ModelVertex), remap.data());

	rIndexRemap.resize(rPositionAccessor.count);
	for (int64_t j = 0; j < static_cast<int64_t>(rPositionAccessor.count); ++j)
	{
		rIndexRemap.at(j) = iVertexStart + remap.at(j);
	}

	LOG(kDefault, kVerbose, "  Vertices: {} -> {} (deduplicated {})", rPositionAccessor.count, iUniqueCount, static_cast<int64_t>(rPositionAccessor.count) - iUniqueCount);
}

static void AppendIndices(std::vector<uint32_t>& rIndexBuffer, const tinygltf::Primitive& rPrimitive, const tinygltf::Model& rModel, const std::vector<int64_t>& rIndexRemap, bool bMirrored)
{
	if (rPrimitive.indices <= -1)
	{
		return;
	}

	int64_t iIndexStart = std::ssize(rIndexBuffer);
	const tinygltf::Accessor& rIndicesAccessor = rModel.accessors.at(rPrimitive.indices);
	const tinygltf::BufferView& rIndiciesBufferView = rModel.bufferViews.at(rIndicesAccessor.bufferView);
	const tinygltf::Buffer& rIndiciesBuffer = rModel.buffers.at(rIndiciesBufferView.buffer);

	switch (rIndicesAccessor.componentType)
	{
		case TINYGLTF_PARAMETER_TYPE_UNSIGNED_INT:
		{
			RequireSourceExtent(rIndiciesBuffer.data.size(), rIndiciesBufferView.byteOffset, rIndiciesBufferView.byteLength, "indices");
			RequireSourceExtent(rIndiciesBufferView.byteLength, rIndicesAccessor.byteOffset, MultiplySourceBytes(rIndicesAccessor.count, sizeof(uint32_t), "indices"), "indices");
			const uint32_t* puiIndices = reinterpret_cast<const uint32_t*>(&(rIndiciesBuffer.data.at(rIndicesAccessor.byteOffset + rIndiciesBufferView.byteOffset)));
			rIndexBuffer.reserve(static_cast<size_t>(std::ssize(rIndexBuffer) + static_cast<int64_t>(rIndicesAccessor.count)));
			for (int64_t j = 0; j < static_cast<int64_t>(rIndicesAccessor.count); ++j)
			{
				rIndexBuffer.push_back(static_cast<uint32_t>(rIndexRemap.at(puiIndices[j])));
			}
			break;
		}

		case TINYGLTF_PARAMETER_TYPE_UNSIGNED_SHORT:
		{
			RequireSourceExtent(rIndiciesBuffer.data.size(), rIndiciesBufferView.byteOffset, rIndiciesBufferView.byteLength, "indices");
			RequireSourceExtent(rIndiciesBufferView.byteLength, rIndicesAccessor.byteOffset, MultiplySourceBytes(rIndicesAccessor.count, sizeof(uint16_t), "indices"), "indices");
			const uint16_t* puiIndices = reinterpret_cast<const uint16_t*>(&(rIndiciesBuffer.data.at(rIndicesAccessor.byteOffset + rIndiciesBufferView.byteOffset)));
			rIndexBuffer.reserve(static_cast<size_t>(std::ssize(rIndexBuffer) + static_cast<int64_t>(rIndicesAccessor.count)));
			for (int64_t j = 0; j < static_cast<int64_t>(rIndicesAccessor.count); ++j)
			{
				rIndexBuffer.push_back(static_cast<uint32_t>(rIndexRemap.at(puiIndices[j])));
			}
			break;
		}

		case TINYGLTF_PARAMETER_TYPE_UNSIGNED_BYTE:
		{
			RequireSourceExtent(rIndiciesBuffer.data.size(), rIndiciesBufferView.byteOffset, rIndiciesBufferView.byteLength, "indices");
			RequireSourceExtent(rIndiciesBufferView.byteLength, rIndicesAccessor.byteOffset, MultiplySourceBytes(rIndicesAccessor.count, sizeof(uint8_t), "indices"), "indices");
			const uint8_t* puiIndices = reinterpret_cast<const uint8_t*>(&(rIndiciesBuffer.data.at(rIndicesAccessor.byteOffset + rIndiciesBufferView.byteOffset)));
			rIndexBuffer.reserve(static_cast<size_t>(std::ssize(rIndexBuffer) + static_cast<int64_t>(rIndicesAccessor.count)));
			for (int64_t j = 0; j < static_cast<int64_t>(rIndicesAccessor.count); ++j)
			{
				rIndexBuffer.push_back(static_cast<uint32_t>(rIndexRemap.at(puiIndices[j])));
			}
			break;
		}

		default:
			ASSERT(false);
	}

	// A mirroring matrix reverses each baked triangle's corner order relative to its normal, so restore counter-clockwise fronts
	if (bMirrored)
	{
		for (int64_t j = iIndexStart; j < std::ssize(rIndexBuffer); j += 3)
		{
			std::swap(rIndexBuffer.at(j + 1), rIndexBuffer.at(j + 2));
		}
	}
}


XMMATRIX ComputeNodeWorldTransform(int64_t iNodeIndex, const tinygltf::Model& rModel, const std::unordered_map<int64_t, int64_t>& rNodeParentMap)
{
	XMMATRIX matWorld = XMMatrixIdentity();
	int64_t iCurrent = iNodeIndex;

	std::vector<XMMATRIX> chain;
	while (iCurrent >= 0)
	{
		const tinygltf::Node& rNode = rModel.nodes.at(static_cast<size_t>(iCurrent));
		XMMATRIX matLocal = NodeLocalMatrix(rNode);

		chain.push_back(matLocal);

		auto it = rNodeParentMap.find(iCurrent);
		iCurrent = (it != rNodeParentMap.end()) ? it->second : -1;
	}

	// Multiply from node to root: nodeWorld = nodeLocal * parentWorld = node * parent * ... * root
	for (const XMMATRIX& rMatLocal : chain)
	{
		matWorld = matWorld * rMatLocal;
	}

	return matWorld;
}

void LoadVertices(const Parent* pParent, int64_t iCurrentNodeIndex, const tinygltf::Node& rNode, const tinygltf::Model& rModel, LoadVerticesContext& rContext)
{
	std::vector<common::ModelVertex>& rVertices = rContext.rVertices;
	std::vector<Material>& rMaterials = rContext.rMaterials;

	XMMATRIX matNode = NodeLocalMatrix(rNode);

	for (int64_t iChild : rNode.children)
	{
		Parent parent {.pParent = pParent, .matNode = matNode, .iNodeIndex = iCurrentNodeIndex};
		LoadVertices(&parent, iChild, rModel.nodes.at(static_cast<size_t>(iChild)), rModel, rContext);
	}

	if (rNode.mesh < 0)
	{
		return;
	}

	XMMATRIX matLocal = XMMatrixIdentity();
	const Parent* pCurrentParent = pParent;
	while (pCurrentParent != nullptr)
	{
		matLocal = matLocal * pCurrentParent->matNode;
		pCurrentParent = pCurrentParent->pParent;
	}

	XMMATRIX matMeshWorld = matNode * matLocal;
	// Only a static export bakes the matrix, so only it flips winding for a negative determinant
	bool bMirrored = !rContext.bHasSkeleton && XMVectorGetX(XMMatrixDeterminant(matMeshWorld)) < 0.0f;

	const tinygltf::Mesh& rMesh = rModel.meshes.at(rNode.mesh);
	for (int64_t i = 0; i < std::ssize(rMesh.primitives); ++i)
	{
		const tinygltf::Primitive& rPrimitive = rMesh.primitives.at(i);
		if (rPrimitive.indices <= -1)
		{
			throw std::runtime_error(std::format("Scene primitive {} is missing indices; non-indexed primitives are unsupported.", i));
		}

		// tinygltf defaults an absent "mode" to TINYGLTF_MODE_TRIANGLES, so this rejects only genuine strip, fan, line, and point
		// primitives. The export optimizes and the runtime draws triangle lists, so any other topology would be silently
		// reinterpreted as unrelated triangles.
		if (rPrimitive.mode != TINYGLTF_MODE_TRIANGLES)
		{
			throw std::runtime_error(std::format("Scene primitive {} uses glTF mode {}; only triangle lists (mode {}) are supported.", i, rPrimitive.mode, TINYGLTF_MODE_TRIANGLES));
		}

		if (rModel.accessors.at(rPrimitive.indices).count % 3 != 0)
		{
			throw std::runtime_error(std::format("Scene primitive {} has {} indices, which is not a multiple of three.", i, rModel.accessors.at(rPrimitive.indices).count));
		}

		// A BLEND material with base color alpha 0 draws nothing, so its primitive must not size the model's bounds or hitbox
		const tinygltf::Material& rSourceMaterial = rModel.materials.at(rPrimitive.material);
		if (rSourceMaterial.alphaMode == "BLEND" && rSourceMaterial.pbrMetallicRoughness.baseColorFactor.at(3) == 0.0)
		{
			continue;
		}

		if (!rPrimitive.targets.empty())
		{
			throw std::runtime_error(std::format("Scene primitive {} has {} morph targets; morph targets are unsupported.", i, std::ssize(rPrimitive.targets)));
		}

		ASSERT(rPrimitive.attributes.find("POSITION") != rPrimitive.attributes.end());
		if (rPrimitive.attributes.contains("COLOR_0"))
		{
			// InsertNormalizationRootNode prepends one node, so the warning takes one off to name the source file's node
			LOG(kDefault, kWarning, "{}: node {}, mesh {}, primitive {}: unsupported COLOR_0 vertex colors are ignored in packed appearance", rContext.sourcePath, iCurrentNodeIndex - 1, rNode.mesh, i);
		}
		if (rPrimitive.attributes.find("TEXCOORD_6") != rPrimitive.attributes.end())
		{
			LOG(kDefault, kWarning, "WARNING: Found TEXCOORD_6");
		}

		ASSERT(rPrimitive.material >= 0);
		int64_t iOriginalMaterial = rPrimitive.material;
		// Joint indices only mean anything when the owning node actually references a skin; without one there is no
		// joint/inverse-bind mapping to apply, so the primitive ships as a mesh-matrix draw and the shader ignores its joint attributes
		bool bHasSkinning = rNode.skin >= 0 && rPrimitive.attributes.find("JOINTS_0") != rPrimitive.attributes.end();
		if (bHasSkinning && rPrimitive.attributes.contains("JOINTS_1"))
		{
			throw std::runtime_error(std::format("Scene primitive {} has a second skin weight set (JOINTS_1); only JOINTS_0 and WEIGHTS_0 are supported.", i));
		}

		int64_t iEffectiveMaterial = ResolveEffectiveMaterial(rContext.rMaterials, rContext.rMaterialNodeInfos, rContext.rMaterialNodeMap, iOriginalMaterial, iCurrentNodeIndex, bHasSkinning, matMeshWorld);
		Material& rMaterial = rMaterials.at(static_cast<size_t>(iEffectiveMaterial));

		// CanonicalizeSceneSkin range-checked rNode.skin before export, and this full count is the per-material joint-matrix
		// stride the runtime advances by
		int64_t iSkinJointCount = bHasSkinning ? std::ssize(rModel.skins[rNode.skin].joints) : 0;

		std::vector<int64_t> indexRemap;
		BuildVertices(rVertices, indexRemap, rPrimitive, rModel, rContext.bHasSkeleton, matMeshWorld, bMirrored, i, iSkinJointCount);

		AppendIndices(rMaterial.indexBuffer, rPrimitive, rModel, indexRemap, bMirrored);
	}
}


static bool UsesTexture(const tinygltf::ParameterMap& rParameters, std::string_view textureName, int64_t iIndex)
{
	auto it = rParameters.find(std::string {textureName});
	return it != rParameters.end() && it->second.TextureIndex() == iIndex;
}


bool IsNonOcclusionUse(int64_t iIndex, const tinygltf::Material& rMaterial)
{
	return UsesTexture(rMaterial.values, "baseColorTexture", iIndex) || UsesTexture(rMaterial.additionalValues, "normalTexture", iIndex) || UsesTexture(rMaterial.values, "metallicRoughnessTexture", iIndex) || UsesTexture(rMaterial.additionalValues, "emissiveTexture", iIndex);
}

bool IsOcclusion(int64_t iIndex, const tinygltf::Material& rMaterial)
{
	bool bOcclusion = UsesTexture(rMaterial.additionalValues, "occlusionTexture", iIndex);

	// Check if occlusion texture is shared with another texture type (if so, treat as non-occlusion)
	if (bOcclusion && IsNonOcclusionUse(iIndex, rMaterial))
	{
		bOcclusion = false;
	}

	return bOcclusion;
}

bool IsNormal(int64_t iIndex, const tinygltf::Material& rMaterial)
{
	return UsesTexture(rMaterial.additionalValues, "normalTexture", iIndex);
}

void AccumulateDrawnBounds(const std::vector<common::ModelVertex>& rVertices, const std::vector<Material>& rMaterials, const std::vector<MaterialNodeInfo>& rMaterialNodeInfos, const std::vector<XMMATRIX>& rJointMatrices, bool bMeshLocal, XMVECTOR& rVecMin, XMVECTOR& rVecMax)
{
	for (int64_t i = 0; i < std::ssize(rMaterials); ++i)
	{
		const MaterialNodeInfo& rInfo = rMaterialNodeInfos.at(i);
		for (int64_t iVertexIndex : rMaterials.at(i).indexBuffer)
		{
			const common::ModelVertex& rVertex = rVertices.at(iVertexIndex);
			XMVECTOR vecLocalPosition = XMLoadFloat3(&rVertex.f3Pos);
			XMVECTOR vecPosition = XMVectorZero();
			if (rInfo.bHasSkinning)
			{
				float pfWeights[] = {rVertex.f4Weight0.x, rVertex.f4Weight0.y, rVertex.f4Weight0.z, rVertex.f4Weight0.w};
				float pfJoints[] = {rVertex.f4Joint0.x, rVertex.f4Joint0.y, rVertex.f4Joint0.z, rVertex.f4Joint0.w};
				for (int64_t k = 0; k < 4; ++k)
				{
					// Zero-weight slots contribute nothing and may contain arbitrary joint indices.
					if (pfWeights[k] == 0.0f)
					{
						continue;
					}
					vecPosition = XMVectorAdd(vecPosition, XMVectorScale(XMVector3Transform(vecLocalPosition, rJointMatrices.at(static_cast<size_t>(pfJoints[k]))), pfWeights[k]));
				}
			}
			else if (bMeshLocal)
			{
				vecPosition = XMVector3Transform(vecLocalPosition, rInfo.matMeshWorld);
			}
			else
			{
				vecPosition = vecLocalPosition;
			}
			rVecMin = XMVectorMin(rVecMin, vecPosition);
			rVecMax = XMVectorMax(rVecMax, vecPosition);
		}
	}
}

float BoundsLongestExtent(FXMVECTOR vecMin, FXMVECTOR vecMax)
{
	XMFLOAT3A f3Extent {};
	XMStoreFloat3A(&f3Extent, XMVectorSubtract(vecMax, vecMin));
	return std::max({f3Extent.x, f3Extent.y, f3Extent.z});
}

XMVECTOR BoundsCenter(FXMVECTOR vecMin, FXMVECTOR vecMax)
{
	return XMVectorScale(XMVectorAdd(vecMin, vecMax), 0.5f);
}

void SetMaterialTransform(const MaterialNodeInfo& rInfo, bool bHasSkeleton, const XMMATRIX& rMatNodeWorld, common::MaterialInfo& rMaterialInfo)
{
	rMaterialInfo.flags.Set(common::MaterialFlags::kSkinned, rInfo.bHasSkinning);
	rMaterialInfo.iOriginalMaterialIndex = static_cast<int16_t>(rInfo.iOriginalMaterialIndex);
	if (rInfo.bHasSkinning)
	{
		ASSERT(rInfo.iNodeIndex >= 0);
		rMaterialInfo.iParentNodeIndex = static_cast<int16_t>(rInfo.iNodeIndex);
		XMStoreFloat4x4(&rMaterialInfo.f4x4RelativeTransform, XMMatrixIdentity());
	}
	else if (rInfo.iNodeIndex >= 0 && bHasSkeleton)
	{
		rMaterialInfo.iParentNodeIndex = static_cast<int16_t>(rInfo.iNodeIndex);
		XMMATRIX matRelative = rInfo.matMeshWorld * XMMatrixInverse(nullptr, rMatNodeWorld);
		XMStoreFloat4x4(&rMaterialInfo.f4x4RelativeTransform, matRelative);
	}
}
