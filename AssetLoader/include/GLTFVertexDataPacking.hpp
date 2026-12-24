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

#pragma once

#include "GLTFVertexDataConverter.hpp"
#include "Intrinsics.hpp"

#include <cstring>
#include <limits>
#include <type_traits>

namespace Diligent
{

namespace GLTF
{

namespace VertexPacking
{

#if DILIGENT_WASM_SIMD128_SUPPORTED || DILIGENT_NEON_SUPPORTED || DILIGENT_SSE2_SUPPORTED

// Match the scalar converter's half-away-from-zero rounding before narrowing.
// The intermediate signed 16-bit lanes accommodate both SNORM16 and UNORM8.
#    if DILIGENT_WASM_SIMD128_SUPPORTED

using Float4 = v128_t;
using Short8 = v128_t;
using Byte16 = v128_t;

inline Float4 RotateLeft(Float4 Value)
{
    return wasm_i32x4_shuffle(Value, Value, 1, 2, 3, 0);
}

template <typename DstType>
inline v128_t Quantize(Float4 Value)
{
    constexpr float Max  = static_cast<float>(std::numeric_limits<DstType>::max());
    constexpr float Min  = std::is_signed_v<DstType> ? -Max : 0.f;
    Float4          Bias = wasm_f32x4_splat(0.5f);
    if constexpr (std::is_signed_v<DstType>)
    {
        Bias = wasm_v128_or(Bias, wasm_v128_and(Value, wasm_f32x4_splat(-0.f)));
    }
    Value = wasm_f32x4_add(wasm_f32x4_mul(Value, wasm_f32x4_splat(Max)), Bias);
    Value = wasm_f32x4_pmax(wasm_f32x4_splat(Min), wasm_f32x4_pmin(Value, wasm_f32x4_splat(Max)));
    return wasm_i32x4_trunc_sat_f32x4(Value);
}

template <typename DstType>
inline Short8 PackPair(Float4 A, Float4 B)
{
    return wasm_i16x8_narrow_i32x4(Quantize<DstType>(A), Quantize<DstType>(B));
}

inline Byte16 PackBytes(Short8 Lo, Short8 Hi)
{
    return wasm_u8x16_narrow_i16x8(Lo, Hi);
}

inline Byte16 PreserveAlpha(Byte16 RGB, Byte16 Dst)
{
    return wasm_v128_bitselect(RGB, Dst, wasm_i32x4_splat(0x00FFFFFF));
}

#    elif DILIGENT_NEON_SUPPORTED

using Float4 = float32x4_t;
using Short8 = int16x8_t;
using Byte16 = uint8x16_t;

inline Float4 RotateLeft(Float4 Value)
{
    return vextq_f32(Value, Value, 1);
}

template <typename DstType>
inline int16x4_t Quantize(Float4 Value)
{
    constexpr float Max  = static_cast<float>(std::numeric_limits<DstType>::max());
    constexpr float Min  = std::is_signed_v<DstType> ? -Max : 0.f;
    Float4          Bias = vdupq_n_f32(0.5f);
    if constexpr (std::is_signed_v<DstType>)
    {
        Bias = vbslq_f32(vcltq_f32(Value, vdupq_n_f32(0.f)), vdupq_n_f32(-0.5f), Bias);
    }
    Value = vaddq_f32(vmulq_n_f32(Value, Max), Bias);
    // Unlike vmaxq_f32, the comparison also maps NaNs to the lower bound.
    Value = vbslq_f32(vcgeq_f32(Value, vdupq_n_f32(Min)), Value, vdupq_n_f32(Min));
    return vqmovn_s32(vcvtq_s32_f32(vminq_f32(Value, vdupq_n_f32(Max))));
}

template <typename DstType>
inline Short8 PackPair(Float4 A, Float4 B)
{
    return vcombine_s16(Quantize<DstType>(A), Quantize<DstType>(B));
}

inline Byte16 PackBytes(Short8 Lo, Short8 Hi)
{
    return vcombine_u8(vqmovun_s16(Lo), vqmovun_s16(Hi));
}

inline Byte16 PreserveAlpha(Byte16 RGB, Byte16 Dst)
{
    return vbslq_u8(vreinterpretq_u8_u32(vdupq_n_u32(0x00FFFFFF)), RGB, Dst);
}

#    else

using Float4 = __m128;
using Short8 = __m128i;
using Byte16 = __m128i;

inline Float4 RotateLeft(Float4 Value)
{
    return _mm_shuffle_ps(Value, Value, _MM_SHUFFLE(0, 3, 2, 1));
}

template <typename DstType>
inline __m128i Quantize(Float4 Value)
{
    constexpr float Max  = static_cast<float>(std::numeric_limits<DstType>::max());
    constexpr float Min  = std::is_signed_v<DstType> ? -Max : 0.f;
    Float4          Bias = _mm_set1_ps(0.5f);
    if constexpr (std::is_signed_v<DstType>)
    {
        Bias = _mm_or_ps(Bias, _mm_and_ps(Value, _mm_set1_ps(-0.f)));
    }
    Value = _mm_add_ps(_mm_mul_ps(Value, _mm_set1_ps(Max)), Bias);
    Value = _mm_max_ps(_mm_min_ps(_mm_set1_ps(Max), Value), _mm_set1_ps(Min));
    return _mm_cvttps_epi32(Value);
}

template <typename DstType>
inline Short8 PackPair(Float4 A, Float4 B)
{
    return _mm_packs_epi32(Quantize<DstType>(A), Quantize<DstType>(B));
}

inline Byte16 PackBytes(Short8 Lo, Short8 Hi)
{
    return _mm_packus_epi16(Lo, Hi);
}

inline Byte16 PreserveAlpha(Byte16 RGB, Byte16 Dst)
{
    const __m128i Mask = _mm_set1_epi32(0x00FFFFFF);
    return _mm_or_si128(_mm_and_si128(Mask, RGB), _mm_andnot_si128(Mask, Dst));
}

#    endif

inline Float4 LoadFloat4(const Uint8* pSrc)
{
    Float4 Value;
    std::memcpy(&Value, pSrc, sizeof(Value));
    return Value;
}

template <Uint32 NumComponents>
inline void PackColors(const Uint8* pSrc, Uint8* pDst)
{
    constexpr size_t Stride = NumComponents * sizeof(float);
    const Float4     A      = LoadFloat4(pSrc);
    const Float4     B      = LoadFloat4(pSrc + Stride);
    const Float4     C      = LoadFloat4(pSrc + 2 * Stride);
    // For RGB the first three loads overlap the next vertex. End the last load
    // at the block boundary and rotate the preceding blue channel out of RGB.
    Float4 D = LoadFloat4(pSrc + 4 * Stride - sizeof(Float4));
    if constexpr (NumComponents == 3)
    {
        D = RotateLeft(D);
    }

    Byte16 Colors = PackBytes(PackPair<Uint8>(A, B), PackPair<Uint8>(C, D));
    if constexpr (NumComponents == 3)
    {
        Byte16 Original;
        std::memcpy(&Original, pDst, sizeof(Original));
        Colors = PreserveAlpha(Colors, Original);
    }
    std::memcpy(pDst, &Colors, sizeof(Colors));
}

template <typename DstType, Uint32 SrcComponents>
Uint32 PackBlocks(const VertexDataConverter::WriteAttribs& Attribs)
{
    constexpr Uint32 VerticesPerBlock = sizeof(Byte16) / (4 * sizeof(DstType));
    constexpr size_t SrcBlockSize     = VerticesPerBlock * SrcComponents * sizeof(float);

    const Uint8* pSrc      = static_cast<const Uint8*>(Attribs.pSrc);
    Uint8*       pDst      = static_cast<Uint8*>(Attribs.pDst);
    const Uint32 NumBlocks = Attribs.NumElements / VerticesPerBlock;
    for (Uint32 i = 0; i < NumBlocks; ++i)
    {
        if constexpr (std::is_same_v<DstType, Int16>)
        {
            const Short8 Pair = PackPair<Int16>(LoadFloat4(pSrc), LoadFloat4(pSrc + sizeof(Float4)));
            std::memcpy(pDst, &Pair, sizeof(Pair));
        }
        else
        {
            PackColors<SrcComponents>(pSrc, pDst);
        }
        pSrc += SrcBlockSize;
        pDst += sizeof(Byte16);
    }
    return NumBlocks * VerticesPerBlock;
}

#endif

// Return the number of complete vertices written. The caller handles the tail and other layouts.
template <typename DstType>
Uint32 WriteNormalized(const VertexDataConverter::WriteAttribs& Attribs)
{
#if DILIGENT_WASM_SIMD128_SUPPORTED || DILIGENT_NEON_SUPPORTED || DILIGENT_SSE2_SUPPORTED
    if (Attribs.NumDstComponents != 4 || Attribs.DstElementStride != 4 * sizeof(DstType))
        return 0;

    if (Attribs.NumSrcComponents == 4 && Attribs.SrcElementStride == 4 * sizeof(float))
        return PackBlocks<DstType, 4>(Attribs);

    if constexpr (std::is_same_v<DstType, Uint8>)
    {
        if (Attribs.NumSrcComponents == 3 && Attribs.SrcElementStride == 3 * sizeof(float))
            return PackBlocks<Uint8, 3>(Attribs);
    }
#endif
    return 0;
}

} // namespace VertexPacking

} // namespace GLTF

} // namespace Diligent
