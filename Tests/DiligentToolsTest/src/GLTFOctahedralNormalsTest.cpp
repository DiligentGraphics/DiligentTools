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

#include "BasicMath.hpp"
#include "gtest/gtest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using namespace Diligent;

namespace
{

using GLTF::VertexDataConverter;
using PackedNormal = Vector2<Int16>;

// Emulate SNORM16 vertex fetch and unfold the square with a correction proportional to negative Z.
float3 DecodeOctahedralNormal(const PackedNormal& Packed)
{
    const float X = std::max(-1.f, Packed.x / 32767.f);
    const float Y = std::max(-1.f, Packed.y / 32767.f);
    if (X == -1.f && Y == -1.f)
        return {};

    const float Z = 1.f - std::abs(X) - std::abs(Y);
    const float T = std::max(-Z, 0.f);
    return normalize(float3{X + (X < 0 ? T : -T), Y + (Y < 0 ? T : -T), Z});
}

template <VALUE_TYPE SrcType>
void CheckOctahedralNormalStrides(const typename VALUE_TYPE2CType<SrcType>::CType (*Normals)[3],
                                  const PackedNormal* Packed,
                                  Uint32              Count,
                                  Uint32              SrcOffset = 1,
                                  Uint32              DstOffset = 3)
{
    SCOPED_TRACE(::testing::Message() << "Count " << Count << ", offsets " << SrcOffset << "/" << DstOffset);
    for (const Uint32 SrcStride : {Uint32{sizeof(Normals[0])}, Uint32{sizeof(Normals[0])} + 1, 16u})
    {
        for (const Uint32 DstStride : {4u, 9u})
        {
            SCOPED_TRACE(SrcStride);
            SCOPED_TRACE(DstStride);
            // End the source at the allocation boundary so ASan catches overreads.
            std::vector<Uint8> Input(SrcOffset + (Count - 1) * SrcStride + sizeof(Normals[0]), 0xCD);
            std::vector<Uint8> Output(DstOffset + Count * DstStride + 8, 0xA5);
            std::vector<Uint8> Expected = Output;
            for (Uint32 i = 0; i < Count; ++i)
            {
                std::memcpy(Input.data() + SrcOffset + i * SrcStride, Normals[i], sizeof(Normals[i]));
                std::memcpy(Expected.data() + DstOffset + i * DstStride, &Packed[i], sizeof(Packed[i]));
            }

            ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Input.data() + SrcOffset, SrcType, 3, SrcStride,
                                                                     Output.data() + DstOffset, VT_INT16, 2, DstStride,
                                                                     Count, SrcType != VT_FLOAT32, true}));
            EXPECT_EQ(Output, Expected);
        }
    }
}

template <VALUE_TYPE SrcType>
void TestOctahedralNormalStrides()
{
    using Src = typename VALUE_TYPE2CType<SrcType>::CType;

    constexpr Src      Max          = SrcType == VT_FLOAT32 ? Src{1} : std::numeric_limits<Src>::max();
    constexpr Src      Min          = SrcType == VT_FLOAT32 ? Src{-1} : std::numeric_limits<Src>::lowest();
    const Src          Normals[][3] = {{1, -2, 3}, {Min, Max, 0}, {0, 0, Min}, {Max, Min, Min}, {0, 0, 0}};
    const PackedNormal Packed[]     = {{5461, -10922}, {-16384, 16384}, {32767, 32767}, {21845, -21845}, {-32767, -32767}};
    constexpr Uint32   Count        = static_cast<Uint32>(std::size(Normals));
    static_assert(Count == std::size(Packed));

    CheckOctahedralNormalStrides<SrcType>(Normals, Packed, Count);
}

template <VALUE_TYPE SrcType, size_t N>
void EncodeScalarNormals(const typename VALUE_TYPE2CType<SrcType>::CType (&Normals)[N][3], PackedNormal (&Reference)[N])
{
    // One vertex at a time always takes the scalar path.
    for (size_t i = 0; i < N; ++i)
    {
        ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Normals[i], SrcType, 3, sizeof(Normals[i]),
                                                                 &Reference[i], VT_INT16, 2, sizeof(PackedNormal),
                                                                 1, SrcType != VT_FLOAT32, true}));
    }
}

template <VALUE_TYPE SrcType, size_t N>
void TestPackedOctahedralNormals(const typename VALUE_TYPE2CType<SrcType>::CType (&Normals)[N][3])
{
    SCOPED_TRACE(SrcType);
    PackedNormal Reference[N] = {};
    ASSERT_NO_FATAL_FAILURE(EncodeScalarNormals<SrcType>(Normals, Reference));
    for (Uint32 Count = 1; Count <= N; ++Count)
    {
        CheckOctahedralNormalStrides<SrcType>(Normals, Reference, Count);
    }
}

template <VALUE_TYPE SrcType>
void TestOctahedralNormalStreamLayouts()
{
    SCOPED_TRACE(SrcType);
    using Src = typename VALUE_TYPE2CType<SrcType>::CType;

    // Give each vertex a distinct direction so repeated or skipped blocks are visible.
    constexpr Uint32 MaxCount             = 257;
    Src              Normals[MaxCount][3] = {};
    for (int i = 0; i < static_cast<int>(MaxCount); ++i)
    {
        Normals[i][0] = static_cast<Src>(i % 16 - 8);
        Normals[i][1] = static_cast<Src>(i / 16 - 8);
        Normals[i][2] = static_cast<Src>((i & 1) ? -1 : 1);
    }

    PackedNormal Reference[MaxCount] = {};
    ASSERT_NO_FATAL_FAILURE(EncodeScalarNormals<SrcType>(Normals, Reference));
    for (const Uint32 Count : {15u, 16u, 17u, 31u, 32u, 33u, MaxCount})
    {
        CheckOctahedralNormalStrides<SrcType>(Normals, Reference, Count);
    }

    // Two complete SIMD blocks followed by one scalar vertex.
    for (Uint32 SrcOffset = 0; SrcOffset < 16; ++SrcOffset)
    {
        for (Uint32 DstOffset = 0; DstOffset < 16; ++DstOffset)
        {
            CheckOctahedralNormalStrides<SrcType>(Normals, Reference, 9, SrcOffset, DstOffset);
        }
    }
}

template <VALUE_TYPE SrcType>
void CheckConvertedNormals(Uint32 NumComponents, bool Normalized)
{
    using Src = typename VALUE_TYPE2CType<SrcType>::CType;

    SCOPED_TRACE(::testing::Message() << "Type " << SrcType << ", components " << NumComponents << ", normalized " << Normalized);
    constexpr Uint32 Count     = 129;
    constexpr Uint32 DstStride = 7;
    const Uint32     SrcStride = NumComponents * static_cast<Uint32>(sizeof(Src)) + 1;

    std::vector<Uint8> Input(Count * SrcStride, 0xCD);
    for (Uint32 i = 0; i < Count; ++i)
    {
        const Src Values[] = {
            i == 0 ? std::numeric_limits<Src>::lowest() : static_cast<Src>(i % 127),
            i == 0 ? std::numeric_limits<Src>::max() : static_cast<Src>((Count - i) % 127),
            static_cast<Src>(i % 5), 1};
        std::memcpy(Input.data() + 1 + i * SrcStride, Values, NumComponents * sizeof(Src));
    }

    float3             XYZ[Count]{};
    std::vector<Uint8> Expected(Count * DstStride + 1, 0xA5);
    std::vector<Uint8> Packed = Expected;
    ASSERT_TRUE(VertexDataConverter::Write({Input.data() + 1, SrcType, NumComponents, SrcStride,
                                            XYZ, VT_FLOAT32, 3, sizeof(float3), Count, Normalized}));
    ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({XYZ, VT_FLOAT32, 3, sizeof(float3),
                                                             Expected.data() + 1, VT_INT16, 2, DstStride, Count, false, true}));
    ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Input.data() + 1, SrcType, NumComponents, SrcStride,
                                                             Packed.data() + 1, VT_INT16, 2, DstStride, Count, Normalized, true}));
    EXPECT_EQ(Packed, Expected);
}

} // namespace

// Check the axes, equator, lower-hemisphere folds and different input scales.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalEncoding)
{
    struct TestCase
    {
        float3       Normal;
        PackedNormal Expected;
    };

    // clang-format off
    const TestCase Cases[] = {
        {{ 1,  0,  0},          { 32767,      0}},
        {{-1,  0,  0},          {-32767,      0}},
        {{ 0,  1,  0},          {     0,  32767}},
        {{ 0, -1,  0},          {     0, -32767}},
        {{ 0,  0,  1},          {     0,      0}},
        {{-0.f, -0.f, -1},      { 32767,  32767}},
        {{ 1,  1,  0},          { 16384,  16384}},
        {{ 1,  1,  1},          { 10922,  10922}},
        {{ 1,  1, -1},          { 21845,  21845}},
        {{-1,  2, -1},          {-16384,  24575}},
        {{ 0, -1, -1},          { 16384, -32767}},
        {{0.5f, 0.5f, -0.5f},   { 21845,  21845}},
        {{100, 100, 100},       { 10922,  10922}},
    };
    // clang-format on

    for (const TestCase& Case : Cases)
    {
        PackedNormal Packed{};
        ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({&Case.Normal, VT_FLOAT32, 3, sizeof(float3),
                                                                 &Packed, VT_INT16, 2, sizeof(PackedNormal),
                                                                 1, false, true}));
        EXPECT_EQ(Packed, Case.Expected) << "Normal " << Case.Normal;
    }
}

// Keep invalid normals distinct from valid directions that round to the reserved -Z corner.
TEST(Tools_GLTFVertexDataConverter, OctahedralZeroNormal)
{
    constexpr float Inf       = std::numeric_limits<float>::infinity();
    constexpr float NaN       = std::numeric_limits<float>::quiet_NaN();
    const float3    Normals[] = {{0, 0, 0}, {NaN, 0, 1}, {0, -Inf, 1}, {0, 0, Inf}, {-1e-6f, -1e-6f, -1}};

    std::array<PackedNormal, std::size(Normals)> Packed{};
    ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Normals, VT_FLOAT32, 3, sizeof(float3),
                                                             Packed.data(), VT_INT16, 2, sizeof(PackedNormal),
                                                             static_cast<Uint32>(std::size(Normals)), false, true}));
    for (size_t i = 0; i + 1 < Packed.size(); ++i)
    {
        EXPECT_EQ(Packed[i], (PackedNormal{-32767, -32767}));
        EXPECT_EQ(DecodeOctahedralNormal(Packed[i]), float3{});
    }
    EXPECT_EQ(DecodeOctahedralNormal(Packed.back()), (float3{0, 0, -1}));
}

// Measure angular error over a deterministic Fibonacci sphere, including both hemispheres.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalAccuracy)
{
    constexpr Uint32    Count       = 32768;
    const double        GoldenAngle = PI * (3.0 - std::sqrt(5.0));
    std::vector<float3> Normals(Count);
    for (Uint32 i = 0; i < Count; ++i)
    {
        const double Z      = 1.0 - (2.0 * i + 1.0) / Count;
        const double Radius = std::sqrt(1.0 - Z * Z);
        const double Phi    = GoldenAngle * i;
        Normals[i]          = double3{Radius * std::cos(Phi), Radius * std::sin(Phi), Z}.Recast<float>();
    }

    std::vector<PackedNormal> Packed(Count);
    ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Normals.data(), VT_FLOAT32, 3, sizeof(float3),
                                                             Packed.data(), VT_INT16, 2, sizeof(PackedNormal),
                                                             Count, false, true}));

    double MaxError        = 0;
    double SumSquaredError = 0;
    for (Uint32 i = 0; i < Count; ++i)
    {
        const double3 N       = Normals[i].Recast<double>();
        const double3 Decoded = DecodeOctahedralNormal(Packed[i]).Recast<double>();
        const double  Dot     = dot(N, Decoded);
        ASSERT_GT(Dot, 0.0) << "Normal " << Normals[i];

        // atan2 retains precision for small angles where the float dot product rounds to one.
        const double Error = std::atan2(length(cross(N, Decoded)), Dot) * (180.0 / PI);
        MaxError           = std::max(MaxError, Error);
        SumSquaredError += Error * Error;
    }
    EXPECT_LT(MaxError, 0.004);
    EXPECT_LT(std::sqrt(SumSquaredError / Count), 0.0016);
}

// Check unaligned, interleaved streams and the two SNORM encodings of -1.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalStrides)
{
    TestOctahedralNormalStrides<VT_FLOAT32>();
    TestOctahedralNormalStrides<VT_INT8>();
    TestOctahedralNormalStrides<VT_INT16>();
}

// Compare packed SIMD blocks and all tail lengths byte for byte with scalar encoding.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalPackedStreams)
{
    constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
    constexpr float Inf = std::numeric_limits<float>::infinity();
    // clang-format off
    TestPackedOctahedralNormals<VT_FLOAT32>({
        {1, -2, 3}, {-1, 1, 0}, {-5, -3, -7}, {2, 1, -1},
        {-17, 31, 9}, {3, -11, -13}, {0, 0, -1}, {0, 0, 0},
        {-1, -0.f, -1}, {-0.f, -1, -1}, {-1e-6f, -1e-6f, -1}, {-9, 5, 1},
        {NaN, 0, 1}, {1, 2, -3}, {0, -Inf, -1}, {-3, 2, 1},
    });
    TestPackedOctahedralNormals<VT_INT8>({
        {1, -2, 3}, {-1, 1, 0}, {-5, -3, -7}, {2, 1, -1},
        {-17, 31, 9}, {3, -11, -13}, {0, 0, -1}, {0, 0, 0},
        {-128, 127, 0}, {127, -128, 1}, {-128, 2, -128}, {-3, 2, 1},
    });
    TestPackedOctahedralNormals<VT_INT16>({
        {1, -2, 3}, {-1, 1, 0}, {-5, -3, -7}, {2, 1, -1},
        {-17, 31, 9}, {3, -11, -13}, {0, 0, -1}, {0, 0, 0},
        {-32768, 32767, 0}, {32767, -32768, 1}, {-32768, 2, -32768}, {-3, 2, 1},
    });
    // clang-format on
}

// Exercise larger block boundaries and all 256 source/destination alignment pairs.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalStreamLayouts)
{
    TestOctahedralNormalStreamLayouts<VT_FLOAT32>();
    TestOctahedralNormalStreamLayouts<VT_INT8>();
    TestOctahedralNormalStreamLayouts<VT_INT16>();
}

// At a projected magnitude of 0.5, SNORM16 rounds 16383.5 away from zero.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalRounding)
{
    const float Below        = std::nextafter(0.5f, 0.f);
    const float Above        = std::nextafter(0.5f, 1.f);
    const float Normals[][3] = {
        {Below, 0, 0.5f},
        {0.5f, 0, 0.5f},
        {Above, 0, 0.5f},
        {-0.5f, 0, 0.5f},
        {0, -Below, 0.5f},
        {0, -0.5f, 0.5f},
        {0, -Above, 0.5f},
        {0, 0.5f, 0.5f},
    };
    const PackedNormal Expected[] = {
        {16383, 0},
        {16384, 0},
        {16384, 0},
        {-16384, 0},
        {0, -16383},
        {0, -16384},
        {0, -16384},
        {0, 16384},
    };
    static_assert(std::size(Normals) == std::size(Expected));
    CheckOctahedralNormalStrides<VT_FLOAT32>(Normals, Expected, static_cast<Uint32>(std::size(Normals)));
}

// Compare two complete conversion blocks and a tail with encoding a full float3 stream.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalConversion)
{
    CheckConvertedNormals<VT_FLOAT32>(1, false);
    CheckConvertedNormals<VT_FLOAT32>(2, false);
    CheckConvertedNormals<VT_FLOAT32>(4, false);
    CheckConvertedNormals<VT_INT8>(3, false);
    CheckConvertedNormals<VT_INT16>(2, false);
    CheckConvertedNormals<VT_INT16>(3, false);
    CheckConvertedNormals<VT_INT16>(4, true);
    CheckConvertedNormals<VT_INT32>(3, false);
    CheckConvertedNormals<VT_UINT8>(3, true);
    CheckConvertedNormals<VT_UINT16>(3, true);
    CheckConvertedNormals<VT_UINT32>(3, false);
}

// Copy interleaved SNORM16 pairs verbatim, including both encodings of -1 and the zero sentinel.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalCopy)
{
    const Int16  Normals[][3] = {{-32768, 12345, 1}, {-32767, -32767, 2}};
    PackedNormal Packed[2]{};
    ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Normals, VT_INT16, 2, sizeof(Normals[0]),
                                                             Packed, VT_INT16, 2, sizeof(PackedNormal), 2, true, true}));
    EXPECT_EQ(Packed[0], (PackedNormal{-32768, 12345}));
    EXPECT_EQ(Packed[1], (PackedNormal{-32767, -32767}));
}

// Invalid layouts must leave the output untouched. Empty streams need no storage.
TEST(Tools_GLTFVertexDataConverter, OctahedralNormalValidation)
{
    const float3       Normal{0, 0, 1};
    const PackedNormal Sentinel{42, 17};
    PackedNormal       Packed = Sentinel;

    // clang-format off
    const VertexDataConverter::WriteAttribs Invalid[] = {
        // Source, type, components, stride, destination, type, components, stride, count, source/destination normalization.
        {nullptr, VT_FLOAT32, 3, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 12, nullptr, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 11, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_INT16,  2, 3, 1, false, true},
        {&Normal, VT_FLOAT32, 0, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 4, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_INT8,    5, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_INT16,  1, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_INT16,  2, 4, 1, false, false},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_UINT16, 2, 4, 1, false, true},
        {&Normal, VT_INT16,   2,  3, &Packed, VT_INT16,  2, 4, 1, true,  true},
        {&Normal, VT_UINT8,   3,  2, &Packed, VT_INT16,  2, 4, 1, true,  true},
        {&Normal, VT_FLOAT16, 3, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
    };
    // clang-format on

    for (size_t i = 0; i < std::size(Invalid); ++i)
    {
        SCOPED_TRACE(i);
        EXPECT_FALSE(VertexDataConverter::WriteOctahedralNormals(Invalid[i]));
        EXPECT_EQ(Packed, Sentinel);
    }

    EXPECT_TRUE(VertexDataConverter::WriteOctahedralNormals({nullptr, VT_FLOAT32, 3, 0, nullptr, VT_INT16, 2, 0, 0, false, true}));
}
