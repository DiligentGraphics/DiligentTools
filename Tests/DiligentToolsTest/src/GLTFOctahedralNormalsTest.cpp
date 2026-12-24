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
void TestOctahedralNormalStrides()
{
    using Src = typename VALUE_TYPE2CType<SrcType>::CType;

    constexpr Src      Max          = SrcType == VT_FLOAT32 ? Src{1} : std::numeric_limits<Src>::max();
    constexpr Src      Min          = SrcType == VT_FLOAT32 ? Src{-1} : std::numeric_limits<Src>::lowest();
    const Src          Normals[][3] = {{1, -2, 3}, {Min, Max, 0}, {0, 0, Min}, {Max, Min, Min}, {0, 0, 0}};
    const PackedNormal Packed[]     = {{5461, -10922}, {-16384, 16384}, {32767, 32767}, {21845, -21845}, {-32767, -32767}};
    constexpr Uint32   Count        = std::size(Normals);
    static_assert(Count == std::size(Packed));

    for (const Uint32 SrcStride : {Uint32{sizeof(Normals[0])}, 16u})
    {
        for (const Uint32 DstStride : {4u, 9u})
        {
            SCOPED_TRACE(SrcStride);
            SCOPED_TRACE(DstStride);
            std::vector<Uint8> Input(1 + (Count - 1) * SrcStride + sizeof(Normals[0]), 0xCD);
            std::vector<Uint8> Output(3 + Count * DstStride + 8, 0xA5);
            std::vector<Uint8> Expected = Output;
            for (Uint32 i = 0; i < Count; ++i)
            {
                std::memcpy(Input.data() + 1 + i * SrcStride, Normals[i], sizeof(Normals[i]));
                std::memcpy(Expected.data() + 3 + i * DstStride, &Packed[i], sizeof(Packed[i]));
            }

            ASSERT_TRUE(VertexDataConverter::WriteOctahedralNormals({Input.data() + 1, SrcType, 3, SrcStride,
                                                                     Output.data() + 3, VT_INT16, 2, DstStride,
                                                                     Count, SrcType != VT_FLOAT32, true}));
            EXPECT_EQ(Output, Expected);
        }
    }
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
                                                             std::size(Normals), false, true}));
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
        {&Normal, VT_FLOAT32, 2, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_INT16,  1, 4, 1, false, true},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_INT16,  2, 4, 1, false, false},
        {&Normal, VT_FLOAT32, 3, 12, &Packed, VT_UINT16, 2, 4, 1, false, true},
        {&Normal, VT_INT8,    3, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_INT16,   3, 12, &Packed, VT_INT16,  2, 4, 1, false, true},
        {&Normal, VT_UINT8,   3, 12, &Packed, VT_INT16,  2, 4, 1, true,  true},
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
