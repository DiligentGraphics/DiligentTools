/*
 *  Copyright 2019-2026 Diligent Graphics LLC
 *  Copyright 2015-2019 Egor Yusov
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

/// \file
/// GLTF loader implementation.

#include <vector>
#include <array>
#include <cfloat>
#include <unordered_map>
#include <atomic>
#include <functional>
#include <string>
#include <memory>
#include <limits>
#include <algorithm>
#include <utility>

#include "../../../DiligentCore/Platforms/interface/PlatformMisc.hpp"
#include "../../../DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "../../../DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "../../../DiligentCore/Graphics/GraphicsEngine/interface/GraphicsTypesX.hpp"
#include "../../../DiligentCore/Graphics/GraphicsTools/interface/GPUUploadManager.h"
#include "../../../DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../../../DiligentCore/Common/interface/AdvancedMath.hpp"
#include "../../../DiligentCore/Common/interface/SharedMutex.hpp"
#include "../../../DiligentCore/Common/interface/STDAllocator.hpp"
#include "GLTFDocument.hpp"
#include "GLTFResourceManager.hpp"

namespace tinygltf
{

class Node;
class Model;
struct Mesh;
struct Material;
struct Image;
struct Texture;

} // namespace tinygltf

namespace Diligent
{

enum IMAGE_FILE_FORMAT : Uint8;

namespace GLTF
{

class MeshLoader;
class ModelBuilder;
class MaterialBuilder;

/// Texture attribute description.
struct TextureAttributeDesc
{
    /// Texture attribute name (e.g. `"baseColorTexture"`, `"metallicRoughnessTexture"`, etc.)
    const char* Name = nullptr;

    /// Texture attribute index in Material.ShaderAttribs (e.g. UVSelectorX, TextureSliceX, UVScaleBias[X]).
    Uint32 Index = 0;
};

static constexpr char BaseColorTextureName[]            = "baseColorTexture";
static constexpr char MetallicRoughnessTextureName[]    = "metallicRoughnessTexture";
static constexpr char NormalTextureName[]               = "normalTexture";
static constexpr char OcclusionTextureName[]            = "occlusionTexture";
static constexpr char EmissiveTextureName[]             = "emissiveTexture";
static constexpr char DiffuseTextureName[]              = "diffuseTexture";
static constexpr char SpecularGlossinessTextureName[]   = "specularGlossinessTexture";
static constexpr char ClearcoatTextureName[]            = "clearcoatTexture";
static constexpr char ClearcoatRoughnessTextureName[]   = "clearcoatRoughnessTexture";
static constexpr char ClearcoatNormalTextureName[]      = "clearcoatNormalTexture";
static constexpr char SheenColorTextureName[]           = "sheenColorTexture";
static constexpr char SheenRoughnessTextureName[]       = "sheenRoughnessTexture";
static constexpr char AnisotropyTextureName[]           = "anisotropyTexture";
static constexpr char IridescenceTextureName[]          = "iridescenceTexture";
static constexpr char IridescenceThicknessTextureName[] = "iridescenceThicknessTexture";
static constexpr char TransmissionTextureName[]         = "transmissionTexture";
static constexpr char ThicknessTextureName[]            = "thicknessTexture";
static constexpr char SpecularTextureName[]             = "specularTexture";
static constexpr char SpecularColorTextureName[]        = "specularColorTexture";

static constexpr Uint32 DefaultBaseColorTextureAttribId            = 0;
static constexpr Uint32 DefaultMetallicRoughnessTextureAttribId    = 1;
static constexpr Uint32 DefaultNormalTextureAttribId               = 2;
static constexpr Uint32 DefaultOcclusionTextureAttribId            = 3;
static constexpr Uint32 DefaultEmissiveTextureAttribId             = 4;
static constexpr Uint32 DefaultDiffuseTextureAttribId              = 0; // Same as base color
static constexpr Uint32 DefaultSpecularGlossinessTextureAttibId    = 1; // Same as metallic-roughness
static constexpr Uint32 DefaultClearcoatTextureAttribId            = 5;
static constexpr Uint32 DefaultClearcoatRoughnessTextureAttribId   = 6;
static constexpr Uint32 DefaultClearcoatNormalTextureAttribId      = 7;
static constexpr Uint32 DefaultSheenColorTextureAttribId           = 8;
static constexpr Uint32 DefaultSheenRoughnessTextureAttribId       = 9;
static constexpr Uint32 DefaultAnisotropyTextureAttribId           = 10;
static constexpr Uint32 DefaultIridescenceTextureAttribId          = 11;
static constexpr Uint32 DefaultIridescenceThicknessTextureAttribId = 12;
static constexpr Uint32 DefaultTransmissionTextureAttribId         = 13;
static constexpr Uint32 DefaultThicknessTextureAttribId            = 14;
static constexpr Uint32 DefaultSpecularTextureAttribId             = 15;
static constexpr Uint32 DefaultSpecularColorTextureAttribId        = 16;

// clang-format off
static constexpr std::array<TextureAttributeDesc, 19> DefaultTextureAttributes =
{
    // Metallic-roughness
    TextureAttributeDesc{BaseColorTextureName,            DefaultBaseColorTextureAttribId},
    TextureAttributeDesc{MetallicRoughnessTextureName,    DefaultMetallicRoughnessTextureAttribId},
    TextureAttributeDesc{NormalTextureName,               DefaultNormalTextureAttribId},
    TextureAttributeDesc{OcclusionTextureName,            DefaultOcclusionTextureAttribId},
    TextureAttributeDesc{EmissiveTextureName,             DefaultEmissiveTextureAttribId},
    TextureAttributeDesc{ClearcoatTextureName,            DefaultClearcoatTextureAttribId},
    TextureAttributeDesc{ClearcoatRoughnessTextureName,   DefaultClearcoatRoughnessTextureAttribId},
    TextureAttributeDesc{ClearcoatNormalTextureName,      DefaultClearcoatNormalTextureAttribId},
    TextureAttributeDesc{SheenColorTextureName,           DefaultSheenColorTextureAttribId},
    TextureAttributeDesc{SheenRoughnessTextureName,       DefaultSheenRoughnessTextureAttribId},
    TextureAttributeDesc{AnisotropyTextureName,           DefaultAnisotropyTextureAttribId},
    TextureAttributeDesc{IridescenceTextureName,          DefaultIridescenceTextureAttribId},
    TextureAttributeDesc{IridescenceThicknessTextureName, DefaultIridescenceThicknessTextureAttribId},
    TextureAttributeDesc{TransmissionTextureName,         DefaultTransmissionTextureAttribId},
    TextureAttributeDesc{ThicknessTextureName,            DefaultThicknessTextureAttribId},
    TextureAttributeDesc{SpecularTextureName,             DefaultSpecularTextureAttribId},
    TextureAttributeDesc{SpecularColorTextureName,        DefaultSpecularColorTextureAttribId},

    // Specular-glossiness
    TextureAttributeDesc{DiffuseTextureName,            DefaultDiffuseTextureAttribId},
    TextureAttributeDesc{SpecularGlossinessTextureName, DefaultSpecularGlossinessTextureAttibId}
};
// clang-format on

/// Material loading context.
struct MaterialLoadContext
{
    const TextureAttributeDesc* TextureAttributes    = DefaultTextureAttributes.data();
    Uint32                      NumTextureAttributes = static_cast<Uint32>(DefaultTextureAttributes.size());

    const TextureAttributeDesc& GetTextureAttribute(size_t Idx) const;

    /// Returns the material texture attribute index in Material.ShaderAttribs for
    /// the given texture attribute name, or -1 if the attribute is not defined.
    int GetTextureAttributeIndex(const char* Name) const;
};


struct Material
{
    enum PBR_WORKFLOW
    {
        PBR_WORKFLOW_METALL_ROUGH = 0,
        PBR_WORKFLOW_SPEC_GLOSS,
        PBR_WORKFLOW_UNLIT
    };

    enum ALPHA_MODE
    {
        ALPHA_MODE_OPAQUE = 0,
        ALPHA_MODE_MASK,
        ALPHA_MODE_BLEND,
        ALPHA_MODE_NUM_MODES
    };

    // Material attributes packed in a shader-friendly format
    struct ShaderAttribs
    {
        float4 BaseColorFactor = float4{1, 1, 1, 1};

        float3 EmissiveFactor = float3{0, 0, 0};
        float  NormalScale    = 1;

        union
        {
            struct
            {
                float IOR;
                float Padding[2];
            };
            float3 SpecularFactor = float3{1, 1, 1};
        };
        float ClearcoatNormalScale = 1;

        int   Workflow       = PBR_WORKFLOW_METALL_ROUGH;
        int   AlphaMode      = ALPHA_MODE_OPAQUE;
        float AlphaCutoff    = 0.5f;
        float MetallicFactor = 1;

        union
        {
            float RoughnessFactor = 1;
            float GlossinessFactor;
        };
        float OcclusionFactor          = 1;
        float ClearcoatFactor          = 0;
        float ClearcoatRoughnessFactor = 0;

        // Any user-specific data
        float4 CustomData = float4{0, 0, 0, 0};

        ShaderAttribs(PBR_WORKFLOW _Workflow = PBR_WORKFLOW_METALL_ROUGH) noexcept :
            Workflow{_Workflow}
        {
            if (Workflow == PBR_WORKFLOW_SPEC_GLOSS)
            {
                GlossinessFactor = 1;
            }
            else
            {
                IOR        = 1.5f;
                Padding[0] = 0.f;
                Padding[1] = 0.f;
            }
        }
    };
    static_assert(sizeof(ShaderAttribs) == 96, "Unexpected size of ShaderAttribs");
    ShaderAttribs Attribs;

    struct SpecularShaderAttribs
    {
        float3 ColorFactor = float3{1, 1, 1};
        float  Factor      = 1;
    };
    static_assert(sizeof(SpecularShaderAttribs) % 16 == 0, "SpecularShaderAttribs struct must be 16-byte aligned");
    std::unique_ptr<SpecularShaderAttribs> Specular;

    struct SheenShaderAttribs
    {
        float3 ColorFactor     = float3{0, 0, 0};
        float  RoughnessFactor = 0;
    };
    static_assert(sizeof(ShaderAttribs) % 16 == 0, "SheenShaderAttribs struct must be 16-byte aligned");
    std::unique_ptr<SheenShaderAttribs> Sheen;

    struct AnisotropyShaderAttribs
    {
        float Strength   = 0;
        float Rotation   = 0;
        float Padding[2] = {};
    };
    static_assert(sizeof(AnisotropyShaderAttribs) % 16 == 0, "AnisotropyShaderAttribs struct must be 16-byte aligned");
    std::unique_ptr<AnisotropyShaderAttribs> Anisotropy;

    struct IridescenceShaderAttribs
    {
        float Factor           = 0;
        float IOR              = 1.3f;
        float ThicknessMinimum = 100;
        float ThicknessMaximum = 400;
    };
    static_assert(sizeof(IridescenceShaderAttribs) % 16 == 0, "IridescenceShaderAttribs struct must be 16-byte aligned");
    std::unique_ptr<IridescenceShaderAttribs> Iridescence;

    struct TransmissionShaderAttribs
    {
        float Factor     = 0;
        float Padding[3] = {};
    };
    static_assert(sizeof(TransmissionShaderAttribs) == 16, "Unexpected size of TransmissionShaderAttribs");
    std::unique_ptr<TransmissionShaderAttribs> Transmission;

    struct VolumeShaderAttribs
    {
        float3 AttenuationColor = float3{1, 1, 1};
        float  ThicknessFactor  = 0;

        float AttenuationDistance = +FLT_MAX;
        float Padding[3]          = {};
    };
    static_assert(sizeof(VolumeShaderAttribs) % 16 == 0, "VolumeShaderAttribs struct must be 16-byte aligned");
    std::unique_ptr<VolumeShaderAttribs> Volume;

    struct TextureShaderAttribs
    {
        // [0:2]  - UV selector
        // [3:5]  - U(S) wrap mode. 0 - Repeat, 1 - Mirror, 2 - Clamp
        // [6:8]  - V(T) wrap mode. 0 - Repeat, 1 - Mirror, 2 - Clamp
        // [9:12] - Sampling mip level count, including the base level (1 through 15).
        Uint32 PackedProps  = MipLevelCountShiftedMask; // Default: UV Selector = -1, WrapU = WrapV = Repeat, maximum mip count
        float  TextureSlice = 0;
        float  UBias        = 0;
        float  VBias        = 0;

        float2x2 UVScaleAndRotation = float2x2::Identity();

        // Atlas UV scale and bias are applied after the UV transform.
        float4 AtlasUVScaleAndBias = float4{1, 1, 0, 0};


        static constexpr Uint32 UVSelectorShift       = 0;
        static constexpr Uint32 UVSelectorBits        = 3;
        static constexpr Uint32 UVSelectorMask        = (1u << UVSelectorBits) - 1u;
        static constexpr Uint32 UVSelectorShiftedMask = UVSelectorMask << UVSelectorShift;

        static constexpr Uint32 WrapUShift       = UVSelectorShift + UVSelectorBits;
        static constexpr Uint32 WrapUBits        = 3;
        static constexpr Uint32 WrapUMask        = (1u << WrapUBits) - 1u;
        static constexpr Uint32 WrapUShiftedMask = WrapUMask << WrapUShift;

        static constexpr Uint32 WrapVShift       = WrapUShift + WrapUBits;
        static constexpr Uint32 WrapVBits        = 3;
        static constexpr Uint32 WrapVMask        = (1u << WrapVBits) - 1u;
        static constexpr Uint32 WrapVShiftedMask = WrapVMask << WrapVShift;

        static constexpr Uint32 MipLevelCountShift       = WrapVShift + WrapVBits;
        static constexpr Uint32 MipLevelCountBits        = 4;
        static constexpr Uint32 MipLevelCountMask        = (1u << MipLevelCountBits) - 1u;
        static constexpr Uint32 MipLevelCountShiftedMask = MipLevelCountMask << MipLevelCountShift;

        void SetUVSelector(int Selector)
        {
            Selector = (std::max)(Selector + 1, 0);
            VERIFY_EXPR(static_cast<Uint32>(Selector) <= UVSelectorMask);
            PackedProps &= ~UVSelectorShiftedMask;
            PackedProps |= (static_cast<Uint32>(Selector) & UVSelectorMask) << UVSelectorShift;
        }
        int GetUVSelector() const
        {
            return static_cast<int>((PackedProps >> UVSelectorShift) & UVSelectorMask) - 1;
        }

        static_assert(TEXTURE_ADDRESS_WRAP == 1, "TEXTURE_ADDRESS_WRAP must be 1");
        static_assert(TEXTURE_ADDRESS_MIRROR == 2, "TEXTURE_ADDRESS_MIRROR must be 2");
        static_assert(TEXTURE_ADDRESS_CLAMP == 3, "TEXTURE_ADDRESS_CLAMP must be 3");
        void SetWrapUMode(TEXTURE_ADDRESS_MODE AddressMode)
        {
            VERIFY_EXPR(AddressMode != TEXTURE_ADDRESS_UNKNOWN && static_cast<Uint32>(AddressMode) <= WrapUMask);
            PackedProps &= ~WrapUShiftedMask;
            PackedProps |= (((std::max)(static_cast<Uint32>(AddressMode), 1u) - 1u) & WrapUMask) << WrapUShift;
        }
        void SetWrapVMode(TEXTURE_ADDRESS_MODE AddressMode)
        {
            VERIFY_EXPR(AddressMode != TEXTURE_ADDRESS_UNKNOWN && static_cast<Uint32>(AddressMode) <= WrapVMask);
            PackedProps &= ~WrapVShiftedMask;
            PackedProps |= (((std::max)(static_cast<Uint32>(AddressMode), 1u) - 1u) & WrapVMask) << WrapVShift;
        }
        TEXTURE_ADDRESS_MODE GetWrapUMode() const
        {
            return static_cast<TEXTURE_ADDRESS_MODE>(((PackedProps >> WrapUShift) & WrapUMask) + 1u);
        }
        TEXTURE_ADDRESS_MODE GetWrapVMode() const
        {
            return static_cast<TEXTURE_ADDRESS_MODE>(((PackedProps >> WrapVShift) & WrapVMask) + 1u);
        }

        /// Sets the sampling mip level count, including the base level.
        /// The count must be between 1 and 15. The default maximum count adds
        /// no sampling restriction beyond the texture and atlas region limits.
        void SetMipLevelCount(Uint32 MipLevelCount)
        {
            VERIFY_EXPR(MipLevelCount != 0 && MipLevelCount <= MipLevelCountMask);
            PackedProps &= ~MipLevelCountShiftedMask;
            PackedProps |= (MipLevelCount & MipLevelCountMask) << MipLevelCountShift;
        }

        /// Returns the sampling mip level count, including the base level.
        Uint32 GetMipLevelCount() const
        {
            return (PackedProps >> MipLevelCountShift) & MipLevelCountMask;
        }
    };
    static_assert(sizeof(TextureShaderAttribs) % 16 == 0, "TextureShaderAttribs struct must be 16-byte aligned");

    /// Shader attributes and retained UV transform components for a material texture.
    struct TextureAttribs
    {
        /// Attributes used for rendering. Direct matrix edits do not update UVScale or UVRotation.
        TextureShaderAttribs ShaderAttribs;

        /// UV scale retained by the loader or SetUVTransform().
        float2 UVScale{1, 1};

        /// Counter-clockwise UV rotation in radians. Angles are not wrapped.
        float UVRotation = 0;

        /// Sets the complete UV transform: scale, counter-clockwise rotation in radians,
        /// then offset. The offset is stored in ShaderAttribs.UBias/VBias.
        void SetUVTransform(const float2& Scale, float Rotation, const float2& Offset)
        {
            UVScale    = Scale;
            UVRotation = Rotation;

            ShaderAttribs.UBias = Offset.x;
            ShaderAttribs.VBias = Offset.y;

            ShaderAttribs.UVScaleAndRotation = float2x2::Scale(Scale.x, Scale.y);
            if (Rotation != 0)
            {
                // UV rotation is counter-clockwise, which rotates the image clockwise.
                ShaderAttribs.UVScaleAndRotation *= float2x2::Rotation(-Rotation);
            }
        }
    };

private:
    // Texture indices in Model.Textures array, for each attribute.
    //  _________________            _______________________         __________________
    // |                 |          |                       |       |                   |
    // |   GLTF Model    |          |       Material        |       |       Model       |
    // |                 |          |                       |       |                   |
    // |                 |          |      TextureIds       |       |     Textures      |
    // | "normalTexture" |          | [   |   | 3 |   |   ] |       | [   |   |   |   ] |
    // |      |          |          |          A |          |       |               A   |
    // |      |_ _ _ _ _ |_ _ _2_ _ |_ _ _ _ _ | |_ _ _ _ __|_ _3_ _|_ _ _ _ _ _ _ _|   |
    // |                 |     A    |                       |       |                   |
    // |_________________|     |    |_______________________|       |___________________|
    //                         |
    //                    Defined by
    //              ModeCI.TextureAttributes
    //
    std::unique_ptr<int[]> TextureIds;

    std::unique_ptr<TextureAttribs[]> TextureAttributes;

    Uint32 ActiveTextureAttribs = 0;

    size_t GetActiveTextureAttribPackedIndex(Uint32 Idx) const
    {
        VERIFY_EXPR(IsTextureAttribActive(Idx));
        return PlatformMisc::CountOneBits(ActiveTextureAttribs & ((1u << Idx) - 1u));
    }

    friend MaterialBuilder;

public:
    bool DoubleSided  = false;
    bool HasClearcoat = false;

    // Any user-specific data. One way to set this field is from the
    // MaterialLoadCallback.
    RefCntAutoPtr<IObject> pUserData;

    static constexpr Uint32 MaxTextureAttribs = sizeof(ActiveTextureAttribs) * 8;

public:
    Material() noexcept {}

    explicit Material(PBR_WORKFLOW Workflow) noexcept :
        Attribs{Workflow}
    {}

    // clang-format off
    Material           (Material&&) = default;
    Material& operator=(Material&&) = default;
    // clang-format on

    static constexpr Uint32 InvalidTextureAttribIdx = ~0u;

    Uint32 GetMaxActiveTextureAttribIdx() const
    {
        return ActiveTextureAttribs == 0 ? InvalidTextureAttribIdx : PlatformMisc::GetMSB(ActiveTextureAttribs);
    }

    Uint32 GetNumActiveTextureAttribs() const
    {
        return PlatformMisc::CountOneBits(ActiveTextureAttribs);
    }

    bool IsTextureAttribActive(Uint32 Idx) const
    {
        VERIFY_EXPR(Idx < MaxTextureAttribs);
        return (ActiveTextureAttribs & (1u << Idx)) != 0;
    }

    int GetTextureId(Uint32 Idx) const
    {
        return IsTextureAttribActive(Idx) ? TextureIds[GetActiveTextureAttribPackedIndex(Idx)] : -1;
    }
    void SetTextureId(Uint32 Idx, int TextureId)
    {
        TextureIds[GetActiveTextureAttribPackedIndex(Idx)] = TextureId;
    }

    /// Returns the complete attributes for an active texture attribute.
    TextureAttribs& GetTextureAttrib(Uint32 Idx)
    {
        return TextureAttributes[GetActiveTextureAttribPackedIndex(Idx)];
    }

    /// Returns the complete texture attributes, or default attributes if Idx is inactive.
    const TextureAttribs& GetTextureAttrib(Uint32 Idx) const
    {
        static constexpr TextureAttribs DefaultAttribs{};
        return IsTextureAttribActive(Idx) ? TextureAttributes[GetActiveTextureAttribPackedIndex(Idx)] : DefaultAttribs;
    }

    /// Sets the complete UV transform: scale, counter-clockwise rotation in radians,
    /// then offset. Idx must identify an active texture attribute.
    void SetTextureUVTransform(Uint32 Idx, const float2& Scale, float Rotation, const float2& Offset)
    {
        TextureAttributes[GetActiveTextureAttribPackedIndex(Idx)].SetUVTransform(Scale, Rotation, Offset);
    }

    /// Calls Handler(attribute index, TextureAttribs&, texture ID) for each active
    /// texture attribute in index order. Returning false stops the iteration.
    template <typename HandlerType>
    void ProcessActiveTextureAttibs(HandlerType&& Handler) const
    {
        Uint32 ActiveAttribs = ActiveTextureAttribs;
        while (ActiveAttribs != 0)
        {
            const Uint32 Idx         = PlatformMisc::GetLSB(ActiveAttribs);
            const size_t PackedIndex = GetActiveTextureAttribPackedIndex(Idx);
            if (!Handler(Idx, TextureAttributes[PackedIndex], TextureIds[PackedIndex]))
                break;
            ActiveAttribs &= ~(1u << Idx);
        }
    }
};

/// Converts a tinygltf material to GLTF::Material.
Material LoadMaterial(const tinygltf::Model&     GltfModel,
                      const tinygltf::Material&  GltfMaterial,
                      const MaterialLoadContext& LoadCtx = {});

/// Loads a material by index from a GLTF document.
Material LoadMaterial(const Document&            GltfDoc,
                      Uint32                     MaterialIndex,
                      const MaterialLoadContext& LoadCtx = {});


/// Describes one vertex attribute in a morph target.
struct MorphTargetAttribute
{
    /// Attribute semantic (`"POSITION"`, `"NORMAL"`, `"TANGENT"`, etc.).
    std::string Semantic;

    /// Index of the first component in MorphTarget::Values.
    Uint32 FirstValue = 0;

    /// Number of components in each vertex value.
    Uint32 NumComponents = 0;
};

/// Stores the vertex attribute deltas for one morph target.
struct MorphTarget
{
    /// Attribute descriptions. Attribute values are tightly packed in Values.
    std::vector<MorphTargetAttribute> Attributes;

    /// Canonical floating-point attribute values.
    std::vector<float> Values;

    const MorphTargetAttribute* FindAttribute(const char* Semantic) const
    {
        if (Semantic == nullptr)
            return nullptr;

        for (const MorphTargetAttribute& Attribute : Attributes)
        {
            if (Attribute.Semantic == Semantic)
                return &Attribute;
        }
        return nullptr;
    }

    const float* GetAttributeData(const MorphTargetAttribute& Attribute) const
    {
        VERIFY_EXPR(Attribute.FirstValue <= Values.size());
        return Values.data() + Attribute.FirstValue;
    }
};


struct Primitive
{
    const Uint32 FirstIndex;
    const Uint32 IndexCount;
    const Uint32 FirstVertex;
    const Uint32 VertexCount;
    const Uint32 MaterialId;

    const BoundBox BB;

    /// Morph-target vertex attribute deltas, in source target order.
    std::vector<MorphTarget> MorphTargets;

    Primitive(Uint32        _FirstIndex,
              Uint32        _IndexCount,
              Uint32        _FirstVertex,
              Uint32        _VertexCount,
              Uint32        _MaterialId,
              const float3& _BBMin,
              const float3& _BBMax) :
        FirstIndex{_FirstIndex},
        IndexCount{_IndexCount},
        FirstVertex{_FirstVertex},
        VertexCount{_VertexCount},
        MaterialId{_MaterialId},
        BB{_BBMin, _BBMax}
    {
    }

    Primitive(Primitive&&) = default;

    bool HasIndices() const
    {
        return IndexCount > 0;
    }
};

struct Mesh
{
    std::string            Name;
    std::vector<Primitive> Primitives;
    BoundBox               BB;

    /// Default morph-target weights. An empty array represents all-zero weights.
    std::vector<float> Weights;

    /// Morph-target names from the common `extras.targetNames` convention.
    std::vector<std::string> MorphTargetNames;

    // Any user-specific data. One way to set this field is from the
    // MeshLoadCallback.
    RefCntAutoPtr<IObject> pUserData;

    // There may be no primitives in the mesh, in which
    // case the bounding box will be invalid.
    bool IsValidBB() const
    {
        return !Primitives.empty();
    }

    size_t GetMorphTargetCount() const
    {
        return !Primitives.empty() ? Primitives.front().MorphTargets.size() : 0;
    }

    void UpdateBoundingBox()
    {
        if (!Primitives.empty())
        {
            BB = Primitives[0].BB;
            for (size_t prim = 1; prim < Primitives.size(); ++prim)
            {
                const BoundBox& PrimBB{Primitives[prim].BB};
                BB.Min = (std::min)(BB.Min, PrimBB.Min);
                BB.Max = (std::max)(BB.Max, PrimBB.Max);
            }
        }
    }
};

struct Node;
struct Skin
{
    std::string              Name;
    const Node*              pSkeletonRoot = nullptr;
    std::vector<float4x4>    InverseBindMatrices;
    std::vector<const Node*> Joints;
};

struct Camera
{
    std::string Name;

    enum class Projection
    {
        Unknown,
        Perspective,
        Orthographic
    } Type = Projection::Unknown;

    struct PerspectiveAttribs
    {
        float AspectRatio;
        float YFov;
        float ZNear;
        float ZFar;
    };
    struct OrthographicAttribs
    {
        float XMag;
        float YMag;
        float ZNear;
        float ZFar;
    };
    union
    {
        PerspectiveAttribs  Perspective = {};
        OrthographicAttribs Orthographic;
    };
};

struct Light
{
    std::string Name;

    enum class TYPE
    {
        UNKNOWN,
        DIRECTIONAL,
        POINT,
        SPOT,
    } Type = TYPE::UNKNOWN;

    float3 Color = float3{1, 1, 1};

    float Intensity = 1;

    // Point and spot lights only.
    //
    // Recommended implementation is as follows:
    //   Attenuation = clamp(1.0 - (Distance / Range)^4, 0, 1) / Distance^2
    float Range = 0;

    // Spot light only
    float InnerConeAngle = 0;
    float OuterConeAngle = 0;
};

struct Node
{
    // Index in Model.LinearNodes array.
    const int Index;

    // Index in ModelTransforms.Skins array.
    int SkinTransformsIndex = -1;

    std::string Name;

    const Node* Parent = nullptr;

    std::vector<const Node*> Children;

    const Mesh*   pMesh   = nullptr;
    const Camera* pCamera = nullptr;
    const Skin*   pSkin   = nullptr;
    const Light*  pLight  = nullptr;

    float3      Translation;
    QuaternionF Rotation;
    float3      Scale  = float3{1, 1, 1};
    float4x4    Matrix = float4x4::Identity();

    /// Node-local visibility from KHR_node_visibility. Effective visibility
    /// also depends on the visibility of every ancestor.
    bool Visible = true;

    /// Node-specific morph-target weights. When empty, Mesh::Weights are used.
    std::vector<float> Weights;

    explicit Node(int _Index) :
        Index{_Index}
    {}

    inline float4x4 ComputeLocalTransform() const;
};

struct Scene
{
    std::string        Name;
    std::vector<Node*> RootNodes;
    // Linear list of all nodes in the scene.
    std::vector<Node*> LinearNodes;
};

struct AnimationChannel
{
    enum class PATH_TYPE
    {
        UNKNOWN,
        TRANSLATION,
        ROTATION,
        SCALE,
        WEIGHTS,
        POINTER
    };

    enum class OBJECT_TYPE
    {
        UNKNOWN,
        NODE,
        MESH,
        MATERIAL,
        CAMERA,
        LIGHT
    };

    /// Identifies the core node path or KHR_animation_pointer target used by
    /// this channel.
    const PATH_TYPE PathType;

    /// Type of the loaded-model object referenced by pObject. Core animation
    /// paths always target a NODE.
    const OBJECT_TYPE ObjectType;

    /// Target object owned by the loaded GLTF::Model. Its concrete type is
    /// identified by ObjectType. For example, NODE identifies a GLTF::Node.
    const void* const pObject;

    /// JSON pointer relative to pObject. For example, a source pointer to
    /// "/nodes/3/extensions/KHR_node_visibility/visible" is stored as
    /// "/extensions/KHR_node_visibility/visible" after node 3 is resolved.
    /// This member is empty for core node-path channels.
    const std::string PropertyPath;

    /// Index of the animation sampler used by this channel.
    const Uint32 SamplerIndex;

    AnimationChannel(PATH_TYPE   _PathType,
                     const Node* _pNode,
                     Uint32      _SamplerIndex) :
        PathType{_PathType},
        ObjectType{OBJECT_TYPE::NODE},
        pObject{_pNode},
        SamplerIndex{_SamplerIndex}
    {}

    AnimationChannel(OBJECT_TYPE _ObjectType,
                     const void* _pObject,
                     std::string _PropertyPath,
                     Uint32      _SamplerIndex) :
        PathType{PATH_TYPE::POINTER},
        ObjectType{_ObjectType},
        pObject{_pObject},
        PropertyPath{std::move(_PropertyPath)},
        SamplerIndex{_SamplerIndex}
    {}

    /// Returns the target as a node, or null when the channel targets another
    /// model object type.
    const Node* GetNode() const noexcept
    {
        return ObjectType == OBJECT_TYPE::NODE ? static_cast<const Node*>(pObject) : nullptr;
    }
};


struct AnimationSampler
{
    enum class INTERPOLATION_TYPE
    {
        LINEAR,
        STEP,
        CUBICSPLINE
    };
    const INTERPOLATION_TYPE Interpolation;

    std::vector<float> Inputs;

    /// Output accessor data stored as tightly packed elements in the source
    /// component type. Use OutputValueType and OutputIsNormalized to interpret
    /// the bytes.
    std::vector<Uint8> OutputData;

    /// Component type of the output accessor data. For example, VT_FLOAT32 for
    /// node translation or VT_UINT8 for a Boolean animation-pointer target.
    VALUE_TYPE OutputValueType = VT_UNDEFINED;

    /// The number of scalar components in one output accessor element.
    Uint32 OutputComponentCount = 0;

    /// Indicates that integer output components use normalized conversion when
    /// consumed by a floating-point animation target.
    bool OutputIsNormalized = false;

    /// Returns the size, in bytes, of one tightly packed output element.
    size_t GetOutputElementSize() const noexcept;

    /// Returns the number of output accessor elements.
    size_t GetOutputElementCount() const noexcept;

    /// Converts all output elements to the requested component type. Identical
    /// source and destination representations are copied in one operation;
    /// other conversions are dispatched as one contiguous batch.
    bool ConvertOutputData(VALUE_TYPE DestinationValueType,
                           void*      pData,
                           size_t     DataSize) const;

    // Returns the index of the key frame for the given animation time.
    inline size_t FindKeyFrame(float Time) const;

    explicit AnimationSampler(INTERPOLATION_TYPE _Interpolation) :
        Interpolation{_Interpolation}
    {}
};

struct Animation
{
    std::string                   Name;
    std::vector<AnimationSampler> Samplers;
    std::vector<AnimationChannel> Channels;

    float Start = +(std::numeric_limits<float>::max)();
    float End   = -(std::numeric_limits<float>::max)();
};



/// Vertex attribute description.
struct VertexAttributeDesc
{
    /// Attribute name (`"POSITION"`, `"NORMAL"`, `"TEXCOORD_0"`, `"TEXCOORD_1"`, `"JOINTS_0"`, `"WEIGHTS_0"`, etc.).
    const char* Name = nullptr;

    /// Index of the vertex buffer that stores this attribute.
    Uint8 BufferId = 0;

    /// The type of the attribute's components.
    VALUE_TYPE ValueType = VT_UNDEFINED;

    /// The number of components in the attribute.
    Uint8 NumComponents = 0;

    /// Use normalized 8- or 16-bit integers for both conversion and vertex fetch.
    /// Ignored for floating-point and 32-bit integer components.
    bool IsNormalized = false;

    /// Relative offset, in bytes, from the start of the vertex data to the start of the attribute.
    /// If this value is set to `0xFFFFFFFF` (the default value), the offset will
    /// be computed automatically by placing the attribute right after the previous one.
    Uint32 RelativeOffset = ~0U;

    /// Default attribute value.

    /// This value supplies missing attributes and trailing components omitted by the source.
    /// The value must already be encoded in the destination format (e.g. 255 represents 1.0 in UNORM8).
    /// If this value is null, missing components are initialized to zero.
    const void* pDefaultValue = nullptr;

    constexpr VertexAttributeDesc() noexcept {}

    constexpr VertexAttributeDesc(const char* _Name,
                                  Uint8       _BufferId,
                                  VALUE_TYPE  _ValueType,
                                  Uint8       _NumComponents,
                                  Uint32      _RelativeOffset = VertexAttributeDesc{}.RelativeOffset,
                                  const void* _pDefaultValue  = VertexAttributeDesc{}.pDefaultValue,
                                  bool        _IsNormalized   = VertexAttributeDesc{}.IsNormalized) noexcept :
        Name{_Name},
        BufferId{_BufferId},
        ValueType{_ValueType},
        NumComponents{_NumComponents},
        IsNormalized{_IsNormalized},
        RelativeOffset{_RelativeOffset},
        pDefaultValue{_pDefaultValue}
    {}

    constexpr VertexAttributeDesc(const char* _Name,
                                  Uint8       _BufferId,
                                  VALUE_TYPE  _ValueType,
                                  Uint8       _NumComponents,
                                  const void* _pDefaultValue,
                                  bool        _IsNormalized = VertexAttributeDesc{}.IsNormalized) noexcept :
        VertexAttributeDesc{
            _Name,
            _BufferId,
            _ValueType,
            _NumComponents,
            VertexAttributeDesc{}.RelativeOffset,
            _pDefaultValue,
            _IsNormalized,
        }
    {}

    struct DefaultComponents
    {
        const Uint8* pData      = nullptr;
        Uint32       ByteOffset = 0;
        Uint32       Count      = 0;

        explicit operator bool() const noexcept
        {
            return Count != 0;
        }
    };

    /// Returns the part of the destination default that the source does not provide.
    DefaultComponents GetDefaultComponents(Uint32 NumSrcComponents) const noexcept
    {
        if (pDefaultValue == nullptr || NumSrcComponents >= NumComponents)
            return {};

        const Uint32 ByteOffset = NumSrcComponents * GetValueSize(ValueType);
        return {static_cast<const Uint8*>(pDefaultValue) + ByteOffset, ByteOffset, NumComponents - NumSrcComponents};
    }
};

static constexpr char PositionAttributeName[]    = "POSITION";
static constexpr char VertexColorAttributeName[] = "COLOR_0";
static constexpr char NormalAttributeName[]      = "NORMAL";
static constexpr char Texcoord0AttributeName[]   = "TEXCOORD_0";
static constexpr char Texcoord1AttributeName[]   = "TEXCOORD_1";
static constexpr char JointsAttributeName[]      = "JOINTS_0";
static constexpr char WeightsAttributeName[]     = "WEIGHTS_0";
static constexpr char TangentAttributeName[]     = "TANGENT";

static constexpr float4 DefaultVertexColor{1, 1, 1, 1};
// Three-component tangents use a right-handed frame (w = +1).
static constexpr float4 DefaultVertexTangent{1, 0, 0, 1};

/// Default vertex attributes.
// clang-format off
static constexpr std::array<VertexAttributeDesc, 8> DefaultVertexAttributes =
    {
        VertexAttributeDesc{PositionAttributeName,  0, VT_FLOAT32, 3},
        VertexAttributeDesc{NormalAttributeName,    0, VT_FLOAT32, 3},
        VertexAttributeDesc{Texcoord0AttributeName, 0, VT_FLOAT32, 2},
        VertexAttributeDesc{Texcoord1AttributeName, 2, VT_FLOAT32, 2}, // Texcoord1 is rarely used, so store it in buffer 2

        VertexAttributeDesc{JointsAttributeName,  1, VT_FLOAT32, 4},
        VertexAttributeDesc{WeightsAttributeName, 1, VT_FLOAT32, 4},

        VertexAttributeDesc{VertexColorAttributeName, 3, VT_FLOAT32, 4, &DefaultVertexColor},
        VertexAttributeDesc{TangentAttributeName,     4, VT_FLOAT32, 4, &DefaultVertexTangent}
    };
// clang-format on

InputLayoutDescX VertexAttributesToInputLayout(const VertexAttributeDesc* pAttributes, size_t NumAttributes);


/// Model create information
struct ModelCreateInfo
{
    /// File name.
    const char* FileName = nullptr;

    /// Optional texture cache to use when loading the model.
    /// The loader will try to find all the textures in the cache
    /// and add all new textures to the cache.
    TextureCacheType* pTextureCache = nullptr;

    /// Optional resource manager to use when allocating resources for the model.
    ResourceManager* pResourceManager = nullptr;

    /// Optional GPU upload manager to facilitate asynchronous data upload.
    IGPUUploadManager* pUploadMgr = nullptr;

    using NodeLoadCallbackType = std::function<void(const void* pSrcModel, int SrcNodeIndex, const void* pSrcNode, Node& DstNode)>;

    /// Node loading callback function.

    /// User-provided node loading callback function that will be called for
    /// every node being loaded.
    ///
    /// \param [in]  pSrcModel    - a pointer to the source GLTF model.
    /// \param [in]  SrcNodeIndex - an index of the node in the source GLTF model.
    /// \param [in]  pSrcNode     - a pointer to the source node.
    /// \param [out] DstNode      - reference to the destination node.
    ///
    /// The application should cast `pSrcNode` to the appropriate type
    /// depending on the loader it is using (e.g. `tinygltf::Node*`).
    NodeLoadCallbackType NodeLoadCallback = nullptr;

    using MeshLoadCallbackType = std::function<void(const void* pSrcModel, const void* pSrcMesh, Mesh& DstMesh)>;

    /// Mesh loading callback function.

    /// User-provided mesh loading callback function that will be called for
    /// every mesh being loaded.
    ///
    /// \param [in]  pSrcModel - a pointer to the source GLTF model.
    /// \param [in]  pSrcMesh  - a pointer to the source mesh.
    /// \param [out] DstMesh   - reference to the destination mesh.
    ///
    /// The application should cast `pSrcMesh` to the appropriate type
    /// depending on the loader it is using (e.g. `tinygltf::Mesh*`).
    MeshLoadCallbackType MeshLoadCallback = nullptr;

    using PrimitiveLoadCallbackType = std::function<void(const void* pSrcModel, const void* pSrcPrim, Primitive& DstPrim)>;

    /// Primitive loading callback function.

    /// User-provided primitive loading callback function that will be called for
    /// every primitive being loaded.
    ///
    /// \param [in]  pSrcModel - a pointer to the source model.
    /// \param [in]  pSrcPrim  - a pointer to the source primitive.
    /// \param [out] DstPrim   - reference to the destination primitive.
    ///
    /// The application should cast `pSrcPrim` to the appropriate type
    /// depending on the loader it is using (e.g. `tinygltf::Primitive*`).
    PrimitiveLoadCallbackType PrimitiveLoadCallback = nullptr;

    using MaterialLoadCallbackType = std::function<void(const void* pSrcModel, const void* pSrcMat, Material& DstMat)>;

    /// Material loading callback function.

    /// User-provided material loading callback function that will be called for
    /// every material being loaded.
    ///
    /// \param [in]  pSrcModel - a pointer to the source model.
    /// \param [in]  pSrcMat   - a pointer to the source material.
    /// \param [out] DstMat    - reference to the destination material.
    ///
    /// The application should cast `pSrcMat` to the appropriate type
    /// depending on the loader it is using (e.g. `tinygltf::Material*`).
    MaterialLoadCallbackType MaterialLoadCallback = nullptr;

    using FileExistsCallbackType = DocumentLoadInfo::FileExistsCallbackType;
    /// Optional callback function that will be called by the loader to check if the file exists.
    FileExistsCallbackType FileExistsCallback = nullptr;

    using ReadWholeFileCallbackType = DocumentLoadInfo::ReadWholeFileCallbackType;
    /// Optional callback function that will be called by the loader to read the whole file.
    ReadWholeFileCallbackType ReadWholeFileCallback = nullptr;

    /// Index data type.
    VALUE_TYPE IndexType = VT_UINT32;

    /// Index buffer bind flags
    BIND_FLAGS IndBufferBindFlags = BIND_INDEX_BUFFER;

    static constexpr Uint32 MaxBuffers = 8;

    /// Vertex buffer bind flags for each buffer slot.
    BIND_FLAGS VertBufferBindFlags[MaxBuffers] = {};

    /// A pointer to the array of NumVertexAttributes vertex attributes defining
    /// the vertex layout.
    ///
    /// If null is provided, default vertex attributes will be used (see DefaultVertexAttributes).
    const VertexAttributeDesc* VertexAttributes = nullptr;

    /// The number of elements in the VertexAttributes array.
    Uint32 NumVertexAttributes = 0;

    /// A pointer to the array of NumTextureAttributes texture attributes.
    ///
    /// If null is provided, default vertex attributes will be used (see DefaultTextureAttributes).
    const TextureAttributeDesc* TextureAttributes = nullptr;

    /// The number of elements in the TextureAttributes array.
    Uint32 NumTextureAttributes = 0;

    /// Index of the scene to load. If -1, default scene will be loaded.
    Int32 SceneId = -1;

    /// Whether to compute primitive bounding boxes from vertex positions.

    /// By default, primitive bounding boxes are defined by the
    /// min/max values of the primitive's position accessor in the
    /// source GLTF model. If this flag is set to true, the bounding
    /// boxes will be computed from vertex positions instead.
    /// This may be useful if the source model does not define
    /// bounding boxes for its primitives or if the bounding boxes
    /// are imprecise.
    bool ComputeBoundingBoxes = false;

    /// Whether to create stub vertex buffers even if the model
    /// does provide any attribute to store in the buffer.
    ///
    /// By default, if the model does not provide any attribute
    /// to store in the vertex buffer, the buffer will not be
    /// created. However, an application may still request the
    /// buffer to be created by setting this flag to true.
    /// This may be useful if the application uses the same vertex
    /// layout for all models and wants to avoid checking if the
    /// buffer is null.
    ///
    /// The buffer will be zero-initialized.
    bool CreateStubVertexBuffers = false;

    ModelCreateInfo() = default;

    explicit ModelCreateInfo(const char*                _FileName,
                             TextureCacheType*          _pTextureCache         = nullptr,
                             ResourceManager*           _pResourceManager      = nullptr,
                             IGPUUploadManager*         _pUploadMgr            = nullptr,
                             MeshLoadCallbackType       _MeshLoadCallback      = nullptr,
                             MaterialLoadCallbackType   _MaterialLoadCallback  = nullptr,
                             FileExistsCallbackType     _FileExistsCallback    = nullptr,
                             ReadWholeFileCallbackType  _ReadWholeFileCallback = nullptr,
                             const VertexAttributeDesc* _VertexAttributes      = nullptr,
                             Uint32                     _NumVertexAttributes   = 0) :
        // clang-format off
            FileName             {_FileName},
            pTextureCache        {_pTextureCache},
            pResourceManager     {_pResourceManager},
            pUploadMgr           {_pUploadMgr},
            MeshLoadCallback     {_MeshLoadCallback},
            MaterialLoadCallback {_MaterialLoadCallback},
            FileExistsCallback   {_FileExistsCallback},
            ReadWholeFileCallback{_ReadWholeFileCallback},
            VertexAttributes     {_VertexAttributes},
            NumVertexAttributes  {_NumVertexAttributes}
    // clang-format on
    {
    }
};

struct ModelTransforms
{
    // Transform matrices for each node in the model.
    std::vector<float4x4> NodeLocalMatrices;
    std::vector<float4x4> NodeGlobalMatrices;

    struct SkinTransforms
    {
        std::vector<float4x4> JointMatrices;
    };
    std::vector<SkinTransforms> Skins;

    // Animation transforms for each node in the model.
    // This is an intermediate data to compute transform matrices.
    struct AnimationTransforms
    {
        float3      Translation;
        float3      Scale{1, 1, 1};
        QuaternionF Rotation;
    };
    std::vector<AnimationTransforms> NodeAnimations;
};

/// GLTF model.
struct Model
{
    std::vector<Scene>       Scenes;
    std::vector<Node>        Nodes;
    std::vector<Mesh>        Meshes;
    std::vector<Camera>      Cameras;
    std::vector<Light>       Lights;
    std::vector<Skin>        Skins;
    std::vector<Material>    Materials;
    std::vector<Animation>   Animations;
    std::vector<std::string> Extensions;

    std::vector<RefCntAutoPtr<ISampler>> TextureSamplers;

    // The number of nodes that have skin.
    int SkinTransformsCount = 0;
    int DefaultSceneId      = 0;

    Model(const ModelCreateInfo& CI);

    Model(IRenderDevice*         pDevice,
          IDeviceContext*        pContext,
          const ModelCreateInfo& CI);

    Model() noexcept;

    ~Model();

    /// Prepares the model's GPU resources:
    /// * Uploads pending vertex and index data to the GPU buffers
    /// * Uploads textures to the GPU
    /// * If the model does not use the resource cache, transitions resources to required states
    /// * Returns true if all resources are ready to be used for rendering, false if some resources
    ///   are still being prepared asynchronously.
    bool PrepareGPUResources(IRenderDevice* pDevice, IDeviceContext* pCtx);

    bool IsGPUDataInitialized() const
    {
        return GPUDataInitialized.load();
    }

    IBuffer* GetVertexBuffer(Uint32 Index, IRenderDevice* pDevice = nullptr, IDeviceContext* pCtx = nullptr) const
    {
        VERIFY_EXPR(Index < GetVertexBufferCount());
        if (VertexData.pAllocation != nullptr)
        {
            return pDevice != nullptr || pCtx != nullptr ?
                VertexData.pAllocation->Update(Index, pDevice, pCtx) :
                VertexData.pAllocation->GetBuffer(Index);
        }
        else if (Index < VertexData.Buffers.size())
        {
            return VertexData.Buffers[Index];
        }
        else
        {
            return nullptr;
        }
    }

    IBuffer* GetIndexBuffer(IRenderDevice* pDevice = nullptr, IDeviceContext* pCtx = nullptr) const
    {
        if (IndexData.pAllocation != nullptr)
        {
            return pDevice != nullptr || pCtx != nullptr ?
                IndexData.pAllocation->Update(pDevice, pCtx) :
                IndexData.pAllocation->GetBuffer();
        }
        else
        {
            return IndexData.pBuffer;
        }
    }

    ITexture* GetTexture(Uint32 Index, IRenderDevice* pDevice = nullptr, IDeviceContext* pCtx = nullptr) const
    {
        const TextureInfo& TexInfo = Textures[Index];

        if (TexInfo.pTexture)
            return TexInfo.pTexture;

        if (TexInfo.pAtlasSuballocation)
        {
            if (IDynamicTextureAtlas* pAtlas = TexInfo.pAtlasSuballocation->GetAtlas())
            {
                return pDevice != nullptr || pCtx != nullptr ?
                    pAtlas->Update(pDevice, pCtx) :
                    pAtlas->GetTexture();
            }
            else
            {
                UNEXPECTED("Texture altas can't be null");
            }
        }

        return nullptr;
    }

    TextureDesc GetTextureDesc(Uint32 Index) const
    {
        if (Index < Textures.size())
        {
            const TextureInfo& TexInfo = Textures[Index];
            if (TexInfo.pTexture)
            {
                return TexInfo.pTexture->GetDesc();
            }
            else if (IDynamicTextureAtlas* pAtlas = (TexInfo.pAtlasSuballocation ? TexInfo.pAtlasSuballocation->GetAtlas() : nullptr))
            {
                return pAtlas->GetAtlasDesc();
            }
        }

        return {};
    }

    Uint32 GetFirstIndexLocation() const
    {
        VERIFY(IndexData.IndexSize != 0, "Index size is not initialized");
        if (IndexData.pAllocation)
        {
            const Uint32 Offset = IndexData.pAllocation->GetOffset();
            VERIFY((Offset % IndexData.IndexSize) == 0, "Index data allocation offset is not a multiple of index size (", IndexData.IndexSize, ")");
            return Offset / IndexData.IndexSize;
        }

        return 0;
    }

    Uint32 GetBaseVertex() const
    {
        return VertexData.pAllocation ?
            VertexData.pAllocation->GetStartVertex() :
            0;
    }

    /// Returns an index of the vertex pool in the resource manager.

    /// This index should be passed to the GetVertexPool method of the resource manager.
    Uint32 GetVertexPoolIndex() const
    {
        return VertexData.PoolId;
    }

    IVertexPool* GetVertexPool() const
    {
        return VertexData.pAllocation != nullptr ?
            VertexData.pAllocation->GetPool() :
            nullptr;
    }

    /// Returns an index of the index buffer allocator in the resource manager.

    /// This index should be passed to the GetIndexBuffer method of the resource manager.
    Uint32 GetIndexAllocatorIndex() const
    {
        return IndexData.AllocatorId;
    }

    struct ImageData
    {
        int Width         = 0;
        int Height        = 0;
        int NumComponents = 0;
        int ComponentSize = 0;

        TEXTURE_FORMAT    TexFormat = TEX_FORMAT_UNKNOWN;
        IMAGE_FILE_FORMAT FileFormat{};

        // Pixels are tightly packed.
        const void* pData    = nullptr;
        size_t      DataSize = 0;
    };
    Uint32 AddTexture(IRenderDevice*     pDevice,
                      TextureCacheType*  pTextureCache,
                      ResourceManager*   pResourceMgr,
                      IGPUUploadManager* pUploadMgr,
                      const ImageData&   Image,
                      int                GltfSamplerId,
                      const std::string& CacheId);

    Uint32 GetNumVertexAttributes() const { return NumVertexAttributes; }
    Uint32 GetNumTextureAttributes() const { return NumTextureAttributes; }

    const VertexAttributeDesc& GetVertexAttribute(size_t Idx) const
    {
        VERIFY_EXPR(Idx < GetNumVertexAttributes());
        return VertexAttributes[Idx];
    }

    const TextureAttributeDesc& GetTextureAttribute(size_t Idx) const
    {
        VERIFY_EXPR(Idx < GetNumTextureAttributes());
        return TextureAttributes[Idx];
    }

    /// Returns the material texture attribute index in Material.ShaderAttribs for
    /// the given texture attribute name, or -1 if the attribute is not defined.
    /// For example, for default attributes:
    ///
    ///     "baseColorTexture"         -> 0
    ///     "metallicRoughnessTexture" -> 1
    ///     "normalTexture"            -> 2
    ///
    /// \note This index is NOT the texture index in Textures array. To get this index,
    ///       use Material.TextureIds[TextureAttributeIndex].
    int GetTextureAttributeIndex(const char* Name) const;

    bool CompatibleWithTransforms(const ModelTransforms& Transforms) const;

    void ComputeTransforms(Uint32           SceneIndex,
                           ModelTransforms& Transforms,
                           const float4x4&  RootTransform  = float4x4::Identity(),
                           Int32            AnimationIndex = -1,
                           float            Time           = 0) const;

    BoundBox ComputeBoundingBox(Uint32 SceneIndex, const ModelTransforms& Transforms) const;

    size_t GetTextureCount() const
    {
        return Textures.size();
    }

    size_t GetVertexBufferCount() const
    {
        return VertexData.Strides.size();
    }

    bool IsVertexAttributeEnabled(Uint32 AttribId) const
    {
        return (VertexData.EnabledAttributeFlags & (1u << AttribId)) != 0;
    }

    void InitMaterialTextureAddressingAttribs(Material& Mat, Uint32 TextureIndex);

private:
    friend ModelBuilder;
    friend MeshLoader;

    void LoadFromFile(IRenderDevice*         pDevice,
                      IDeviceContext*        pContext,
                      const ModelCreateInfo& CI);

    void LoadTextures(IRenderDevice*         pDevice,
                      const tinygltf::Model& gltf_model,
                      const std::string&     BaseDir,
                      TextureCacheType*      pTextureCache,
                      ResourceManager*       pResourceMgr,
                      IGPUUploadManager*     pUploadMgr);

    void LoadTextureSamplers(IRenderDevice* pDevice, const tinygltf::Model& gltf_model);
    void LoadMaterials(const tinygltf::Model& gltf_model, const ModelCreateInfo::MaterialLoadCallbackType& MaterialLoadCallback);
    void UpdateAnimation(Uint32 SceneIndex, Uint32 AnimationIndex, float time, ModelTransforms& Transforms) const;

    // Returns the alpha cutoff value for the given texture.
    // TextureIdx is the texture index in the GLTF file and also the Textures array.
    float GetTextureAlphaCutoffValue(int TextureIdx) const;

    bool PrepareTextureGPUData(IRenderDevice* pDevice, IDeviceContext* pCtx, std::vector<StateTransitionDesc>& Barriers);
    bool PrepareIndexGPUData(IRenderDevice* pDevice, IDeviceContext* pCtx, std::vector<StateTransitionDesc>& Barriers);
    bool PrepareVertexGPUData(IRenderDevice* pDevice, IDeviceContext* pCtx, std::vector<StateTransitionDesc>& Barriers);

private:
    std::atomic_bool GPUDataInitialized{false};

    std::unique_ptr<void, STDDeleter<void, IMemoryAllocator>> pAttributesData;

    const VertexAttributeDesc*  VertexAttributes  = nullptr;
    const TextureAttributeDesc* TextureAttributes = nullptr;

    Uint32 NumVertexAttributes  = 0;
    Uint32 NumTextureAttributes = 0;

    struct VertexDataInfo
    {
        std::vector<Uint32>                  Strides;
        std::vector<RefCntAutoPtr<IBuffer>>  Buffers;
        RefCntAutoPtr<IVertexPoolAllocation> pAllocation;
        Uint32                               PoolId                = 0; // Vertex pool index
        Uint32                               EnabledAttributeFlags = 0;
    };
    VertexDataInfo VertexData;

    struct IndexDataInfo
    {
        RefCntAutoPtr<IBuffer>              pBuffer;
        RefCntAutoPtr<IBufferSuballocation> pAllocation;

        Uint32 AllocatorId = 0; // Index buffer allocator index
        Uint32 IndexSize   = 0;
    };
    IndexDataInfo IndexData;

    struct TextureInfo
    {
        RefCntAutoPtr<ITexture>                   pTexture;
        RefCntAutoPtr<ITextureAtlasSuballocation> pAtlasSuballocation;

        explicit operator bool() const
        {
            return pTexture || pAtlasSuballocation;
        }
    };
    std::vector<TextureInfo> Textures;
};

template <typename T>
inline Matrix4x4<T> ComputeNodeLocalMatrix(const Vector3<T>&    Scale,
                                           const Quaternion<T>& Rotation,
                                           const Vector3<T>&    Translation,
                                           const Matrix4x4<T>&  Matrix)
{
    // Translation, rotation, and scale properties and local space transformation are
    // mutually exclusive as per GLTF spec.

    // LocalMatrix = S * R * T * M
    Matrix4x4<T> LocalMatrix = Matrix;

    if (Translation != Vector3<T>{})
        LocalMatrix = Matrix4x4<T>::Translation(Translation) * LocalMatrix;

    if (Rotation != Quaternion<T>{})
        LocalMatrix = Rotation.ToMatrix() * LocalMatrix;

    if (Scale != Vector3<T>{1, 1, 1})
        LocalMatrix = Matrix4x4<T>::Scale(Scale) * LocalMatrix;

    return LocalMatrix;
}

inline float4x4 Node::ComputeLocalTransform() const
{
    return ComputeNodeLocalMatrix(Scale, Rotation, Translation, Matrix);
}

inline size_t AnimationSampler::FindKeyFrame(float Time) const
{
    if (Inputs.size() <= 2)
        return 0;

    const auto input_it = std::lower_bound(Inputs.begin(), Inputs.end(), Time);

    size_t Idx = 0;
    if (input_it == Inputs.begin())
    {
        VERIFY_EXPR(Time <= Inputs.front());
        Idx = 0;
    }
    else if (input_it == Inputs.end())
    {
        VERIFY_EXPR(Time >= Inputs.back());
        Idx = Inputs.size() - 1;
    }
    else
    {
        Idx = static_cast<size_t>(std::distance(Inputs.begin(), input_it));
        VERIFY_EXPR(Idx > 0 && Idx < Inputs.size());
        --Idx;
        VERIFY_EXPR(Time >= Inputs[Idx] && Time <= Inputs[Idx + 1]);
    }

    return Idx;
}

} // namespace GLTF

} // namespace Diligent
