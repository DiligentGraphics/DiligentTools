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

#include "GLTFVertexDataPacking.hpp"

namespace Diligent
{

namespace GLTF
{

namespace VertexPacking
{

constexpr Int16 OctahedralMax       = std::numeric_limits<Int16>::max();
constexpr float MinOctahedralL1Norm = OctahedralMax / std::numeric_limits<float>::max();

#if DILIGENT_WASM_SIMD128_SUPPORTED || DILIGENT_SSE2_SUPPORTED || (DILIGENT_NEON_SUPPORTED && (defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)))

// Match EncodeOctahedralNormal lane by lane, including the order of floating-point operations.
// Mask invalid lanes to zero, remap the reserved corner to its opposite, then store
// (-Max, -Max) only for invalid normals. Each pair of shorts occupies one 32-bit lane.
#    if DILIGENT_WASM_SIMD128_SUPPORTED

inline v128_t QuantizeOctahedralComponent(v128_t Component, v128_t Magnitude, v128_t Scale)
{
    const v128_t Negative = wasm_f32x4_lt(Component, wasm_f32x4_splat(0.f));
    const v128_t Rounded  = wasm_i32x4_trunc_sat_f32x4(wasm_f32x4_add(wasm_f32x4_mul(Magnitude, Scale), wasm_f32x4_splat(0.5f)));
    return wasm_i32x4_sub(wasm_v128_xor(Rounded, Negative), Negative);
}

inline Short8 PackOctahedralNormals(Float4 A, Float4 B, Float4 C, Float4 D)
{
    const v128_t ABxy = wasm_i32x4_shuffle(A, B, 0, 4, 1, 5);
    const v128_t CDxy = wasm_i32x4_shuffle(C, D, 0, 4, 1, 5);
    const v128_t ABzw = wasm_i32x4_shuffle(A, B, 2, 6, 3, 7);
    const v128_t CDzw = wasm_i32x4_shuffle(C, D, 2, 6, 3, 7);
    const v128_t X    = wasm_i32x4_shuffle(ABxy, CDxy, 0, 1, 4, 5);
    const v128_t Y    = wasm_i32x4_shuffle(ABxy, CDxy, 2, 3, 6, 7);
    const v128_t Z    = wasm_i32x4_shuffle(ABzw, CDzw, 0, 1, 4, 5);

    const v128_t AbsX   = wasm_f32x4_abs(X);
    const v128_t AbsY   = wasm_f32x4_abs(Y);
    const v128_t L1Norm = wasm_f32x4_add(wasm_f32x4_add(AbsX, AbsY), wasm_f32x4_abs(Z));

    const v128_t Valid = wasm_v128_and(wasm_f32x4_gt(L1Norm, wasm_f32x4_splat(MinOctahedralL1Norm)),
                                       wasm_f32x4_le(L1Norm, wasm_f32x4_splat(std::numeric_limits<float>::max())));

    const v128_t Fold  = wasm_f32x4_pmax(wasm_f32x4_splat(0.f), wasm_f32x4_neg(Z));
    const v128_t Scale = wasm_f32x4_div(wasm_f32x4_splat(OctahedralMax), wasm_f32x4_pmax(wasm_f32x4_splat(MinOctahedralL1Norm), L1Norm));
    const v128_t U     = QuantizeOctahedralComponent(X, wasm_v128_and(Valid, wasm_f32x4_add(AbsX, Fold)), Scale);
    const v128_t V     = QuantizeOctahedralComponent(Y, wasm_v128_and(Valid, wasm_f32x4_add(AbsY, Fold)), Scale);

    const v128_t UV         = wasm_i16x8_narrow_i32x4(U, V);
    const v128_t Packed     = wasm_i16x8_shuffle(UV, UV, 0, 4, 1, 5, 2, 6, 3, 7);
    const v128_t ZeroNormal = wasm_i16x8_splat(-OctahedralMax);
    const v128_t Corner     = wasm_i32x4_eq(Packed, ZeroNormal);
    const v128_t Remapped   = wasm_v128_bitselect(wasm_i16x8_splat(OctahedralMax), Packed, Corner);
    return wasm_v128_bitselect(Remapped, ZeroNormal, Valid);
}

#    elif DILIGENT_NEON_SUPPORTED

inline int16x4_t QuantizeOctahedralComponent(float32x4_t Component, float32x4_t Magnitude, float32x4_t Scale)
{
    const uint32x4_t Negative = vcltq_f32(Component, vdupq_n_f32(0.f));
    const int32x4_t  Rounded  = vcvtq_s32_f32(vaddq_f32(vmulq_f32(Magnitude, Scale), vdupq_n_f32(0.5f)));
    return vmovn_s32(vbslq_s32(Negative, vnegq_s32(Rounded), Rounded));
}

__forceinline Short8 PackOctahedralNormals(Float4 A, Float4 B, Float4 C, Float4 D)
{
    const float32x4x2_t AB = vtrnq_f32(A, B);
    const float32x4x2_t CD = vtrnq_f32(C, D);
    const Float4        X  = vcombine_f32(vget_low_f32(AB.val[0]), vget_low_f32(CD.val[0]));
    const Float4        Y  = vcombine_f32(vget_low_f32(AB.val[1]), vget_low_f32(CD.val[1]));
    const Float4        Z  = vcombine_f32(vget_high_f32(AB.val[0]), vget_high_f32(CD.val[0]));

    const float32x4_t AbsX   = vabsq_f32(X);
    const float32x4_t AbsY   = vabsq_f32(Y);
    const float32x4_t L1Norm = vaddq_f32(vaddq_f32(AbsX, AbsY), vabsq_f32(Z));

    const uint32x4_t Valid = vandq_u32(vcgtq_f32(L1Norm, vdupq_n_f32(MinOctahedralL1Norm)),
                                       vcleq_f32(L1Norm, vdupq_n_f32(std::numeric_limits<float>::max())));

    const float32x4_t Fold  = vmaxq_f32(vnegq_f32(Z), vdupq_n_f32(0.f));
    const float32x4_t Scale = vdivq_f32(vdupq_n_f32(OctahedralMax), vmaxnmq_f32(L1Norm, vdupq_n_f32(MinOctahedralL1Norm)));
    const int16x4_t   U     = QuantizeOctahedralComponent(X, vbslq_f32(Valid, vaddq_f32(AbsX, Fold), vdupq_n_f32(0.f)), Scale);
    const int16x4_t   V     = QuantizeOctahedralComponent(Y, vbslq_f32(Valid, vaddq_f32(AbsY, Fold), vdupq_n_f32(0.f)), Scale);

    const int16x4x2_t UV         = vzip_s16(U, V);
    const int16x8_t   Packed     = vcombine_s16(UV.val[0], UV.val[1]);
    const int16x8_t   ZeroNormal = vdupq_n_s16(-OctahedralMax);
    const uint32x4_t  Corner     = vceqq_s32(vreinterpretq_s32_s16(Packed), vreinterpretq_s32_s16(ZeroNormal));
    const int16x8_t   Remapped   = vbslq_s16(vreinterpretq_u16_u32(Corner), vdupq_n_s16(OctahedralMax), Packed);
    return vbslq_s16(vreinterpretq_u16_u32(Valid), Remapped, ZeroNormal);
}

#    else

inline __m128i QuantizeOctahedralComponent(__m128 Component, __m128 Magnitude, __m128 Scale)
{
    const __m128i Negative = _mm_castps_si128(_mm_cmplt_ps(Component, _mm_setzero_ps()));
    const __m128i Rounded  = _mm_cvttps_epi32(_mm_add_ps(_mm_mul_ps(Magnitude, Scale), _mm_set1_ps(0.5f)));
    return _mm_sub_epi32(_mm_xor_si128(Rounded, Negative), Negative);
}

__forceinline Short8 PackOctahedralNormals(Float4 X, Float4 Y, Float4 Z, Float4 W)
{
    _MM_TRANSPOSE4_PS(X, Y, Z, W);

    const __m128 AbsX   = _mm_andnot_ps(_mm_set1_ps(-0.f), X);
    const __m128 AbsY   = _mm_andnot_ps(_mm_set1_ps(-0.f), Y);
    const __m128 AbsZ   = _mm_andnot_ps(_mm_set1_ps(-0.f), Z);
    const __m128 L1Norm = _mm_add_ps(_mm_add_ps(AbsX, AbsY), AbsZ);

    const __m128 Valid = _mm_and_ps(_mm_cmpgt_ps(L1Norm, _mm_set1_ps(MinOctahedralL1Norm)),
                                    _mm_cmple_ps(L1Norm, _mm_set1_ps(std::numeric_limits<float>::max())));

    const __m128  Fold  = _mm_max_ps(_mm_sub_ps(_mm_setzero_ps(), Z), _mm_setzero_ps());
    const __m128  Scale = _mm_div_ps(_mm_set1_ps(OctahedralMax), _mm_max_ps(L1Norm, _mm_set1_ps(MinOctahedralL1Norm)));
    const __m128i U     = QuantizeOctahedralComponent(X, _mm_and_ps(Valid, _mm_add_ps(AbsX, Fold)), Scale);
    const __m128i V     = QuantizeOctahedralComponent(Y, _mm_and_ps(Valid, _mm_add_ps(AbsY, Fold)), Scale);

    const __m128i Packed     = _mm_packs_epi32(_mm_unpacklo_epi32(U, V), _mm_unpackhi_epi32(U, V));
    const __m128i ZeroNormal = _mm_set1_epi16(-OctahedralMax);
    const __m128i Corner     = _mm_cmpeq_epi32(Packed, ZeroNormal);
    const __m128i Remapped   = _mm_sub_epi16(_mm_xor_si128(Packed, Corner), Corner);
    return _mm_or_si128(Remapped, _mm_andnot_si128(_mm_castps_si128(Valid), ZeroNormal));
}

#    endif

// Read four consecutive components without assuming alignment. SNORM scale cancels in the
// projection, but the two integer encodings of -1 must produce the same component.
template <typename SrcType>
inline Float4 LoadNormalComponents(const Uint8* pSrc)
{
    if constexpr (std::is_same_v<SrcType, float>)
    {
        return LoadFloat4(pSrc);
    }
    else
    {
        constexpr Int16 Min = -std::numeric_limits<SrcType>::max();
#    if DILIGENT_WASM_SIMD128_SUPPORTED
        v128_t Values;
        if constexpr (std::is_same_v<SrcType, Int8>)
        {
            Values = wasm_i32x4_extend_low_i16x8(wasm_i16x8_extend_low_i8x16(wasm_v128_load32_zero(pSrc)));
        }
        else
        {
            Values = wasm_i32x4_load16x4(pSrc);
        }
        return wasm_f32x4_convert_i32x4(wasm_i32x4_max(Values, wasm_i32x4_splat(Min)));
#    elif DILIGENT_NEON_SUPPORTED
        int16x4_t Values;
        if constexpr (std::is_same_v<SrcType, Int8>)
        {
            Uint32 Bytes;
            std::memcpy(&Bytes, pSrc, sizeof(Bytes));
            Values = vget_low_s16(vmovl_s8(vreinterpret_s8_u32(vdup_n_u32(Bytes))));
        }
        else
        {
            std::memcpy(&Values, pSrc, sizeof(Values));
        }
        return vcvtq_f32_s32(vmovl_s16(vmax_s16(Values, vdup_n_s16(Min))));
#    else
        __m128i Values;
        if constexpr (std::is_same_v<SrcType, Int8>)
        {
            Int32 Bytes;
            std::memcpy(&Bytes, pSrc, sizeof(Bytes));
            Values = _mm_cvtsi32_si128(Bytes);
        }
        else
        {
            Values = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(pSrc));
        }
#        if DILIGENT_AVX2_ENABLED || defined(__SSE4_1__)
        Values = std::is_same_v<SrcType, Int8> ? _mm_cvtepi8_epi32(Values) : _mm_cvtepi16_epi32(Values);
#        else
        // Move each component to the high bits of its lane, then sign-extend.
        if constexpr (std::is_same_v<SrcType, Int8>)
        {
            Values = _mm_unpacklo_epi8(_mm_setzero_si128(), Values);
        }
        Values = _mm_srai_epi32(_mm_unpacklo_epi16(_mm_setzero_si128(), Values), 32 - 8 * sizeof(SrcType));
#        endif
        return _mm_max_ps(_mm_cvtepi32_ps(Values), _mm_set1_ps(Min));
#    endif
    }
}

// Return the number of vertices processed in complete SIMD blocks.
template <typename SrcType>
Uint32 WriteOctahedralNormals(const VertexDataConverter::WriteAttribs& Attribs)
{
    const size_t SrcStride = Attribs.SrcElementStride;
    const size_t DstStride = Attribs.DstElementStride;
    const Uint32 NumBlocks = Attribs.NumElements / 4;
    for (Uint32 i = 0; i < NumBlocks; ++i)
    {
        const Uint8* pSrc = static_cast<const Uint8*>(Attribs.pSrc) + size_t{i} * 4 * SrcStride;
        const Float4 A    = LoadNormalComponents<SrcType>(pSrc);
        const Float4 B    = LoadNormalComponents<SrcType>(pSrc + SrcStride);
        const Float4 C    = LoadNormalComponents<SrcType>(pSrc + 2 * SrcStride);
        // End the fourth load at Z and rotate the preceding component out of XYZ.
        const Float4 D      = RotateLeft(LoadNormalComponents<SrcType>(pSrc + 3 * SrcStride - sizeof(SrcType)));
        const Short8 Packed = PackOctahedralNormals(A, B, C, D);

        Uint8* pDst = static_cast<Uint8*>(Attribs.pDst) + size_t{i} * 4 * DstStride;
        if (DstStride == sizeof(Uint32))
        {
            std::memcpy(pDst, &Packed, sizeof(Packed));
        }
        else
        {
            Uint32 Normals[4];
            std::memcpy(Normals, &Packed, sizeof(Packed));
            for (Uint32 j = 0; j < 4; ++j)
            {
                std::memcpy(pDst + j * DstStride, &Normals[j], sizeof(Uint32));
            }
        }
    }
    return NumBlocks * 4;
}

#else

template <typename SrcType>
Uint32 WriteOctahedralNormals(const VertexDataConverter::WriteAttribs&)
{
    return 0;
}

#endif

} // namespace VertexPacking

} // namespace GLTF

} // namespace Diligent
