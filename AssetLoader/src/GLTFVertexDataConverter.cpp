/*
 *  Copyright 2026 Diligent Graphics LLC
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

#include "GLTFVertexDataConverter.hpp"
#include "GLTFOctahedralNormalPacking.hpp"
#include "GLTFVertexDataPacking.hpp"

#include "BasicMath.hpp"
#include "DebugUtilities.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

namespace Diligent
{

namespace GLTF
{

namespace
{

template <typename DstType, bool SrcNormalized, bool DstNormalized, typename SrcType>
inline DstType ConvertElement(SrcType Src)
{
    if constexpr (SrcNormalized && DstNormalized)
    {
        // Rescale directly to avoid rounding twice. Identical formats use memcpy,
        // so at most one of the two maxima can be 65535 and the product fits in Int32.
        constexpr Int32 SrcMax = std::numeric_limits<SrcType>::max();
        constexpr Int32 DstMax = std::numeric_limits<DstType>::max();
        const Int32     Value  = std::max(static_cast<Int32>(Src), std::is_signed_v<DstType> ? -SrcMax : 0);
        const Int32     Bias   = Value < 0 ? -(SrcMax / 2) : SrcMax / 2;
        return static_cast<DstType>((Value * DstMax + Bias) / SrcMax);
    }
    else if constexpr (DstNormalized)
    {
        constexpr float Max   = static_cast<float>(std::numeric_limits<DstType>::max());
        constexpr float Min   = std::is_signed_v<DstType> ? -Max : 0.f;
        const float     Value = static_cast<float>(Src);
        const float     Bias  = std::is_signed_v<DstType> && Value < 0.f ? -0.5f : 0.5f;

        // Store the result by value so MSVC emits min/max instructions without spilling operands to the stack.
        const float Capped = std::min(Value * Max + Bias, Max);
        return static_cast<DstType>(std::max(Min, Capped));
    }
    else if constexpr (SrcNormalized)
    {
        constexpr float Max = static_cast<float>(std::numeric_limits<SrcType>::max());
        return std::max(static_cast<float>(Src), -Max) / Max;
    }
    else
    {
        return static_cast<DstType>(Src);
    }
}

template <typename SrcType, typename DstType, bool SrcNormalized = false, bool DstNormalized = false>
bool WriteAttributeData(const VertexDataConverter::WriteAttribs& Attribs)
{
    const Uint32 NumComponentsToCopy = std::min(Attribs.NumSrcComponents, Attribs.NumDstComponents);
    if (Attribs.NumElements == 0)
        return true;

    if (Attribs.pSrc == nullptr ||
        Attribs.pDst == nullptr ||
        NumComponentsToCopy == 0 ||
        Attribs.SrcElementStride < sizeof(SrcType) * NumComponentsToCopy ||
        Attribs.DstElementStride < sizeof(DstType) * Attribs.NumDstComponents)
    {
        return false;
    }

    const Uint8* pSrcBytes = static_cast<const Uint8*>(Attribs.pSrc);
    Uint8*       pDstBytes = static_cast<Uint8*>(Attribs.pDst);

    if constexpr (std::is_same_v<SrcType, DstType> && SrcNormalized == DstNormalized)
    {
        const size_t NumBytesToCopy = sizeof(SrcType) * size_t{NumComponentsToCopy};

        for (Uint32 Elem = 0; Elem < Attribs.NumElements; ++Elem)
        {
            const Uint8* pSrcCmpBytes = pSrcBytes + size_t{Attribs.SrcElementStride} * Elem;
            Uint8*       pDstCmpBytes = pDstBytes + size_t{Attribs.DstElementStride} * Elem;
            std::memcpy(pDstCmpBytes, pSrcCmpBytes, NumBytesToCopy);
        }
    }
    else
    {
        Uint32 FirstElem = 0;
        if constexpr (DstNormalized && std::is_same_v<SrcType, float> && (std::is_same_v<DstType, Uint8> || std::is_same_v<DstType, Int16>))
        {
            FirstElem = VertexPacking::WriteNormalized<DstType>(Attribs);
        }
        for (Uint32 Elem = FirstElem; Elem < Attribs.NumElements; ++Elem)
        {
            const Uint8* pSrcCmpBytes = pSrcBytes + size_t{Attribs.SrcElementStride} * Elem;
            Uint8*       pDstCmpBytes = pDstBytes + size_t{Attribs.DstElementStride} * Elem;
            for (Uint32 Cmp = 0; Cmp < NumComponentsToCopy; ++Cmp)
            {
                SrcType SrcValue{};
                std::memcpy(&SrcValue, pSrcCmpBytes + size_t{Cmp} * sizeof(SrcType), sizeof(SrcValue));

                const DstType DstValue = ConvertElement<DstType, SrcNormalized, DstNormalized>(SrcValue);
                std::memcpy(pDstCmpBytes + size_t{Cmp} * sizeof(DstType), &DstValue, sizeof(DstValue));
            }
        }
    }

    return true;
}

__forceinline Vector2<Int16> EncodeOctahedralNormal(const float3& Normal)
{
    constexpr Int16          Max        = VertexPacking::OctahedralMax;
    constexpr Vector2<Int16> ZeroNormal = {-Max, -Max};

    const float X      = std::abs(Normal.x);
    const float Y      = std::abs(Normal.y);
    const float L1Norm = X + Y + std::abs(Normal.z);
    // Reject normals that would produce a nonfinite quantization scale.
    if (L1Norm <= VertexPacking::MinOctahedralL1Norm || !std::isfinite(L1Norm))
        return ZeroNormal;

    // Fold the lower hemisphere before scaling. For z < 0, 1 - |y| / L1 = (|x| - z) / L1.
    const float Fold  = std::max(-Normal.z, 0.f);
    const float Scale = Max / L1Norm;
    const int   U     = static_cast<int>((X + Fold) * Scale + 0.5f);
    const int   V     = static_cast<int>((Y + Fold) * Scale + 0.5f);

    // Restore the signs after rounding, treating both signs of zero as positive.
    const Vector2<Int16> Packed{static_cast<Int16>(Normal.x < 0 ? -U : U),
                                static_cast<Int16>(Normal.y < 0 ? -V : V)};

    // All four corners decode to -Z. Keep one corner exclusively for zero normals.
    return Packed == ZeroNormal ? Vector2<Int16>{Max, Max} : Packed;
}

template <typename SrcType>
void WriteOctahedralNormalData(const VertexDataConverter::WriteAttribs& Attribs)
{
    const Uint8* pSrc      = static_cast<const Uint8*>(Attribs.pSrc);
    Uint8*       pDst      = static_cast<Uint8*>(Attribs.pDst);
    const Uint32 FirstElem = VertexPacking::WriteOctahedralNormals<SrcType>(Attribs);
    for (Uint32 i = FirstElem; i < Attribs.NumElements; ++i)
    {
        SrcType XYZ[3];
        std::memcpy(XYZ, pSrc + size_t{i} * Attribs.SrcElementStride, sizeof(XYZ));
        if constexpr (std::is_integral_v<SrcType>)
        {
            // The SNORM scale cancels in the projection, but both encodings of -1 must agree.
            constexpr SrcType Min = -std::numeric_limits<SrcType>::max();
            for (SrcType& Component : XYZ)
            {
                Component = std::max(Component, Min);
            }
        }

        const Vector2<Int16> Packed = EncodeOctahedralNormal(float3::MakeVector(XYZ));
        std::memcpy(pDst + size_t{i} * Attribs.DstElementStride, &Packed, sizeof(Packed));
    }
}

bool WriteConvertedOctahedralNormals(const VertexDataConverter::WriteAttribs& Attribs)
{
    // Convert in blocks to reuse the SIMD encoder without allocating a full float3 stream.
    // Write leaves missing components untouched, so zero-initialize the scratch space once.
    constexpr Uint32 BlockSize = 64;
    float3           Normals[BlockSize]{};
    for (Uint32 First = 0; First < Attribs.NumElements;)
    {
        const Uint32 Count = std::min(BlockSize, Attribs.NumElements - First);
        const Uint8* pSrc  = static_cast<const Uint8*>(Attribs.pSrc) + size_t{First} * Attribs.SrcElementStride;
        Uint8*       pDst  = static_cast<Uint8*>(Attribs.pDst) + size_t{First} * Attribs.DstElementStride;
        if (!VertexDataConverter::Write({pSrc, Attribs.SrcType, Attribs.NumSrcComponents, Attribs.SrcElementStride,
                                         Normals, VT_FLOAT32, 3, sizeof(float3), Count, Attribs.SrcNormalized}))
            return false;

        WriteOctahedralNormalData<float>({Normals, VT_FLOAT32, 3, sizeof(float3),
                                          pDst, VT_INT16, 2, Attribs.DstElementStride, Count, false, true});
        First += Count;
    }
    return true;
}

constexpr bool SupportsNormalization(VALUE_TYPE Type) noexcept
{
    return Type == VT_INT8 || Type == VT_UINT8 || Type == VT_INT16 || Type == VT_UINT16;
}

template <VALUE_TYPE SrcType, VALUE_TYPE DstType>
bool WriteTypedAttribute(const VertexDataConverter::WriteAttribs& Attribs, bool DstNormalized)
{
    using Src = typename VALUE_TYPE2CType<SrcType>::CType;
    using Dst = typename VALUE_TYPE2CType<DstType>::CType;

    // Select the conversion once for the entire attribute stream.
    if constexpr (SupportsNormalization(DstType))
    {
        if (DstNormalized)
        {
            if constexpr (SupportsNormalization(SrcType))
            {
                if (Attribs.SrcNormalized)
                    return WriteAttributeData<Src, Dst, true, true>(Attribs);
            }
            return WriteAttributeData<Src, Dst, false, true>(Attribs);
        }
    }
    else if constexpr (DstType == VT_FLOAT32 && SupportsNormalization(SrcType))
    {
        if (Attribs.SrcNormalized)
            return WriteAttributeData<Src, Dst, true>(Attribs);
    }
    return WriteAttributeData<Src, Dst>(Attribs);
}

bool IsSupportedValueType(VALUE_TYPE Type)
{
    return SupportsNormalization(Type) || Type == VT_INT32 || Type == VT_UINT32 || Type == VT_FLOAT32;
}

} // namespace

bool VertexDataConverter::ResolveNormalization(VALUE_TYPE Type, bool IsNormalized)
{
    if (!IsNormalized)
        return false;

    DEV_CHECK_WARN(Type != VT_INT32 && Type != VT_UINT32, "Ignoring normalization for 32-bit integer vertex attributes.");
    return SupportsNormalization(Type);
}

bool VertexDataConverter::IsConversionSupported(VALUE_TYPE SrcType, VALUE_TYPE DstType)
{
    return (IsSupportedValueType(SrcType) && IsSupportedValueType(DstType)) ||
        (SrcType == VT_FLOAT16 && DstType == VT_FLOAT16);
}

bool VertexDataConverter::Write(const WriteAttribs& Attribs)
{
    if (!IsConversionSupported(Attribs.SrcType, Attribs.DstType))
    {
        UNEXPECTED("Unexpected vertex data conversion type");
        return false;
    }

    if (Attribs.SrcType == VT_FLOAT16)
    {
        // The supported half-to-half pair copies the encoding without conversion.
        return WriteAttributeData<Uint16, Uint16>(Attribs);
    }

    const bool DstNormalized = ResolveNormalization(Attribs.DstType, Attribs.DstNormalized);

#define INNER_CASE(SrcType, DstType) \
    case DstType:                    \
        return WriteTypedAttribute<SrcType, DstType>(Attribs, DstNormalized)

#define CASE(SrcType)                                      \
    case SrcType:                                          \
        switch (Attribs.DstType)                           \
        {                                                  \
            INNER_CASE(SrcType, VT_INT8);                  \
            INNER_CASE(SrcType, VT_INT16);                 \
            INNER_CASE(SrcType, VT_INT32);                 \
            INNER_CASE(SrcType, VT_UINT8);                 \
            INNER_CASE(SrcType, VT_UINT16);                \
            INNER_CASE(SrcType, VT_UINT32);                \
            INNER_CASE(SrcType, VT_FLOAT32);               \
            default:                                       \
                UNEXPECTED("Unexpected destination type"); \
                return false;                              \
        }

    switch (Attribs.SrcType)
    {
        CASE(VT_INT8);
        CASE(VT_INT16);
        CASE(VT_INT32);
        CASE(VT_UINT8);
        CASE(VT_UINT16);
        CASE(VT_UINT32);
        CASE(VT_FLOAT32);
        default:
            UNEXPECTED("Unexpected source type");
            return false;
    }
#undef CASE
#undef INNER_CASE
}

bool VertexDataConverter::WriteOctahedralNormals(const WriteAttribs& Attribs)
{
    if (!IsSupportedValueType(Attribs.SrcType) || Attribs.NumSrcComponents == 0 || Attribs.NumSrcComponents > 4 ||
        Attribs.DstType != VT_INT16 || Attribs.NumDstComponents != 2 || !Attribs.DstNormalized)
        return false;

    if (Attribs.NumElements == 0)
        return true;

    if (Attribs.pSrc == nullptr || Attribs.pDst == nullptr ||
        Attribs.SrcElementStride < GetValueSize(Attribs.SrcType) * Attribs.NumSrcComponents ||
        Attribs.DstElementStride < 2 * sizeof(Int16))
        return false;

    // Interleaved input may already contain octahedral normals.
    if (Attribs.SrcType == VT_INT16 && Attribs.SrcNormalized && Attribs.NumSrcComponents == 2)
        return Write(Attribs);

    if (Attribs.NumSrcComponents >= 3 && Attribs.SrcType == VT_FLOAT32)
    {
        WriteOctahedralNormalData<float>(Attribs);
    }
    else if (Attribs.NumSrcComponents == 3 && Attribs.SrcType == VT_INT8 && Attribs.SrcNormalized)
    {
        WriteOctahedralNormalData<Int8>(Attribs);
    }
    else if (Attribs.NumSrcComponents == 3 && Attribs.SrcType == VT_INT16 && Attribs.SrcNormalized)
    {
        WriteOctahedralNormalData<Int16>(Attribs);
    }
    else
        return WriteConvertedOctahedralNormals(Attribs);

    return true;
}

bool VertexDataConverter::WriteDefault(const WriteDefaultAttribs& Attribs)
{
    if (Attribs.NumElements == 0)
        return true;

    const Uint32 ElementSize = GetValueSize(Attribs.DstType) * Attribs.NumDstComponents;
    if (Attribs.pDefaultValue == nullptr ||
        Attribs.pDst == nullptr ||
        ElementSize == 0 ||
        Attribs.DstElementStride < ElementSize)
    {
        return false;
    }

    const Uint8* pDefaultBytes = static_cast<const Uint8*>(Attribs.pDefaultValue);
    Uint8*       pDstBytes     = static_cast<Uint8*>(Attribs.pDst);
    for (Uint32 Elem = 0; Elem < Attribs.NumElements; ++Elem)
        std::memcpy(pDstBytes + size_t{Attribs.DstElementStride} * Elem, pDefaultBytes, ElementSize);

    return true;
}

} // namespace GLTF

} // namespace Diligent
