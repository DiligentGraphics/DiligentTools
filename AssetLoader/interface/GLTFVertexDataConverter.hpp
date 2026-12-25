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

#include "GraphicsAccessories.hpp"

namespace Diligent
{

namespace GLTF
{

class VertexDataConverter final
{
public:
    struct WriteAttribs
    {
        const void* pSrc             = nullptr;
        VALUE_TYPE  SrcType          = VT_UNDEFINED;
        Uint32      NumSrcComponents = 0;
        Uint32      SrcElementStride = 0;

        void*      pDst             = nullptr;
        VALUE_TYPE DstType          = VT_UNDEFINED;
        Uint32     NumDstComponents = 0;
        Uint32     DstElementStride = 0;

        Uint32 NumElements = 0;

        /// Decode 8- or 16-bit source integers as UNORM or SNORM when writing
        /// floating-point or normalized destinations.
        bool SrcNormalized = false;

        /// Encode 8- or 16-bit destination integers as UNORM or SNORM.
        /// Ignored for floating-point and 32-bit integer destinations.
        /// Raw integer destinations use an unscaled numeric cast.
        bool DstNormalized = false;
    };

    /// Returns the effective normalization flag for vertex conversion and fetch.
    static bool ResolveNormalization(VALUE_TYPE Type, bool IsNormalized);

    /// Returns whether Write supports the source and destination component types.
    /// INT8/16/32, UINT8/16/32, and FLOAT32 can be converted to each other.
    /// FLOAT16 supports only exact FLOAT16 copies. Other types are unsupported.
    /// This checks type support only; data pointers, counts, and strides are
    /// validated by Write.
    static bool IsConversionSupported(VALUE_TYPE SrcType, VALUE_TYPE DstType);

    /// Writes supported attribute data, preserving unused destination components
    /// and padding. FLOAT16 copies preserve the source bits and ignore both normalization flags.
    /// For raw integer destinations, floating-point values must fit after truncation.
    /// Normalized writes clamp to [0, 1] or [-1, 1] and round to the nearest
    /// representable value, with ties rounded away from zero. Matching normalized
    /// formats preserve the original bits, including both encodings of -1.
    /// Returns false for unsupported type pairs or invalid data parameters.
    static bool Write(const WriteAttribs& Attribs);

    /// Encodes normals as octahedral SNORM16 pairs. Already encoded SNORM16 pairs are copied verbatim.
    /// Other inputs accept 1 to 4 components of any type convertible to FLOAT32 by Write.
    /// Missing XYZ components default to zero and the fourth component is ignored.
    /// The destination must have DstType = VT_INT16, NumDstComponents = 2 and DstNormalized = true.
    /// Input normals need not be unit length. Zero and nonfinite normals are stored as
    /// (-32767, -32767). After normalized vertex fetch, decode (-1, -1) as a zero vector.
    /// Returns false for unsupported formats or invalid buffer parameters.
    static bool WriteOctahedralNormals(const WriteAttribs& Attribs);

    struct WriteDefaultAttribs
    {
        const void* pDefaultValue    = nullptr;
        void*       pDst             = nullptr;
        VALUE_TYPE  DstType          = VT_UNDEFINED;
        Uint32      NumDstComponents = 0;
        Uint32      DstElementStride = 0;
        Uint32      NumElements      = 0;
    };

    static bool WriteDefault(const WriteDefaultAttribs& Attribs);
};

} // namespace GLTF

} // namespace Diligent
