/*
 *  Copyright 2019-2026 Diligent Graphics LLC
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *  In no event and under no legal theory, whether in tort (including negligence),
 *  contract, or otherwise, unless required by applicable law (such as deliberate
 *  and grossly negligent acts) or agreed to in writing, shall any Contributor be
 *  liable for any damages, including any direct, indirect, special, incidental,
 *  or consequential damages of any character arising as a result of this License or
 *  out of the use or inability to use the software (including but not limited to damages
 *  for loss of goodwill, work stoppage, computer failure or malfunction, or any and
 *  all other commercial damages or losses), even if such Contributor has been advised
 *  of the possibility of such damages.
 */

#pragma once

#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

#include "DebugUtilities.hpp"
#include "GLTFLoader.hpp"
#include "GLTFVertexDataConverter.hpp"
#include "GraphicsAccessories.hpp"

namespace Diligent
{

namespace GLTF
{

struct Model;
struct ModelCreateInfo;
struct Node;

template <typename GltfDataInfoType>
bool ComputePrimitiveBoundingBox(const GltfDataInfoType& PosData, float3& Min, float3& Max)
{
    if (PosData.pData == nullptr)
    {
        DEV_ERROR("GLTF vertex position data must not be null.");
        return false;
    }
    if (PosData.Accessor.GetComponentType() != VT_FLOAT32)
    {
        DEV_ERROR("Unexpected GLTF vertex position component type: ", GetValueTypeString(PosData.Accessor.GetComponentType()), ". float is expected.");
        return false;
    }
    if (PosData.Accessor.GetNumComponents() != 3)
    {
        DEV_ERROR("Unexpected GLTF vertex position component count: ", PosData.Accessor.GetNumComponents(), ". 3 is expected.");
        return false;
    }
    const auto SrcByteStride = PosData.ByteStride;
    if (SrcByteStride <= 0 || static_cast<size_t>(SrcByteStride) < sizeof(float3))
    {
        DEV_ERROR("Unexpected GLTF vertex position stride: ", SrcByteStride, ". Stride must be at least ", sizeof(float3), ".");
        return false;
    }

    const size_t ByteStride = static_cast<size_t>(SrcByteStride);

    Max = float3{-(std::numeric_limits<float>::max)()};
    Min = float3{+(std::numeric_limits<float>::max)()};
    for (size_t i = 0; i < PosData.Count; ++i)
    {
        float3 Pos;
        std::memcpy(&Pos, static_cast<const Uint8*>(PosData.pData) + ByteStride * i, sizeof(Pos));
        Max = max(Max, Pos);
        Min = min(Min, Pos);
    }
    return true;
}

// {0BF00221-593F-40CE-B5BD-E47039D77F4A}
static constexpr INTERFACE_ID IID_BufferInitData =
    {0xbf00221, 0x593f, 0x40ce, {0xb5, 0xbd, 0xe4, 0x70, 0x39, 0xd7, 0x7f, 0x4a}};

struct BufferInitData : ObjectBase<IObject>
{
    BufferInitData(IReferenceCounters* pRefCounters) :
        ObjectBase{pRefCounters}
    {
    }

    static RefCntAutoPtr<BufferInitData> Create()
    {
        return RefCntAutoPtr<BufferInitData>{MakeNewRCObj<BufferInitData>()()};
    }

    IMPLEMENT_QUERY_INTERFACE_IN_PLACE(IID_BufferInitData, ObjectBase)

    // The status of the asynchronous copy operation scheduled with GPU upload manager.
    enum class AsyncCopyStatus : Uint8
    {
        Disabled, // GPU upload manager not used
        Pending,  // Scheduled, not yet enqueued
        Enqueued, // Enqueued into command stream
    };
    struct ChunkData
    {
        std::vector<Uint8> Bytes;
        AsyncCopyStatus    CopyStatus = AsyncCopyStatus::Disabled;
    };
    std::vector<ChunkData> Chunks;

    void Add(std::vector<Uint8> Bytes)
    {
        Chunks.push_back({std::move(Bytes), AsyncCopyStatus::Disabled});
    }

    void Reserve(size_t NumChunks)
    {
        Chunks.reserve(NumChunks);
    }
};

class ModelBuilder
{
public:
    ModelBuilder(const ModelCreateInfo& _CI, Model& _Model) :
        m_CI{_CI},
        m_Model{_Model}
    {}

    ~ModelBuilder() = default;

    template <typename GltfModelType, typename MeshLoaderType>
    void BuildModel(const GltfModelType& GltfModel,
                    int                  SceneIndex,
                    MeshLoaderType&      MeshLoader);

private:
    // If SceneIndex >= 0, loads only the specified scene, otherwise loads all scenes.
    // Stores the GLTF node indices as the node pointers.
    template <typename GltfModelType>
    void LoadScenes(const GltfModelType& GltfModel, int SceneIndex);

    // Recursively allocates nodes as well as meshes and cameras.
    template <typename GltfModelType>
    void AllocateNode(const GltfModelType& GltfModel,
                      int                  GltfNodeIndex);

    // Recursively loads nodes.
    template <typename GltfModelType, typename MeshLoaderType>
    Node* LoadNode(const GltfModelType& GltfModel,
                   Node*                Parent,
                   Scene&               scene,
                   int                  GltfNodeIndex,
                   MeshLoaderType&      MeshLoader);

    template <typename GltfModelType, typename MeshLoaderType>
    Mesh* LoadMesh(const GltfModelType& GltfModel,
                   int                  GltfMeshIndex,
                   MeshLoaderType&      MeshLoader);

    template <typename GltfModelType>
    Camera* LoadCamera(const GltfModelType& GltfModel,
                       int                  GltfCameraIndex);

    template <typename GltfModelType>
    Light* LoadLight(const GltfModelType& GltfModel,
                     int                  GltfLightIndex);

    template <typename GltfModelType>
    void LoadAnimationsAndSkins(const GltfModelType& GltfModel);

    template <typename GltfModelType>
    void LoadSkins(const GltfModelType& GltfModel);

    template <typename GltfModelType>
    void LoadAnimations(const GltfModelType& GltfModel);

    // Returns the node pointer from the node index in the source GLTF model.
    Node* NodeFromGltfIndex(int GltfIndex) const
    {
        auto it = m_NodeIndexRemapping.find(GltfIndex);
        return it != m_NodeIndexRemapping.end() ?
            &m_Model.Nodes[it->second] :
            nullptr;
    }

    bool ResolveAnimationPointerTarget(const std::string&             Pointer,
                                       AnimationChannel::OBJECT_TYPE& ObjectType,
                                       const void*&                   pObject,
                                       std::string&                   PropertyPath) const;

private:
    const ModelCreateInfo& m_CI;
    Model&                 m_Model;

    // In a GLTF file, all objects are referenced by global index.
    // A model that is loaded may not contain all original objects though,
    // so we need to keep a mapping from the original index to the loaded
    // index.
    std::unordered_map<int, int> m_NodeIndexRemapping;
    std::unordered_map<int, int> m_MeshIndexRemapping;
    std::unordered_map<int, int> m_CameraIndexRemapping;
    std::unordered_map<int, int> m_LightIndexRemapping;

    std::unordered_set<int> m_LoadedNodes;
    std::unordered_set<int> m_LoadedMeshes;
    std::unordered_set<int> m_LoadedCameras;
    std::unordered_set<int> m_LoadedLights;

    std::unordered_map<int, int> m_NodeIdToSkinId;
};

class MeshLoader
{
public:
    MeshLoader(const ModelCreateInfo& _CI, Model& _Model);

    void InitIndexBuffer(IRenderDevice* pDevice);
    void InitVertexBuffers(IRenderDevice* pDevice);

    Mesh* GetLoadedMesh(int LoadedMeshId);

    template <typename GltfModelType>
    Mesh* LoadMesh(const GltfModelType& GltfModel,
                   int                  GltfMeshIndex,
                   int                  LoadedMeshId);

private:
    struct PrimitiveKey
    {
        std::vector<int> AccessorIds;
        mutable size_t   Hash = 0;

        bool operator==(const PrimitiveKey& Rhs) const noexcept
        {
            return AccessorIds == Rhs.AccessorIds;
        }

        struct Hasher
        {
            size_t operator()(const PrimitiveKey& Key) const noexcept;
        };
    };

    void WriteDefaultAttibutes(Uint32 BufferId, size_t StartOffset, size_t EndOffset);

    template <typename GltfModelType>
    Uint32 ConvertVertexData(const GltfModelType& GltfModel,
                             const PrimitiveKey&  Key,
                             Uint32               VertexCount);

    template <typename SrcType, typename DstType>
    inline static void WriteIndexData(const void*                  pSrc,
                                      size_t                       SrcStride,
                                      std::vector<Uint8>::iterator dst_it,
                                      Uint32                       NumElements,
                                      Uint32                       BaseVertex);

    template <typename GltfModelType>
    Uint32 ConvertIndexData(const GltfModelType& GltfModel,
                            int                  AccessorId,
                            Uint32               BaseVertex);

private:
    const ModelCreateInfo&          m_CI;
    Model&                          m_Model;
    std::vector<Uint8>              m_IndexData;
    std::vector<std::vector<Uint8>> m_VertexData;

    std::unordered_map<PrimitiveKey, Uint32, PrimitiveKey::Hasher> m_PrimitiveOffsets;

    int m_DefaultMaterialId = -1;
};

template <typename GltfModelType>
auto GetGltfDataInfo(const GltfModelType& GltfModel, int AccessorId)
{
    const auto GltfAccessor  = GltfModel.GetAccessor(AccessorId);
    const auto GltfView      = GltfModel.GetBufferView(GltfAccessor.GetBufferViewId());
    const auto GltfBuffer    = GltfModel.GetBuffer(GltfView.GetBufferId());
    const auto SrcCount      = GltfAccessor.GetCount();
    const auto SrcByteStride = GltfAccessor.GetByteStride(GltfView);

    const auto* pSrcData = SrcCount > 0 ?
        GltfBuffer.GetData(GltfAccessor.GetByteOffset() + GltfView.GetByteOffset()) :
        nullptr;

    struct GltfDataInfo
    {
        decltype(GltfAccessor) Accessor;

        const void* const             pData;
        const decltype(SrcCount)      Count;
        const decltype(SrcByteStride) ByteStride;
    };

    return GltfDataInfo{GltfAccessor, pSrcData, SrcCount, SrcByteStride};
}

template <typename GltfDataInfoType>
bool WriteVertexAttribute(const GltfDataInfoType&    Src,
                          const VertexAttributeDesc& DstAttrib,
                          void*                      pDst,
                          Uint32                     VertexStride,
                          Uint32                     VertexCount)
{
    if (VertexCount == 0)
        return true;

    VERIFY_EXPR(Src.ByteStride > 0);
    VERIFY_EXPR(static_cast<Uint32>(Src.Count) == VertexCount);
    const Uint32 NumSrcComponents = static_cast<Uint32>(Src.Accessor.GetNumComponents());
    const bool   Written          = VertexDataConverter::Write({
        Src.pData,
        Src.Accessor.GetComponentType(),
        NumSrcComponents,
        static_cast<Uint32>(Src.ByteStride),
        pDst,
        DstAttrib.ValueType,
        DstAttrib.NumComponents,
        VertexStride,
        VertexCount,
        Src.Accessor.IsNormalized(),
        DstAttrib.IsNormalized,
    });
    if (!Written)
        return false;

    const VertexAttributeDesc::DefaultComponents Defaults = DstAttrib.GetDefaultComponents(NumSrcComponents);
    if (!Defaults)
        return true;

    return VertexDataConverter::WriteDefault({
        Defaults.pData,
        static_cast<Uint8*>(pDst) + Defaults.ByteOffset,
        DstAttrib.ValueType,
        Defaults.Count,
        VertexStride,
        VertexCount,
    });
}

template <typename GltfModelType>
bool AppendMorphTargetAttribute(const GltfModelType& GltfModel,
                                int                  AccessorId,
                                Uint32               VertexCount,
                                const std::string&   Semantic,
                                MorphTarget&         Target)
{
    const auto Accessor = GltfModel.GetAccessor(AccessorId);
    if (Accessor.GetCount() != VertexCount)
    {
        LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' contains ", Accessor.GetCount(),
                          " values, but the primitive contains ", VertexCount, " vertices");
        return false;
    }

    const auto NumComponents = Accessor.GetNumComponents();
    if (NumComponents <= 0)
    {
        LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' has an invalid component count");
        return false;
    }

    const size_t FirstValue = Target.Values.size();
    const size_t ValueCount = size_t{VertexCount} * static_cast<size_t>(NumComponents);
    if (FirstValue > std::numeric_limits<Uint32>::max() ||
        ValueCount > std::numeric_limits<size_t>::max() - FirstValue)
    {
        LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' is too large");
        return false;
    }

    Target.Values.resize(FirstValue + ValueCount, 0.f);
    float* const pDst = Target.Values.data() + FirstValue;

    const auto WriteValues = [&](const void* pSrc, Uint32 SrcStride, float* pOutput, Uint32 Count) {
        return VertexDataConverter::Write({
            pSrc,
            Accessor.GetComponentType(),
            static_cast<Uint32>(NumComponents),
            SrcStride,
            pOutput,
            VT_FLOAT32,
            static_cast<Uint32>(NumComponents),
            static_cast<Uint32>(NumComponents * sizeof(float)),
            Count,
            Accessor.IsNormalized(),
        });
    };

    if (Accessor.GetBufferViewId() >= 0)
    {
        const auto View       = GltfModel.GetBufferView(Accessor.GetBufferViewId());
        const auto Buffer     = GltfModel.GetBuffer(View.GetBufferId());
        const int  ByteStride = Accessor.GetByteStride(View);
        const auto pSrc       = Buffer.GetData(View.GetByteOffset() + Accessor.GetByteOffset());
        if (ByteStride <= 0 ||
            !WriteValues(pSrc, static_cast<Uint32>(ByteStride), pDst, VertexCount))
        {
            LOG_ERROR_MESSAGE("Failed to read morph target attribute '", Semantic, "'");
            Target.Values.resize(FirstValue);
            return false;
        }
    }
    else if (!Accessor.IsSparse())
    {
        LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' has no data");
        Target.Values.resize(FirstValue);
        return false;
    }

    if (Accessor.IsSparse())
    {
        const size_t SparseCount = Accessor.GetSparseCount();
        if (SparseCount > VertexCount)
        {
            LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' contains too many sparse values");
            Target.Values.resize(FirstValue);
            return false;
        }

        const auto IndicesView   = GltfModel.GetBufferView(Accessor.GetSparseIndicesBufferViewId());
        const auto IndicesBuffer = GltfModel.GetBuffer(IndicesView.GetBufferId());
        const auto pIndices      = IndicesBuffer.GetData(IndicesView.GetByteOffset() + Accessor.GetSparseIndicesByteOffset());
        const auto IndexType     = Accessor.GetSparseIndicesComponentType();
        const auto IndexSize     = GetValueSize(IndexType);

        const auto ValuesView   = GltfModel.GetBufferView(Accessor.GetSparseValuesBufferViewId());
        const auto ValuesBuffer = GltfModel.GetBuffer(ValuesView.GetBufferId());
        const auto pValues      = ValuesBuffer.GetData(ValuesView.GetByteOffset() + Accessor.GetSparseValuesByteOffset());
        const auto ValueStride  = GetValueSize(Accessor.GetComponentType()) * static_cast<Uint32>(NumComponents);

        if (pIndices == nullptr || pValues == nullptr || IndexSize == 0 || ValueStride == 0)
        {
            LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' has invalid sparse data");
            Target.Values.resize(FirstValue);
            return false;
        }

        Uint32 PreviousIndex = 0;
        for (size_t SparseIndex = 0; SparseIndex < SparseCount; ++SparseIndex)
        {
            Uint32     VertexIndex = 0;
            const auto pIndex      = static_cast<const Uint8*>(pIndices) + SparseIndex * IndexSize;
            switch (IndexType)
            {
                case VT_UINT8:
                {
                    Uint8 Index;
                    std::memcpy(&Index, pIndex, sizeof(Index));
                    VertexIndex = Index;
                    break;
                }

                case VT_UINT16:
                {
                    Uint16 Index;
                    std::memcpy(&Index, pIndex, sizeof(Index));
                    VertexIndex = Index;
                    break;
                }

                case VT_UINT32:
                    std::memcpy(&VertexIndex, pIndex, sizeof(VertexIndex));
                    break;

                default:
                    LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' uses an invalid sparse index type");
                    Target.Values.resize(FirstValue);
                    return false;
            }

            if (VertexIndex >= VertexCount || (SparseIndex != 0 && VertexIndex <= PreviousIndex))
            {
                LOG_ERROR_MESSAGE("Morph target attribute '", Semantic, "' contains invalid sparse indices");
                Target.Values.resize(FirstValue);
                return false;
            }
            PreviousIndex = VertexIndex;

            const auto pSparseValue = static_cast<const Uint8*>(pValues) + SparseIndex * ValueStride;
            if (!WriteValues(pSparseValue,
                             ValueStride,
                             pDst + size_t{VertexIndex} * static_cast<size_t>(NumComponents),
                             1))
            {
                LOG_ERROR_MESSAGE("Failed to read sparse morph target attribute '", Semantic, "'");
                Target.Values.resize(FirstValue);
                return false;
            }
        }
    }

    Target.Attributes.push_back(MorphTargetAttribute{
        Semantic,
        static_cast<Uint32>(FirstValue),
        static_cast<Uint32>(NumComponents),
    });
    return true;
}

template <typename GltfModelType, typename GltfPrimitiveType>
bool LoadMorphTargets(const GltfModelType&     GltfModel,
                      const GltfPrimitiveType& GltfPrimitive,
                      Uint32                   VertexCount,
                      Primitive&               DstPrimitive)
{
    const size_t TargetCount = GltfPrimitive.GetMorphTargetCount();
    DstPrimitive.MorphTargets.reserve(TargetCount);
    for (size_t TargetIndex = 0; TargetIndex < TargetCount; ++TargetIndex)
    {
        const auto& Attributes = GltfPrimitive.GetMorphTarget(TargetIndex);
        MorphTarget Target;
        Target.Attributes.reserve(Attributes.size());

        for (const auto& Attribute : Attributes)
        {
            if (!AppendMorphTargetAttribute(GltfModel,
                                            Attribute.second,
                                            VertexCount,
                                            Attribute.first,
                                            Target))
            {
                DstPrimitive.MorphTargets.clear();
                return false;
            }
        }

        DstPrimitive.MorphTargets.emplace_back(std::move(Target));
    }
    return true;
}

template <typename GltfModelType>
void ModelBuilder::LoadScenes(const GltfModelType& GltfModel, int SceneIndex)
{
    auto AddScene = [&](int GltfSceneId) {
        const auto& GltfScene = GltfModel.GetScene(GltfSceneId);

        m_Model.Scenes.emplace_back();
        auto& scene     = m_Model.Scenes.back();
        scene.Name      = GltfScene.GetName();
        auto& RootNodes = scene.RootNodes;
        RootNodes.resize(GltfScene.GetNodeCount());

        // Temporarily store node ids as pointers
        for (size_t i = 0; i < RootNodes.size(); ++i)
            RootNodes[i] = reinterpret_cast<Node*>(static_cast<size_t>(GltfScene.GetNodeId(i)));
    };

    if (const auto SceneCount = static_cast<int>(GltfModel.GetSceneCount()))
    {
        auto SceneId = SceneIndex;
        if (SceneId >= SceneCount)
        {
            DEV_ERROR("Scene id ", SceneIndex, " is invalid: GLTF model only contains ", SceneCount, " scenes.");
            SceneId = -1;
        }

        if (SceneId >= 0)
        {
            // Load only the selected scene
            m_Model.Scenes.reserve(1);
            AddScene(SceneId);
            m_Model.DefaultSceneId = 0;
        }
        else
        {
            // Load all scenes
            m_Model.Scenes.reserve(SceneCount);
            for (int i = 0; i < SceneCount; ++i)
                AddScene(i);

            m_Model.DefaultSceneId = GltfModel.GetDefaultSceneId();
            if (m_Model.DefaultSceneId < 0)
                m_Model.DefaultSceneId = 0;

            if (m_Model.DefaultSceneId >= SceneCount)
            {
                LOG_ERROR_MESSAGE("Default scene id ", m_Model.DefaultSceneId, " is invalid: GLTF model only contains ", SceneCount, " scenes. Using scene 0 as default.");
                m_Model.DefaultSceneId = 0;
            }
        }
    }
    else
    {
        m_Model.Scenes.resize(1);
        auto& RootNodes = m_Model.Scenes[0].RootNodes;
        RootNodes.resize(GltfModel.GetNodeCount());

        // Load all nodes if there are no scenes
        for (size_t node_idx = 0; node_idx < RootNodes.size(); ++node_idx)
            RootNodes[node_idx] = reinterpret_cast<Node*>(node_idx);
    }

    m_Model.Scenes.shrink_to_fit();
}


template <typename GltfModelType>
void ModelBuilder::AllocateNode(const GltfModelType& GltfModel,
                                int                  GltfNodeIndex)
{
    {
        const auto NodeId = static_cast<int>(m_Model.Nodes.size());
        if (!m_NodeIndexRemapping.emplace(GltfNodeIndex, NodeId).second)
        {
            // The node has already been allocated.
            // Note: we iterate through the list of nodes and recursively allocate
            //       all child nodes. As a result, we may encounter a node that
            //       has already been allocated as a child of another.
            //       Besides, same node may be present in multiple scenes.
            return;
        }

        m_Model.Nodes.emplace_back(NodeId);
    }

    const auto& GltfNode = GltfModel.GetNode(GltfNodeIndex);
    for (const auto ChildNodeIdx : GltfNode.GetChildrenIds())
    {
        AllocateNode(GltfModel, ChildNodeIdx);
    }

    auto AllocateNodeComponent = [](int GltfIndex, auto& Components, auto& IndexRemapping) {
        if (GltfIndex < 0)
            return;

        const auto Id = static_cast<int>(Components.size());
        if (IndexRemapping.emplace(GltfIndex, Id).second)
            Components.emplace_back();
    };

    AllocateNodeComponent(GltfNode.GetMeshId(), m_Model.Meshes, m_MeshIndexRemapping);
    AllocateNodeComponent(GltfNode.GetCameraId(), m_Model.Cameras, m_CameraIndexRemapping);
    AllocateNodeComponent(GltfNode.GetLightId(), m_Model.Lights, m_LightIndexRemapping);
}


template <typename GltfModelType, typename MeshLoaderType>
Mesh* ModelBuilder::LoadMesh(const GltfModelType& GltfModel,
                             int                  GltfMeshIndex,
                             MeshLoaderType&      MeshLoader)
{
    if (GltfMeshIndex < 0)
        return nullptr;

    auto mesh_it = m_MeshIndexRemapping.find(GltfMeshIndex);
    VERIFY(mesh_it != m_MeshIndexRemapping.end(), "Mesh with GLTF index ", GltfMeshIndex, " is not present in the map. This appears to be a bug.");
    const auto LoadedMeshId = mesh_it->second;

    if (m_LoadedMeshes.find(LoadedMeshId) != m_LoadedMeshes.end())
    {
        // The mesh has already been loaded as it is referenced by
        // multiple nodes (e.g. '2CylinderEngine' test model).
        return MeshLoader.GetLoadedMesh(LoadedMeshId);
    }
    m_LoadedMeshes.emplace(LoadedMeshId);

    if (Mesh* pMesh = MeshLoader.GetLoadedMesh(LoadedMeshId))
    {
        const auto GltfMesh = GltfModel.GetMesh(GltfMeshIndex);
        pMesh->Name         = GltfMesh.GetName();
        pMesh->Weights.reserve(GltfMesh.GetWeights().size());
        for (double Weight : GltfMesh.GetWeights())
            pMesh->Weights.push_back(static_cast<float>(Weight));
        pMesh->MorphTargetNames = GltfMesh.GetMorphTargetNames();
    }

    return MeshLoader.LoadMesh(GltfModel, GltfMeshIndex, LoadedMeshId);
}

template <typename GltfModelType>
Mesh* MeshLoader::LoadMesh(const GltfModelType& GltfModel,
                           int                  GltfMeshIndex,
                           int                  LoadedMeshId)
{
    auto& NewMesh = m_Model.Meshes[LoadedMeshId];

    const auto& GltfMesh = GltfModel.GetMesh(GltfMeshIndex);

    const size_t PrimitiveCount = GltfMesh.GetPrimitiveCount();
    NewMesh.Primitives.reserve(PrimitiveCount);
    for (size_t prim = 0; prim < PrimitiveCount; ++prim)
    {
        const auto& GltfPrimitive = GltfMesh.GetPrimitive(prim);

        const auto DstIndexSize = m_Model.IndexData.IndexSize;

        uint32_t IndexStart  = static_cast<uint32_t>(m_IndexData.size()) / DstIndexSize;
        uint32_t VertexStart = 0;
        uint32_t IndexCount  = 0;
        uint32_t VertexCount = 0;
        float3   PosMin;
        float3   PosMax;

        // Vertices
        {
            PrimitiveKey Key;

            Key.AccessorIds.resize(m_Model.GetNumVertexAttributes());
            for (Uint32 i = 0; i < m_Model.GetNumVertexAttributes(); ++i)
            {
                const auto& Attrib = m_Model.VertexAttributes[i];
                VERIFY_EXPR(Attrib.Name != nullptr);
                auto* pAttribId    = GltfPrimitive.GetAttribute(Attrib.Name);
                Key.AccessorIds[i] = pAttribId != nullptr ? *pAttribId : -1;
            }

            {
                auto* pPosAttribId = GltfPrimitive.GetAttribute("POSITION");
                VERIFY(pPosAttribId != nullptr, "Position attribute is required");

                const auto& PosAccessor = GltfModel.GetAccessor(*pPosAttribId);

                PosMin = PosAccessor.GetMinValues();
                PosMax = PosAccessor.GetMaxValues();
                if (m_CI.ComputeBoundingBoxes)
                {
                    ComputePrimitiveBoundingBox(GetGltfDataInfo(GltfModel, *pPosAttribId), PosMin, PosMax);
                }

                VertexCount = static_cast<uint32_t>(PosAccessor.GetCount());
            }

            auto offset_it = m_PrimitiveOffsets.find(Key);
            if (offset_it == m_PrimitiveOffsets.end())
            {
                auto Offset = ConvertVertexData(GltfModel, Key, VertexCount);
                VERIFY_EXPR(Offset != ~0u);
                offset_it = m_PrimitiveOffsets.emplace(Key, Offset).first;
            }
            VertexStart = offset_it->second;

#ifdef DILIGENT_DEBUG
            for (size_t i = 0; i < m_VertexData.size(); ++i)
            {
                VERIFY(m_Model.VertexData.Strides[i] == 0 || (m_VertexData[i].size() % m_Model.VertexData.Strides[i]) == 0, "Vertex data is misaligned");
            }
#endif
        }

        // Indices
        if (GltfPrimitive.GetIndicesId() >= 0)
        {
            IndexCount = ConvertIndexData(GltfModel, GltfPrimitive.GetIndicesId(), VertexStart);
            // Vertex offset is baked into the indices
            VertexStart = 0;
        }

        int MaterialId = GltfPrimitive.GetMaterialId();
        if (MaterialId < 0)
        {
            if (m_DefaultMaterialId < 0)
            {
                m_DefaultMaterialId = static_cast<int>(m_Model.Materials.size());
                m_Model.Materials.emplace_back();
            }
            MaterialId = m_DefaultMaterialId;
        }

        Primitive& NewPrimitive = NewMesh.Primitives.emplace_back(
            IndexStart,
            IndexCount,
            VertexStart,
            VertexCount,
            static_cast<Uint32>(MaterialId),
            PosMin,
            PosMax //
        );

        if (!LoadMorphTargets(GltfModel, GltfPrimitive, VertexCount, NewPrimitive))
            LOG_ERROR_MESSAGE("Failed to load morph targets for mesh '", NewMesh.Name, "' primitive ", prim);

        if (m_CI.PrimitiveLoadCallback)
            m_CI.PrimitiveLoadCallback(&GltfModel.Get(), &GltfPrimitive.Get(), NewPrimitive);
    }

    NewMesh.UpdateBoundingBox();

    if (m_CI.MeshLoadCallback)
        m_CI.MeshLoadCallback(&GltfModel.Get(), &GltfMesh.Get(), NewMesh);

    return &NewMesh;
}

template <typename GltfModelType>
Camera* ModelBuilder::LoadCamera(const GltfModelType& GltfModel,
                                 int                  GltfCameraIndex)
{
    if (GltfCameraIndex < 0)
        return nullptr;

    auto camera_it = m_CameraIndexRemapping.find(GltfCameraIndex);
    VERIFY(camera_it != m_CameraIndexRemapping.end(), "Camera with GLTF index ", GltfCameraIndex, " is not present in the map. This appears to be a bug.");
    const auto LoadedCameraId = camera_it->second;

    auto& NewCamera = m_Model.Cameras[LoadedCameraId];

    if (m_LoadedCameras.find(LoadedCameraId) != m_LoadedCameras.end())
    {
        // The camera has already been loaded
        return &NewCamera;
    }
    m_LoadedCameras.emplace(LoadedCameraId);

    const auto& GltfCam = GltfModel.GetCamera(GltfCameraIndex);

    NewCamera.Name = GltfCam.GetName();

    if (GltfCam.GetType() == "perspective")
    {
        NewCamera.Type = Camera::Projection::Perspective;

        const auto& PerspectiveCam{GltfCam.GetPerspective()};

        NewCamera.Perspective.AspectRatio = static_cast<float>(PerspectiveCam.GetAspectRatio());
        NewCamera.Perspective.YFov        = static_cast<float>(PerspectiveCam.GetYFov());
        NewCamera.Perspective.ZNear       = static_cast<float>(PerspectiveCam.GetZNear());
        NewCamera.Perspective.ZFar        = static_cast<float>(PerspectiveCam.GetZFar());
    }
    else if (GltfCam.GetType() == "orthographic")
    {
        NewCamera.Type = Camera::Projection::Orthographic;

        const auto& OrthoCam{GltfCam.GetOrthographic()};
        NewCamera.Orthographic.XMag  = static_cast<float>(OrthoCam.GetXMag());
        NewCamera.Orthographic.YMag  = static_cast<float>(OrthoCam.GetYMag());
        NewCamera.Orthographic.ZNear = static_cast<float>(OrthoCam.GetZNear());
        NewCamera.Orthographic.ZFar  = static_cast<float>(OrthoCam.GetZFar());
    }
    else
    {
        UNEXPECTED("Unexpected camera type: ", GltfCam.GetType());
    }

    return &NewCamera;
}

template <typename GltfModelType>
Light* ModelBuilder::LoadLight(const GltfModelType& GltfModel,
                               int                  GltfLightIndex)
{
    // https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Khronos/KHR_lights_punctual

    if (GltfLightIndex < 0)
        return nullptr;

    auto light_it = m_LightIndexRemapping.find(GltfLightIndex);
    VERIFY(light_it != m_LightIndexRemapping.end(), "Light with GLTF index ", GltfLightIndex, " is not present in the map. This appears to be a bug.");
    const auto LoadedLightId = light_it->second;

    auto& NewLight = m_Model.Lights[LoadedLightId];

    if (m_LoadedLights.find(LoadedLightId) != m_LoadedLights.end())
    {
        // The Light has already been loaded
        return &NewLight;
    }
    m_LoadedLights.emplace(LoadedLightId);

    const auto& GltfLight = GltfModel.GetLight(GltfLightIndex);

    NewLight.Name = GltfLight.GetName();
    if (GltfLight.GetType() == "directional")
    {
        NewLight.Type = Light::TYPE::DIRECTIONAL;
    }
    else if (GltfLight.GetType() == "point")
    {
        NewLight.Type = Light::TYPE::POINT;
    }
    else if (GltfLight.GetType() == "spot")
    {
        NewLight.Type           = Light::TYPE::SPOT;
        NewLight.InnerConeAngle = static_cast<float>(GltfLight.GetInnerConeAngle());
        NewLight.OuterConeAngle = static_cast<float>(GltfLight.GetOuterConeAngle());
    }
    else
    {
        UNEXPECTED("Unexpected light type: ", GltfLight.GetType());
    }

    const auto& Color = GltfLight.GetColor();
    for (size_t i = 0; i < std::min<size_t>(3, Color.size()); ++i)
        NewLight.Color[i] = static_cast<float>(Color[i]);

    NewLight.Intensity = static_cast<float>(GltfLight.GetIntensity());
    NewLight.Range     = static_cast<float>(GltfLight.GetRange());

    return &NewLight;
}

template <typename GltfModelType, typename MeshLoaderType>
Node* ModelBuilder::LoadNode(const GltfModelType& GltfModel,
                             Node*                Parent,
                             Scene&               scene,
                             int                  GltfNodeIndex,
                             MeshLoaderType&      MeshLoader)
{
    auto node_it = m_NodeIndexRemapping.find(GltfNodeIndex);
    VERIFY(node_it != m_NodeIndexRemapping.end(), "Node with GLTF index ", GltfNodeIndex, " is not present in the map. This appears to be a bug.");
    const auto LoadedNodeId = node_it->second;

    auto& NewNode = m_Model.Nodes[LoadedNodeId];
    VERIFY_EXPR(NewNode.Index == LoadedNodeId);
    // Add the node to the scene's linear nodes array
    scene.LinearNodes.emplace_back(&NewNode);

    if (m_LoadedNodes.find(LoadedNodeId) != m_LoadedNodes.end())
        return &NewNode;
    m_LoadedNodes.emplace(LoadedNodeId);

    const auto& GltfNode = GltfModel.GetNode(GltfNodeIndex);

    NewNode.Name    = GltfNode.GetName();
    NewNode.Parent  = Parent;
    NewNode.Visible = GltfNode.GetVisible();

    m_NodeIdToSkinId[LoadedNodeId] = GltfNode.GetSkinId();

    // Any node can define a local space transformation either by supplying a matrix property,
    // or any of translation, rotation, and scale properties (also known as TRS properties).

    if (GltfNode.GetTranslation().size() == 3)
    {
        NewNode.Translation = float3::MakeVector(GltfNode.GetTranslation().data());
    }

    if (GltfNode.GetRotation().size() == 4)
    {
        NewNode.Rotation.q = float4::MakeVector(GltfNode.GetRotation().data());
    }

    if (GltfNode.GetScale().size() == 3)
    {
        NewNode.Scale = float3::MakeVector(GltfNode.GetScale().data());
    }

    if (GltfNode.GetMatrix().size() == 16)
    {
        NewNode.Matrix = float4x4::MakeMatrix(GltfNode.GetMatrix().data());
    }

    NewNode.Weights.reserve(GltfNode.GetWeights().size());
    for (double Weight : GltfNode.GetWeights())
        NewNode.Weights.push_back(static_cast<float>(Weight));

    // Load children first
    NewNode.Children.reserve(GltfNode.GetChildrenIds().size());
    for (const auto ChildNodeIdx : GltfNode.GetChildrenIds())
    {
        NewNode.Children.push_back(LoadNode(GltfModel, &NewNode, scene, ChildNodeIdx, MeshLoader));
    }

    // Node contains mesh data
    NewNode.pMesh   = LoadMesh(GltfModel, GltfNode.GetMeshId(), MeshLoader);
    NewNode.pCamera = LoadCamera(GltfModel, GltfNode.GetCameraId());
    NewNode.pLight  = LoadLight(GltfModel, GltfNode.GetLightId());

    if (m_CI.NodeLoadCallback)
    {
        m_CI.NodeLoadCallback(&GltfModel.Get(), GltfNodeIndex, &GltfNode.Get(), NewNode);
    }

    return &NewNode;
}

template <typename GltfModelType>
Uint32 MeshLoader::ConvertVertexData(const GltfModelType& GltfModel,
                                     const PrimitiveKey&  Key,
                                     Uint32               VertexCount)
{
    Uint32 StartVertex = ~0u;

    // Note: different primitives may use different vertex attributes.
    //       Since all primitives share the same vertex buffers, we need to
    //       make sure that all buffers have consistently sizes.
    for (size_t i = 0; i < m_VertexData.size(); ++i)
    {
        const auto Stride = m_Model.VertexData.Strides[i];
        if (Stride == 0)
            continue; // Skip unused buffers

        VERIFY((m_VertexData[i].size() % Stride) == 0, "Buffer data size is not a multiple of the element stride");
        auto VertexOffset = static_cast<Uint32>(m_VertexData[i].size() / Stride);
        if (StartVertex == ~0u)
            StartVertex = VertexOffset;
        else
            VERIFY(m_VertexData[i].empty() || StartVertex == VertexOffset, "All vertex buffers must have the same number of vertices");
    }
    for (size_t i = 0; i < m_VertexData.size(); ++i)
    {
        const auto Stride = m_Model.VertexData.Strides[i];
        if (Stride == 0)
            continue;

        // Always resize non-empty buffers to ensure consistency
        if (m_CI.CreateStubVertexBuffers || !m_VertexData[i].empty())
        {
            m_VertexData[i].resize(size_t{StartVertex + VertexCount} * Stride);
        }
    }

    VERIFY_EXPR(Key.AccessorIds.size() == m_Model.GetNumVertexAttributes());
    for (Uint32 i = 0; i < m_Model.GetNumVertexAttributes(); ++i)
    {
        const auto& Attrib       = m_Model.VertexAttributes[i];
        const auto  BufferId     = Attrib.BufferId;
        const auto  VertexStride = m_Model.VertexData.Strides[BufferId];
        const auto  DataOffset   = size_t{StartVertex} * size_t{VertexStride};
        const auto  RequiredSize = DataOffset + size_t{VertexCount} * VertexStride;

        auto& VertexData = m_VertexData[BufferId];

        const auto AccessorId = Key.AccessorIds[i];
        if (AccessorId < 0)
        {
            if (Attrib.pDefaultValue != nullptr && VertexData.size() == RequiredSize)
            {
                const bool Written = VertexDataConverter::WriteDefault({
                    Attrib.pDefaultValue,
                    &VertexData[DataOffset + Attrib.RelativeOffset],
                    Attrib.ValueType,
                    Attrib.NumComponents,
                    VertexStride,
                    VertexCount,
                });
                VERIFY_EXPR(Written);
            }
            continue;
        }

        if (VertexData.size() < RequiredSize)
        {
            size_t OriginalSize = VertexData.size();
            VertexData.resize(RequiredSize);
            if (OriginalSize < DataOffset)
            {
                // We have to write default values for all attributes in this buffer
                // up to the current offset.
                WriteDefaultAttibutes(Attrib.BufferId, OriginalSize, DataOffset);
            }
        }

        const bool Written = WriteVertexAttribute(GetGltfDataInfo(GltfModel, AccessorId), Attrib,
                                                  &VertexData[DataOffset + Attrib.RelativeOffset], VertexStride, VertexCount);
        VERIFY_EXPR(Written);

        m_Model.VertexData.EnabledAttributeFlags |= (1u << i);
    }

    return StartVertex;
}

template <typename SrcType, typename DstType>
inline void MeshLoader::WriteIndexData(const void*                  pSrc,
                                       size_t                       SrcStride,
                                       std::vector<Uint8>::iterator dst_it,
                                       Uint32                       NumElements,
                                       Uint32                       BaseVertex)
{
    for (size_t i = 0; i < NumElements; ++i)
    {
        const auto& SrcInd = *reinterpret_cast<const SrcType*>(static_cast<const Uint8*>(pSrc) + i * SrcStride);
        auto&       DstInd = reinterpret_cast<DstType&>(*dst_it);

        DstInd = static_cast<DstType>(SrcInd + BaseVertex);
        dst_it += sizeof(DstType);
    }
}

template <typename GltfModelType>
Uint32 MeshLoader::ConvertIndexData(const GltfModelType& GltfModel,
                                    int                  AccessorId,
                                    Uint32               BaseVertex)
{
    VERIFY_EXPR(AccessorId >= 0);

    const auto GltfIndices = GetGltfDataInfo(GltfModel, AccessorId);
    const auto IndexSize   = m_Model.IndexData.IndexSize;
    const auto IndexCount  = static_cast<uint32_t>(GltfIndices.Count);

    auto IndexDataStart = m_IndexData.size();
    VERIFY((IndexDataStart % IndexSize) == 0, "Current offset is not a multiple of index size");
    m_IndexData.resize(IndexDataStart + size_t{IndexCount} * size_t{IndexSize});
    auto index_it = m_IndexData.begin() + IndexDataStart;

    const auto ComponentType = GltfIndices.Accessor.GetComponentType();
    const auto SrcStride     = static_cast<size_t>(GltfIndices.ByteStride);
    VERIFY(SrcStride >= GetValueSize(ComponentType), "Byte stride (", SrcStride, ") is too small.");
    VERIFY_EXPR(IndexSize == 4 || IndexSize == 2);
    switch (ComponentType)
    {
        case VT_UINT32:
            if (IndexSize == 4)
                WriteIndexData<Uint32, Uint32>(GltfIndices.pData, SrcStride, index_it, IndexCount, BaseVertex);
            else
                WriteIndexData<Uint32, Uint16>(GltfIndices.pData, SrcStride, index_it, IndexCount, BaseVertex);
            break;

        case VT_UINT16:
            if (IndexSize == 4)
                WriteIndexData<Uint16, Uint32>(GltfIndices.pData, SrcStride, index_it, IndexCount, BaseVertex);
            else
                WriteIndexData<Uint16, Uint16>(GltfIndices.pData, SrcStride, index_it, IndexCount, BaseVertex);
            break;

        case VT_UINT8:
            if (IndexSize == 4)
                WriteIndexData<Uint8, Uint32>(GltfIndices.pData, SrcStride, index_it, IndexCount, BaseVertex);
            else
                WriteIndexData<Uint8, Uint16>(GltfIndices.pData, SrcStride, index_it, IndexCount, BaseVertex);
            break;

        default:
            UNEXPECTED("Index component type ", GetValueTypeString(ComponentType), " is not supported!");
            return 0;
    }

    return IndexCount;
}

template <typename GltfModelType>
void ModelBuilder::LoadSkins(const GltfModelType& GltfModel)
{
    m_Model.Skins.resize(GltfModel.GetSkinCount());
    for (size_t i = 0; i < GltfModel.GetSkinCount(); ++i)
    {
        const auto& GltfSkin = GltfModel.GetSkin(i);
        auto&       NewSkin  = m_Model.Skins[i];

        NewSkin.Name = GltfSkin.GetName();

        // Find skeleton root node
        if (GltfSkin.GetSkeletonId() >= 0)
        {
            NewSkin.pSkeletonRoot = NodeFromGltfIndex(GltfSkin.GetSkeletonId());
        }

        // Find joint nodes
        for (int JointIndex : GltfSkin.GetJointIds())
        {
            if (auto* node = NodeFromGltfIndex(JointIndex))
            {
                NewSkin.Joints.push_back(node);
            }
        }

        // Get inverse bind matrices from buffer
        if (GltfSkin.GetInverseBindMatricesId() >= 0)
        {
            const auto GltfSkins = GetGltfDataInfo(GltfModel, GltfSkin.GetInverseBindMatricesId());
            NewSkin.InverseBindMatrices.resize(GltfSkins.Count);
            VERIFY(GltfSkins.ByteStride == sizeof(float4x4), "Tightly packed skin data is expected.");
            memcpy(NewSkin.InverseBindMatrices.data(), GltfSkins.pData, GltfSkins.Count * sizeof(float4x4));
        }
    }
}

template <typename GltfModelType>
void ModelBuilder::LoadAnimations(const GltfModelType& GltfModel)
{
    const auto AnimationCount = GltfModel.GetAnimationCount();
    m_Model.Animations.resize(AnimationCount);
    for (size_t anim = 0; anim < AnimationCount; ++anim)
    {
        const auto& GltfAnim = GltfModel.GetAnimation(anim);
        auto&       Anim     = m_Model.Animations[anim];

        Anim.Name = GltfAnim.GetName();
        if (Anim.Name.empty())
        {
            Anim.Name = std::to_string(anim);
        }

        // Samplers
        const auto SamplerCount = GltfAnim.GetSamplerCount();
        Anim.Samplers.reserve(SamplerCount);
        for (size_t sam = 0; sam < SamplerCount; ++sam)
        {
            const auto& GltfSam = GltfAnim.GetSampler(sam);

            Anim.Samplers.emplace_back(GltfSam.GetInterpolation());
            auto& AnimSampler = Anim.Samplers.back();

            // Read sampler input time values
            {
                const auto GltfInputs = GetGltfDataInfo(GltfModel, GltfSam.GetInputId());
                VERIFY(GltfInputs.Accessor.GetComponentType() == VT_FLOAT32, "Float32 data is expected.");
                VERIFY(GltfInputs.ByteStride == sizeof(float), "Tightly packed data is expected.");

                AnimSampler.Inputs.resize(GltfInputs.Count);
                memcpy(AnimSampler.Inputs.data(), GltfInputs.pData, sizeof(float) * GltfInputs.Count);

                // Note that different samplers may have different time ranges.
                // We need to find the overall animation time range.
                Anim.Start = std::min(Anim.Start, AnimSampler.Inputs.front());
                Anim.End   = std::max(Anim.End, AnimSampler.Inputs.back());
#ifdef DILIGENT_DEVELOPMENT
                for (size_t i = 0; i + 1 < AnimSampler.Inputs.size(); ++i)
                {
                    if (AnimSampler.Inputs[i] >= AnimSampler.Inputs[i + 1])
                    {
                        LOG_ERROR_MESSAGE("Animation '", Anim.Name, "' sampler ", sam, " input time values are not monotonic at index ", i);
                    }
                }
#endif
            }


            // Read sampler output values
            {
                const auto GltfOutputs          = GetGltfDataInfo(GltfModel, GltfSam.GetOutputId());
                const auto SourceComponentCount = GltfOutputs.Accessor.GetNumComponents();
                const auto OutputValueType      = GltfOutputs.Accessor.GetComponentType();
                const auto ComponentSize        = GetValueSize(OutputValueType);
                if (SourceComponentCount <= 0 || ComponentSize == 0)
                {
                    LOG_WARNING_MESSAGE("Animation '", Anim.Name, "' sampler ", sam,
                                        " has an invalid output accessor type");
                    continue;
                }

                const size_t NumComponents = static_cast<size_t>(SourceComponentCount);
                if (NumComponents > std::numeric_limits<Uint32>::max() ||
                    NumComponents > std::numeric_limits<size_t>::max() / ComponentSize)
                {
                    LOG_WARNING_MESSAGE("Animation '", Anim.Name, "' sampler ", sam,
                                        " has an invalid output accessor size");
                    continue;
                }

                const size_t OutputElementSize = NumComponents * ComponentSize;
                if (OutputElementSize > static_cast<size_t>((std::numeric_limits<int>::max)()) ||
                    GltfOutputs.ByteStride < static_cast<int>(OutputElementSize) ||
                    GltfOutputs.Count > std::numeric_limits<size_t>::max() / OutputElementSize ||
                    (GltfOutputs.Count != 0 && GltfOutputs.pData == nullptr))
                {
                    LOG_WARNING_MESSAGE("Animation '", Anim.Name, "' sampler ", sam,
                                        " has an invalid output accessor layout");
                    continue;
                }

                AnimSampler.OutputValueType      = OutputValueType;
                AnimSampler.OutputComponentCount = static_cast<Uint32>(NumComponents);
                AnimSampler.OutputIsNormalized   = GltfOutputs.Accessor.IsNormalized();
                AnimSampler.OutputData.resize(GltfOutputs.Count * OutputElementSize);
                if (GltfOutputs.Count != 0 && static_cast<size_t>(GltfOutputs.ByteStride) == OutputElementSize)
                {
                    std::memcpy(AnimSampler.OutputData.data(), GltfOutputs.pData,
                                AnimSampler.OutputData.size());
                }
                else
                {
                    for (size_t i = 0; i < GltfOutputs.Count; ++i)
                    {
                        std::memcpy(AnimSampler.OutputData.data() + i * OutputElementSize,
                                    static_cast<const Uint8*>(GltfOutputs.pData) + GltfOutputs.ByteStride * i,
                                    OutputElementSize);
                    }
                }
            }
        }

        const auto ChannelCount = GltfAnim.GetChannelCount();
        Anim.Channels.reserve(ChannelCount);
        for (size_t chnl = 0; chnl < ChannelCount; ++chnl)
        {
            const auto& GltfChannel = GltfAnim.GetChannel(chnl);

            const auto SamplerIndex = GltfChannel.GetSamplerId();
            if (SamplerIndex < 0 || static_cast<size_t>(SamplerIndex) >= Anim.Samplers.size())
            {
                LOG_WARNING_MESSAGE("Skipping animation '", Anim.Name, "' channel ", chnl,
                                    " because it references an invalid sampler");
                continue;
            }

            const auto PathType = GltfChannel.GetPathType();
            if (PathType == AnimationChannel::PATH_TYPE::POINTER)
            {
                const std::string&            Pointer = GltfChannel.GetPointer();
                AnimationChannel::OBJECT_TYPE ObjectType;
                const void*                   pObject = nullptr;
                std::string                   PropertyPath;
                if (!ResolveAnimationPointerTarget(Pointer, ObjectType, pObject, PropertyPath))
                {
                    LOG_WARNING_MESSAGE("Skipping animation '", Anim.Name, "' channel ", chnl,
                                        " because its KHR_animation_pointer target does not resolve to a loaded object");
                    continue;
                }

                Anim.Channels.emplace_back(ObjectType, pObject, std::move(PropertyPath),
                                           static_cast<Uint32>(SamplerIndex));
                continue;
            }

            if (PathType == AnimationChannel::PATH_TYPE::UNKNOWN)
            {
                LOG_WARNING_MESSAGE("Skipping animation '", Anim.Name, "' channel ", chnl,
                                    " with unsupported target path");
                continue;
            }

            const auto NodeId = GltfChannel.GetTargetNodeId();
            if (NodeId < 0)
                continue;

            auto* pNode = NodeFromGltfIndex(NodeId);
            if (pNode == nullptr)
                continue;

            Anim.Channels.emplace_back(PathType, pNode, static_cast<Uint32>(SamplerIndex));
        }
    }
}

template <typename GltfModelType>
void ModelBuilder::LoadAnimationsAndSkins(const GltfModelType& GltfModel)
{
    LoadAnimations(GltfModel);

    if (GltfModel.GetSkinCount() == 0)
        return;

    LoadSkins(GltfModel);

    // Assign skins
    for (int i = 0; i < static_cast<int>(m_Model.Nodes.size()); ++i)
    {
        VERIFY_EXPR(m_Model.Nodes[i].Index == i);
        auto skin_it = m_NodeIdToSkinId.find(i);
        if (skin_it != m_NodeIdToSkinId.end())
        {
            const auto SkinIndex = skin_it->second;
            if (SkinIndex >= 0)
            {
                auto& N               = m_Model.Nodes[i];
                N.pSkin               = &m_Model.Skins[SkinIndex];
                N.SkinTransformsIndex = m_Model.SkinTransformsCount++;
            }
        }
        else
        {
            UNEXPECTED("Node ", i, " has no assigned skin id. This appears to be a bug.");
        }
    }
}

template <typename GltfModelType, typename MeshLoaderType>
void ModelBuilder::BuildModel(const GltfModelType& GltfModel,
                              int                  SceneIndex,
                              MeshLoaderType&      MeshLoader)
{
    LoadScenes(GltfModel, SceneIndex);

    for (const auto& scene : m_Model.Scenes)
    {
        for (const auto* pNode : scene.RootNodes)
        {
            // We temporarily store GLTF node index in the pointer
            const auto GltfNodeId = static_cast<int>(reinterpret_cast<size_t>(pNode));
            AllocateNode(GltfModel, GltfNodeId);
        }
    }

    m_Model.Nodes.shrink_to_fit();
    m_Model.Meshes.shrink_to_fit();
    m_Model.Cameras.shrink_to_fit();

    for (auto& scene : m_Model.Scenes)
    {
        for (size_t i = 0; i < scene.RootNodes.size(); ++i)
        {
            auto&      pNode      = scene.RootNodes[i];
            const auto GltfNodeId = static_cast<int>(reinterpret_cast<size_t>(pNode));
            pNode                 = LoadNode(GltfModel, nullptr, scene, GltfNodeId, MeshLoader);
        }
        scene.LinearNodes.shrink_to_fit();
    }
    m_Model.Materials.shrink_to_fit();
    VERIFY_EXPR(m_LoadedNodes.size() == m_Model.Nodes.size());
    VERIFY_EXPR(m_LoadedMeshes.size() == m_Model.Meshes.size());
    VERIFY_EXPR(m_LoadedCameras.size() == m_Model.Cameras.size());
    VERIFY_EXPR(m_LoadedLights.size() == m_Model.Lights.size());

    LoadAnimationsAndSkins(GltfModel);
}

class MaterialBuilder
{
public:
    MaterialBuilder(Material& Mat) noexcept :
        m_Material{Mat}
    {
        const Uint32 MaxActiveTexAttribIdx = Mat.GetMaxActiveTextureAttribIdx();
        if (MaxActiveTexAttribIdx != Material::InvalidTextureAttribIdx)
        {
            EnsureTextureAttribCount(MaxActiveTexAttribIdx + 1);
            Mat.ProcessActiveTextureAttibs(
                [&](Uint32 Idx, const Material::TextureAttribs& Texture, int TextureId) //
                {
                    m_TextureAttribs[Idx] = Texture;
                    m_TextureIds[Idx]     = TextureId;
                    return true;
                });
        }
    }

    void SetTextureId(Uint32 Idx, int TextureId)
    {
        EnsureTextureAttribCount(Idx + 1);
        m_TextureIds[Idx] = TextureId;
    }

    /// Returns the complete texture attributes, creating storage for Idx as needed.
    Material::TextureAttribs& GetTextureAttrib(Uint32 Idx)
    {
        EnsureTextureAttribCount(Idx + 1);
        return m_TextureAttribs[Idx];
    }

    /// Sets the complete UV transform: scale, counter-clockwise rotation in radians,
    /// then offset. Storage for Idx is created as needed; Finalize() publishes the
    /// transform together with the other texture attributes.
    void SetTextureUVTransform(Uint32 Idx, float2 Scale, float Rotation, float2 Offset)
    {
        // Copy the inputs by value because growing storage may relocate their source attributes.
        EnsureTextureAttribCount(Idx + 1);
        m_TextureAttribs[Idx].SetUVTransform(Scale, Rotation, Offset);
    }

    /// Resets shader attributes and UV transform components to their defaults.
    /// The texture ID is preserved; use SetTextureId() to change it separately.
    void ResetTextureAttrib(Uint32 Idx)
    {
        EnsureTextureAttribCount(Idx + 1);
        m_TextureAttribs[Idx] = {};
    }

    void Finalize() const
    {
        m_Material.ActiveTextureAttribs |= m_ForcedActiveTextureAttribs;

        VERIFY_EXPR(m_TextureAttribs.size() == m_TextureIds.size());

        Uint32 NumActiveTextureAttribs = 0;
        for (Uint32 i = 0; i < m_TextureAttribs.size(); ++i)
        {
            static const Material::TextureShaderAttribs DefaultAttribs{};
            const Material::TextureAttribs&             Texture = m_TextureAttribs[i];
            if (m_TextureIds[i] != -1 || Texture.UVScale != float2{1, 1} || Texture.UVRotation != 0 ||
                memcmp(&Texture.ShaderAttribs, &DefaultAttribs, sizeof(DefaultAttribs)) != 0)
            {
                m_Material.ActiveTextureAttribs |= (1u << i);
            }
            if (m_Material.IsTextureAttribActive(i))
                ++NumActiveTextureAttribs;
        }

        VERIFY_EXPR(NumActiveTextureAttribs == m_Material.GetNumActiveTextureAttribs());

        if (NumActiveTextureAttribs > 0)
        {
            m_Material.TextureAttributes = std::make_unique<Material::TextureAttribs[]>(NumActiveTextureAttribs);
            m_Material.TextureIds        = std::make_unique<int[]>(NumActiveTextureAttribs);
            m_Material.ProcessActiveTextureAttibs(
                [&](Uint32 Idx, Material::TextureAttribs& Texture, int& TextureId) //
                {
                    Texture   = m_TextureAttribs[Idx];
                    TextureId = m_TextureIds[Idx];
                    return true;
                });
        }
    }

    static void EnsureTextureAttribActive(Material& Mat, Uint32 Idx)
    {
        if (Mat.IsTextureAttribActive(Idx))
            return;

        MaterialBuilder Builder{Mat};
        Builder.EnsureTextureAttribCount(Idx + 1);
        Builder.m_ForcedActiveTextureAttribs |= (1u << Idx);
        Builder.Finalize();
    }

    Material::ShaderAttribs& GetShaderAttribs() { return m_Material.Attribs; }

private:
    void EnsureTextureAttribCount(size_t Count)
    {
        VERIFY_EXPR(m_TextureAttribs.size() == m_TextureIds.size());
        if (m_TextureAttribs.size() < Count)
            m_TextureAttribs.resize(Count);
        if (m_TextureIds.size() < Count)
            m_TextureIds.resize(Count, -1);
    }

private:
    Material& m_Material;

    decltype(Material::ActiveTextureAttribs) m_ForcedActiveTextureAttribs = 0;

    std::vector<int>                      m_TextureIds;
    std::vector<Material::TextureAttribs> m_TextureAttribs;
};

} // namespace GLTF

} // namespace Diligent
