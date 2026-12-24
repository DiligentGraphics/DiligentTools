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

#include "TestingEnvironment.hpp"
#include "gtest/gtest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using namespace Diligent;
using namespace Diligent::Testing;

namespace
{

template <typename ValueType>
ValueType ReadValue(const std::vector<Uint8>& Data, size_t Offset)
{
    ValueType Value{};
    EXPECT_LE(Offset + sizeof(ValueType), Data.size());
    if (Offset + sizeof(ValueType) <= Data.size())
        std::memcpy(&Value, Data.data() + Offset, sizeof(ValueType));
    return Value;
}

template <typename ValueType>
void WriteValue(std::vector<Uint8>& Data, size_t Offset, ValueType Value)
{
    ASSERT_LE(Offset + sizeof(ValueType), Data.size());
    if (Offset + sizeof(ValueType) <= Data.size())
        std::memcpy(Data.data() + Offset, &Value, sizeof(ValueType));
}

template <typename ValueType>
ValueType MakeSourceValue(Uint32 Element, Uint32 Component)
{
    return static_cast<ValueType>(1 + Element * 3 + Component);
}

template <>
Float32 MakeSourceValue<Float32>(Uint32 Element, Uint32 Component)
{
    return 0.25f * static_cast<Float32>(1 + Element * 3 + Component);
}

template <typename ValueType>
ValueType MakeDefaultValue(Uint32 Component)
{
    return static_cast<ValueType>(Component + 7);
}

template <>
Float32 MakeDefaultValue<Float32>(Uint32 Component)
{
    return 0.25f * static_cast<Float32>(Component + 1);
}

template <typename ValueType>
void ExpectValueEq(ValueType Actual, ValueType Expected)
{
    EXPECT_EQ(Actual, Expected);
}

void ExpectValueEq(Float32 Actual, Float32 Expected)
{
    EXPECT_NEAR(Actual, Expected, 1e-6f);
}

template <typename ValueType>
void ExpectBytesUnchanged(const std::vector<Uint8>& Data, size_t Offset, size_t Size, Uint8 Sentinel)
{
    ASSERT_LE(Offset + Size, Data.size());
    for (size_t Byte = 0; Byte < Size && Offset + Byte < Data.size(); ++Byte)
        EXPECT_EQ(Data[Offset + Byte], Sentinel);
}

template <typename DstType, bool Normalize, typename SrcType>
DstType ExpectedConvert(SrcType Src)
{
    return static_cast<DstType>(Src);
}

template <>
Float32 ExpectedConvert<Float32, true, Int8>(Int8 Src)
{
    return std::max(static_cast<Float32>(Src), -127.f) / 127.f;
}

template <>
Float32 ExpectedConvert<Float32, true, Uint8>(Uint8 Src)
{
    return static_cast<Float32>(Src) / 255.f;
}

template <>
Float32 ExpectedConvert<Float32, true, Int16>(Int16 Src)
{
    return std::max(static_cast<Float32>(Src), -32767.f) / 32767.f;
}

template <>
Float32 ExpectedConvert<Float32, true, Uint16>(Uint16 Src)
{
    return static_cast<Float32>(Src) / 65535.f;
}

template <VALUE_TYPE SrcValueType, VALUE_TYPE DstValueType, bool IsNormalized>
void TestWriteTypePair(Uint32 NumSrcComponents = 3, Uint32 NumDstComponents = 4)
{
    using SrcType = typename VALUE_TYPE2CType<SrcValueType>::CType;
    using DstType = typename VALUE_TYPE2CType<DstValueType>::CType;

    constexpr Uint32 NumElements = 2;
    constexpr Uint8  Sentinel    = 0xA5;

    const Uint32 NumComponentsToCopy = std::min(NumSrcComponents, NumDstComponents);

    const Uint32 SrcStride = sizeof(SrcType) * NumSrcComponents + 5;
    const Uint32 DstStride = sizeof(DstType) * NumDstComponents + 7;

    std::vector<Uint8> SrcData(size_t{NumElements} * SrcStride, 0xCD);
    for (Uint32 Elem = 0; Elem < NumElements; ++Elem)
    {
        for (Uint32 Cmp = 0; Cmp < NumSrcComponents; ++Cmp)
            WriteValue(SrcData, size_t{Elem} * SrcStride + size_t{Cmp} * sizeof(SrcType), MakeSourceValue<SrcType>(Elem, Cmp));
    }

    std::vector<Uint8> DstData(size_t{NumElements} * DstStride, Sentinel);

    EXPECT_TRUE(GLTF::VertexDataConverter::IsConversionSupported(SrcValueType, DstValueType));
    const bool Written = GLTF::VertexDataConverter::Write({
        SrcData.data(),
        SrcValueType,
        NumSrcComponents,
        SrcStride,
        DstData.data(),
        DstValueType,
        NumDstComponents,
        DstStride,
        NumElements,
        IsNormalized,
    });
    ASSERT_TRUE(Written);

    for (Uint32 Elem = 0; Elem < NumElements; ++Elem)
    {
        const size_t DstElemOffset = size_t{Elem} * DstStride;
        for (Uint32 Cmp = 0; Cmp < NumComponentsToCopy; ++Cmp)
        {
            const SrcType SrcValue = MakeSourceValue<SrcType>(Elem, Cmp);
            const DstType Expected = ExpectedConvert<DstType, IsNormalized>(SrcValue);
            const DstType Actual   = ReadValue<DstType>(DstData, DstElemOffset + size_t{Cmp} * sizeof(DstType));
            ExpectValueEq(Actual, Expected);
        }

        if (NumDstComponents > NumComponentsToCopy)
        {
            ExpectBytesUnchanged<DstType>(DstData,
                                          DstElemOffset + size_t{NumComponentsToCopy} * sizeof(DstType),
                                          size_t{NumDstComponents - NumComponentsToCopy} * sizeof(DstType),
                                          Sentinel);
        }
        ExpectBytesUnchanged<DstType>(DstData,
                                      DstElemOffset + size_t{NumDstComponents} * sizeof(DstType),
                                      DstStride - size_t{NumDstComponents} * sizeof(DstType),
                                      Sentinel);
    }
}

template <VALUE_TYPE SrcValueType, bool IsNormalized>
void TestWriteAllDestinationsForSource(Uint32 NumSrcComponents, Uint32 NumDstComponents)
{
    TestWriteTypePair<SrcValueType, VT_INT8, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteTypePair<SrcValueType, VT_INT16, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteTypePair<SrcValueType, VT_INT32, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteTypePair<SrcValueType, VT_UINT8, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteTypePair<SrcValueType, VT_UINT16, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteTypePair<SrcValueType, VT_UINT32, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteTypePair<SrcValueType, VT_FLOAT32, IsNormalized>(NumSrcComponents, NumDstComponents);
}

template <bool IsNormalized>
void TestWriteAllSupportedTypePairs(Uint32 NumSrcComponents, Uint32 NumDstComponents)
{
    TestWriteAllDestinationsForSource<VT_INT8, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteAllDestinationsForSource<VT_INT16, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteAllDestinationsForSource<VT_INT32, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteAllDestinationsForSource<VT_UINT8, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteAllDestinationsForSource<VT_UINT16, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteAllDestinationsForSource<VT_UINT32, IsNormalized>(NumSrcComponents, NumDstComponents);
    TestWriteAllDestinationsForSource<VT_FLOAT32, IsNormalized>(NumSrcComponents, NumDstComponents);
}

template <VALUE_TYPE DstValueType>
void TestWriteDefaultType()
{
    using DstType = typename VALUE_TYPE2CType<DstValueType>::CType;

    constexpr Uint32 NumElements      = 3;
    constexpr Uint32 NumDstComponents = 3;
    constexpr Uint8  Sentinel         = 0x5A;

    const Uint32 DstStride = sizeof(DstType) * NumDstComponents + 9;

    std::array<DstType, NumDstComponents> DefaultValue{};
    for (Uint32 Cmp = 0; Cmp < NumDstComponents; ++Cmp)
        DefaultValue[Cmp] = MakeDefaultValue<DstType>(Cmp);

    std::vector<Uint8> DstData(size_t{NumElements} * DstStride, Sentinel);

    const bool Written = GLTF::VertexDataConverter::WriteDefault({
        DefaultValue.data(),
        DstData.data(),
        DstValueType,
        NumDstComponents,
        DstStride,
        NumElements,
    });
    ASSERT_TRUE(Written);

    for (Uint32 Elem = 0; Elem < NumElements; ++Elem)
    {
        const size_t DstElemOffset = size_t{Elem} * DstStride;
        for (Uint32 Cmp = 0; Cmp < NumDstComponents; ++Cmp)
        {
            const DstType Actual = ReadValue<DstType>(DstData, DstElemOffset + size_t{Cmp} * sizeof(DstType));
            ExpectValueEq(Actual, DefaultValue[Cmp]);
        }

        ExpectBytesUnchanged<DstType>(DstData,
                                      DstElemOffset + size_t{NumDstComponents} * sizeof(DstType),
                                      DstStride - size_t{NumDstComponents} * sizeof(DstType),
                                      Sentinel);
    }
}

template <VALUE_TYPE SrcType, VALUE_TYPE DstType>
void TestNormalizedWrite(const std::vector<typename VALUE_TYPE2CType<SrcType>::CType>& Src,
                         const std::vector<typename VALUE_TYPE2CType<DstType>::CType>& Expected,
                         bool                                                          SrcNormalized = false)
{
    using Dst = typename VALUE_TYPE2CType<DstType>::CType;

    ASSERT_TRUE(GLTF::VertexDataConverter::IsConversionSupported(SrcType, DstType));
    std::vector<Dst> Actual(Src.size());
    ASSERT_TRUE(GLTF::VertexDataConverter::Write({Src.data(), SrcType, 1, sizeof(Src[0]),
                                                  Actual.data(), DstType, 1, sizeof(Dst),
                                                  static_cast<Uint32>(Src.size()), SrcNormalized, true}));
    EXPECT_EQ(Actual, Expected);
}

// Compare the entire destination with single-vertex writes, including untouched alpha, padding and guard bytes.
void TestPackedVertexStream(VALUE_TYPE DstType,
                            Uint32     Components,
                            Uint32     Count,
                            Uint32     SrcStride,
                            Uint32     DstStride,
                            Uint32     SrcOffset = 1,
                            Uint32     DstOffset = 3)
{
    SCOPED_TRACE(::testing::Message() << "Count " << Count << ", strides " << SrcStride << "/" << DstStride
                                      << ", offsets " << SrcOffset << "/" << DstOffset);

    constexpr float Values[] = {-2.f, -1.f, -0.5f, -0.125f, 0.f, 0.25f, 0.5f, 0.75f, 1.f, 1.5f, 0.001f};

    // End the packed source at the allocation boundary so ASan detects overreads.
    std::vector<Uint8> Src(SrcOffset + Count * SrcStride, 0xCD);
    std::vector<Uint8> Actual(DstOffset + Count * DstStride + 16);
    for (size_t i = 0; i < Actual.size(); ++i)
    {
        Actual[i] = static_cast<Uint8>(i + 1);
    }

    std::vector<Uint8> Expected = Actual;
    for (Uint32 i = 0; i < Count; ++i)
    {
        const size_t Offset = SrcOffset + i * SrcStride;
        for (Uint32 c = 0; c < Components; ++c)
        {
            WriteValue(Src, Offset + c * sizeof(float), Values[(i * Components + c) % std::size(Values)]);
        }
        ASSERT_TRUE(GLTF::VertexDataConverter::Write({Src.data() + Offset, VT_FLOAT32, Components, SrcStride,
                                                      Expected.data() + DstOffset + i * DstStride, DstType, 4, DstStride,
                                                      1, false, true}));
    }

    ASSERT_TRUE(GLTF::VertexDataConverter::Write({Src.data() + SrcOffset, VT_FLOAT32, Components, SrcStride,
                                                  Actual.data() + DstOffset, DstType, 4, DstStride,
                                                  Count, false, true}));
    EXPECT_EQ(Actual, Expected);
}

template <VALUE_TYPE DstType>
void TestPackedFloat4(const std::array<float, 16>&                                     Src,
                      bool                                                             Normalized,
                      const std::array<typename VALUE_TYPE2CType<DstType>::CType, 16>& Expected)
{
    using Dst = typename VALUE_TYPE2CType<DstType>::CType;

    std::array<Dst, 16> Actual{};
    ASSERT_TRUE(GLTF::VertexDataConverter::Write({Src.data(), VT_FLOAT32, 4, 4 * sizeof(float),
                                                  Actual.data(), DstType, 4, 4 * sizeof(Dst),
                                                  4, false, Normalized}));
    EXPECT_EQ(Actual, Expected);
}

} // namespace

TEST(Tools_GLTFVertexDataConverter, WritesEverySupportedTypePair)
{
    TestWriteAllSupportedTypePairs<false>(3, 4);
}

TEST(Tools_GLTFVertexDataConverter, WritesEverySupportedNormalizedTypePair)
{
    TestWriteAllSupportedTypePairs<true>(3, 4);
}

TEST(Tools_GLTFVertexDataConverter, WritesEverySupportedTypePairWhenSourceHasMoreComponents)
{
    TestWriteAllSupportedTypePairs<false>(4, 3);
}

TEST(Tools_GLTFVertexDataConverter, WritesEverySupportedNormalizedTypePairWhenSourceHasMoreComponents)
{
    TestWriteAllSupportedTypePairs<true>(4, 3);
}

// Check saturation and halfway rounding at both destination widths.
TEST(Tools_GLTFVertexDataConverter, PacksNormalizedFloats)
{
    const std::vector<float> Values{-2.f, -1.f, -0.5f, 0.f, 0.5f, 1.f, 2.f};
    TestNormalizedWrite<VT_FLOAT32, VT_INT8>(Values, {-127, -127, -64, 0, 64, 127, 127});
    TestNormalizedWrite<VT_FLOAT32, VT_INT16>(Values, {-32767, -32767, -16384, 0, 16384, 32767, 32767});
    TestNormalizedWrite<VT_FLOAT32, VT_UINT8>(Values, {0, 0, 0, 0, 128, 255, 255});
    TestNormalizedWrite<VT_FLOAT32, VT_UINT16>(Values, {0, 0, 0, 0, 32768, 65535, 65535});
}

// Rescale normalized inputs across widths and signs. Matching formats preserve both SNORM encodings of -1.
TEST(Tools_GLTFVertexDataConverter, RescalesNormalizedIntegers)
{
    TestNormalizedWrite<VT_UINT16, VT_UINT8>({0, 128, 129, 32767, 32768, 65535}, {0, 0, 1, 127, 128, 255}, true);
    TestNormalizedWrite<VT_UINT8, VT_UINT16>({0, 1, 128, 255}, {0, 257, 32896, 65535}, true);
    TestNormalizedWrite<VT_INT8, VT_INT16>({-128, -127, 0, 64, 127}, {-32767, -32767, 0, 16513, 32767}, true);
    TestNormalizedWrite<VT_INT16, VT_INT8>({-32768, -32767, -16384, 16384, 32767}, {-127, -127, -64, 64, 127}, true);
    TestNormalizedWrite<VT_INT16, VT_UINT16>({-32768, -1, 0, 16336, 32767}, {0, 0, 0, 32672, 65535}, true);
    TestNormalizedWrite<VT_UINT16, VT_INT16>({0, 32768, 65535}, {0, 16384, 32767}, true);
    TestNormalizedWrite<VT_INT16, VT_INT16>({-32768, -32767, 32767}, {-32768, -32767, 32767}, true);
}

// Raw integer inputs carry numeric values, even when the component types match.
TEST(Tools_GLTFVertexDataConverter, DistinguishesRawAndNormalizedValues)
{
    TestNormalizedWrite<VT_INT16, VT_INT16>({-2, -1, 0, 1, 2}, {-32767, -32767, 0, 32767, 32767});
    TestNormalizedWrite<VT_UINT8, VT_UINT16>({0, 1, 255}, {0, 65535, 65535});

    const float        Joints[] = {0.f, 1.f, 42.f, 255.f};
    std::vector<Uint8> Packed(4);
    ASSERT_TRUE(GLTF::VertexDataConverter::Write({Joints, VT_FLOAT32, 4, sizeof(Joints),
                                                  Packed.data(), VT_UINT8, 4, 4,
                                                  1}));
    EXPECT_EQ(Packed, (std::vector<Uint8>{0, 1, 42, 255}));
}

// Ignoring the destination flag must preserve source decoding, half bits, and raw integer casts.
TEST(Tools_GLTFVertexDataConverter, IgnoresUnsupportedDestinationNormalization)
{
    TestNormalizedWrite<VT_UINT8, VT_FLOAT32>({0, 255}, {0.f, 1.f}, true);
    TestNormalizedWrite<VT_FLOAT16, VT_FLOAT16>({0x8000, 0x7E01}, {0x8000, 0x7E01}, true);
    TestNormalizedWrite<VT_FLOAT32, VT_INT32>({-42.5f, 3.5f}, {-42, 3});
    TestNormalizedWrite<VT_FLOAT32, VT_UINT32>({0.5f, 42.5f}, {0, 42});
}

TEST(Tools_GLTFVertexDataConverter, CopiesFloat16BitsWithUnalignedStrides)
{
    EXPECT_TRUE(GLTF::VertexDataConverter::IsConversionSupported(VT_FLOAT16, VT_FLOAT16));

    // Include signed zero, subnormals, infinities, and distinct NaN payloads.
    constexpr std::array<Uint16, 12> SrcBits = {
        0x0000,
        0x8000,
        0x0001,
        0x3C00,
        0x7C00,
        0xFC00,
        0x7E01,
        0x7D55,
        0xFE42,
        0x03FF,
        0x0400,
        0x7BFF,
    };
    constexpr Uint32 NumElements      = 3;
    constexpr Uint32 NumSrcComponents = 4;
    constexpr Uint32 SrcOffset        = 1;
    constexpr Uint32 DstOffset        = 3;
    constexpr Uint32 SrcStride        = NumSrcComponents * sizeof(Uint16) + 3;
    constexpr Uint8  Sentinel         = 0xA5;

    std::vector<Uint8> SrcData(SrcOffset + NumElements * SrcStride + 3, 0xCD);
    for (Uint32 Elem = 0; Elem < NumElements; ++Elem)
    {
        for (Uint32 Cmp = 0; Cmp < NumSrcComponents; ++Cmp)
            WriteValue(SrcData, SrcOffset + size_t{Elem} * SrcStride + Cmp * sizeof(Uint16), SrcBits[Elem * NumSrcComponents + Cmp]);
    }
    const auto OriginalSrcData = SrcData;

    for (const Uint32 NumDstComponents : {3u, 5u})
    {
        SCOPED_TRACE(NumDstComponents);
        const Uint32       DstStride = NumDstComponents * sizeof(Uint16) + 5;
        std::vector<Uint8> ExpectedData(DstOffset + NumElements * DstStride + 3, Sentinel);
        for (Uint32 Elem = 0; Elem < NumElements; ++Elem)
        {
            for (Uint32 Cmp = 0; Cmp < std::min(NumSrcComponents, NumDstComponents); ++Cmp)
                WriteValue(ExpectedData, DstOffset + size_t{Elem} * DstStride + Cmp * sizeof(Uint16), SrcBits[Elem * NumSrcComponents + Cmp]);
        }

        for (const bool IsNormalized : {false, true})
        {
            SCOPED_TRACE(IsNormalized);
            std::vector<Uint8> DstData(ExpectedData.size(), Sentinel);
            ASSERT_TRUE(GLTF::VertexDataConverter::Write({
                SrcData.data() + SrcOffset,
                VT_FLOAT16,
                NumSrcComponents,
                SrcStride,
                DstData.data() + DstOffset,
                VT_FLOAT16,
                NumDstComponents,
                DstStride,
                NumElements,
                IsNormalized,
            }));
            EXPECT_EQ(DstData, ExpectedData);
            EXPECT_EQ(SrcData, OriginalSrcData);
        }
    }
}

TEST(Tools_GLTFVertexDataConverter, RejectsFloat16ConversionsToAndFromOtherTypes)
{
    std::array<Uint8, 8> SrcData{};
    std::array<Uint8, 8> DstData{};
    DstData.fill(0xA5);
    const auto OriginalDstData = DstData;

    for (const VALUE_TYPE OtherType : {VT_INT8, VT_INT16, VT_INT32, VT_UINT8, VT_UINT16, VT_UINT32, VT_FLOAT32, VT_FLOAT64})
    {
        SCOPED_TRACE(OtherType);
        for (const bool HalfSource : {false, true})
        {
            SCOPED_TRACE(HalfSource);
            EXPECT_FALSE(GLTF::VertexDataConverter::IsConversionSupported(
                HalfSource ? VT_FLOAT16 : OtherType, HalfSource ? OtherType : VT_FLOAT16));
            TestingEnvironment::ErrorScope ExpectedErrors{"Unexpected vertex data conversion type"};
            EXPECT_FALSE(GLTF::VertexDataConverter::Write({
                SrcData.data(),
                HalfSource ? VT_FLOAT16 : OtherType,
                1,
                8,
                DstData.data(),
                HalfSource ? OtherType : VT_FLOAT16,
                1,
                8,
                1,
                false,
            }));
            EXPECT_EQ(DstData, OriginalDstData);
        }
    }
}

TEST(Tools_GLTFVertexDataConverter, Float16CopyValidatesAccessAndAllowsZeroElements)
{
    std::array<Uint16, 4> SrcData{};
    std::array<Uint16, 4> DstData{};
    DstData.fill(0xA5A5);
    const auto OriginalDstData = DstData;

    const GLTF::VertexDataConverter::WriteAttribs ValidAttribs{
        SrcData.data(),
        VT_FLOAT16,
        2,
        4,
        DstData.data(),
        VT_FLOAT16,
        2,
        4,
        2,
        false,
    };
    {
        auto Attribs = ValidAttribs;
        Attribs.pSrc = nullptr;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs = ValidAttribs;
        Attribs.pDst = nullptr;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.NumSrcComponents = 0;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.NumDstComponents = 0;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.SrcElementStride = 3;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.DstElementStride = 3;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    EXPECT_EQ(DstData, OriginalDstData);

    EXPECT_TRUE(GLTF::VertexDataConverter::Write({
        nullptr,
        VT_FLOAT16,
        0,
        0,
        nullptr,
        VT_FLOAT16,
        0,
        0,
        0,
        false,
    }));
}

TEST(Tools_GLTFVertexDataConverter, WriteDefaultSupportsEveryValueType)
{
    TestWriteDefaultType<VT_INT8>();
    TestWriteDefaultType<VT_INT16>();
    TestWriteDefaultType<VT_INT32>();
    TestWriteDefaultType<VT_UINT8>();
    TestWriteDefaultType<VT_UINT16>();
    TestWriteDefaultType<VT_UINT32>();
    TestWriteDefaultType<VT_FLOAT16>();
    TestWriteDefaultType<VT_FLOAT32>();
    TestWriteDefaultType<VT_FLOAT64>();
}

TEST(Tools_GLTFVertexDataConverter, WriteRejectsInvalidAttribs)
{
    constexpr Uint32 NumComponents = 3;
    constexpr Uint32 NumElements   = 2;
    constexpr Uint32 Stride        = sizeof(Float32) * NumComponents;

    std::array<Float32, NumComponents * NumElements> SrcData{};
    std::array<Float32, NumComponents * NumElements> DstData{};

    const GLTF::VertexDataConverter::WriteAttribs ValidAttribs{
        SrcData.data(),
        VT_FLOAT32,
        NumComponents,
        Stride,
        DstData.data(),
        VT_FLOAT32,
        NumComponents,
        Stride,
        NumElements,
        false,
    };

    {
        auto Attribs = ValidAttribs;
        Attribs.pSrc = nullptr;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs = ValidAttribs;
        Attribs.pDst = nullptr;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.NumSrcComponents = 0;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.NumDstComponents = 0;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.SrcElementStride = sizeof(Float32) * (NumComponents - 1);
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.DstElementStride = sizeof(Float32) * (NumComponents - 1);
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        TestingEnvironment::ErrorScope ExpectedErrors{"Unexpected vertex data conversion type"};

        auto Attribs    = ValidAttribs;
        Attribs.SrcType = VT_FLOAT16;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
    {
        TestingEnvironment::ErrorScope ExpectedErrors{"Unexpected vertex data conversion type"};

        auto Attribs    = ValidAttribs;
        Attribs.DstType = VT_FLOAT64;
        EXPECT_FALSE(GLTF::VertexDataConverter::Write(Attribs));
    }
}

TEST(Tools_GLTFVertexDataConverter, WriteDefaultRejectsInvalidAttribs)
{
    constexpr Uint32 NumComponents = 3;
    constexpr Uint32 NumElements   = 2;
    constexpr Uint32 Stride        = sizeof(Float32) * NumComponents;

    std::array<Float32, NumComponents>               DefaultValue{};
    std::array<Float32, NumComponents * NumElements> DstData{};

    const GLTF::VertexDataConverter::WriteDefaultAttribs ValidAttribs{
        DefaultValue.data(),
        DstData.data(),
        VT_FLOAT32,
        NumComponents,
        Stride,
        NumElements,
    };

    {
        auto Attribs          = ValidAttribs;
        Attribs.pDefaultValue = nullptr;
        EXPECT_FALSE(GLTF::VertexDataConverter::WriteDefault(Attribs));
    }
    {
        auto Attribs = ValidAttribs;
        Attribs.pDst = nullptr;
        EXPECT_FALSE(GLTF::VertexDataConverter::WriteDefault(Attribs));
    }
    {
        auto Attribs    = ValidAttribs;
        Attribs.DstType = VT_UNDEFINED;
        EXPECT_FALSE(GLTF::VertexDataConverter::WriteDefault(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.NumDstComponents = 0;
        EXPECT_FALSE(GLTF::VertexDataConverter::WriteDefault(Attribs));
    }
    {
        auto Attribs             = ValidAttribs;
        Attribs.DstElementStride = sizeof(Float32) * (NumComponents - 1);
        EXPECT_FALSE(GLTF::VertexDataConverter::WriteDefault(Attribs));
    }
}

// Exercise every block remainder and all combinations of source and destination alignment.
TEST(Tools_GLTFVertexDataConverter, PackedNormalizedVertexStreams)
{
    for (const VALUE_TYPE DstType : {VT_UINT8, VT_INT16})
    {
        SCOPED_TRACE(DstType);
        const Uint32 DstStride = 4 * GetValueSize(DstType);
        for (const Uint32 Components : {3u, 4u})
        {
            SCOPED_TRACE(Components);
            const Uint32 SrcStride = Components * sizeof(float);
            for (const Uint32 Count : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 15u, 16u, 17u, 31u, 32u, 33u, 257u})
            {
                TestPackedVertexStream(DstType, Components, Count, SrcStride, DstStride);
            }

            // Nine vertices cover multiple blocks and a scalar tail for both formats.
            for (Uint32 SrcOffset = 0; SrcOffset < 16; ++SrcOffset)
            {
                for (Uint32 DstOffset = 0; DstOffset < 16; ++DstOffset)
                {
                    TestPackedVertexStream(DstType, Components, 9, SrcStride, DstStride, SrcOffset, DstOffset);
                }
            }

            // Vary each stride independently. The fourth float of a 16-byte RGB record is padding.
            TestPackedVertexStream(DstType, Components, 9, SrcStride + 4, DstStride);
            TestPackedVertexStream(DstType, Components, 9, SrcStride, DstStride + 3);
            TestPackedVertexStream(DstType, Components, 9, SrcStride + 4, DstStride + 3);
        }
    }
}

// Full blocks of raw FLOAT4 data must be truncated without scaling or saturation.
TEST(Tools_GLTFVertexDataConverter, PackedRawVertexStreams)
{
    TestPackedFloat4<VT_UINT8>({0.f, 0.5f, 1.f, 2.f, 3.5f, 7.f, 15.f, 31.f, 42.f, 63.f, 64.f, 127.f, 128.f, 192.f, 254.f, 255.f},
                               false, {0, 0, 1, 2, 3, 7, 15, 31, 42, 63, 64, 127, 128, 192, 254, 255});
    TestPackedFloat4<VT_INT16>({-32768.f, -256.f, -42.5f, -1.f, -0.5f, 0.f, 0.5f, 1.f, 2.f, 42.5f, 127.f, 255.f, 256.f, 512.f, 1024.f, 32767.f},
                               false, {-32768, -256, -42, -1, 0, 0, 0, 1, 2, 42, 127, 255, 256, 512, 1024, 32767});
}

// Both formats have a rounding boundary at 0.5. NaNs map to the lower bound.
TEST(Tools_GLTFVertexDataConverter, PackedNormalizedRounding)
{
    const float     Below = std::nextafter(0.5f, 0.f);
    const float     Above = std::nextafter(0.5f, 1.f);
    constexpr float Inf   = std::numeric_limits<float>::infinity();
    constexpr float NaN   = std::numeric_limits<float>::quiet_NaN();
    constexpr float Max   = std::numeric_limits<float>::max();

    const std::array<float, 16> Values = {Below, 0.5f, Above, 0.f, -Below, -0.5f, -Above, -0.f, Inf, -Inf, NaN, -NaN, Max, -Max, 1.f, -1.f};
    TestPackedFloat4<VT_UINT8>(Values, true, {127, 128, 128, 0, 0, 0, 0, 0, 255, 0, 0, 0, 255, 0, 255, 0});
    TestPackedFloat4<VT_INT16>(Values, true, {16383, 16384, 16384, 0, -16383, -16384, -16384, 0, 32767, -32767, -32767, -32767, 32767, -32767, 32767, -32767});
}
