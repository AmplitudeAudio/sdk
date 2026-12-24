// Copyright (c) 2026-present Sparky Studios. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#ifndef _AM_IMPLEMENTATION_AMBISONICS_SPHERE_QUADRATURE_H
#define _AM_IMPLEMENTATION_AMBISONICS_SPHERE_QUADRATURE_H

#include <array>
#include <vector>

#include <SparkyStudios/Audio/Amplitude/Core/Common.h>

namespace SparkyStudios::Audio::Amplitude
{
    /**
     * @brief A direction on the unit sphere and its share of the sphere's area. The weights of a set sum to 1.
     */
    struct SpherePoint
    {
        AmReal64 x;
        AmReal64 y;
        AmReal64 z;
        AmReal64 weight;
    };

    /**
     * @brief The 26-point octahedral rule: the 6 face centres, 12 edge midpoints and 8 corners of a cube.
     *
     * Integrates polynomials up to degree 7 exactly.
     */
    std::array<SpherePoint, 26> MakeOctahedralSphereRule();

    /**
     * @brief The Gauss-Legendre product rule: @p rings rings of 2 * @p rings evenly spaced points.
     *
     * Integrates polynomials up to degree 2 * @p rings - 1 exactly.
     */
    std::vector<SpherePoint> MakeProductSphereRule(AmUInt32 rings);
} // namespace SparkyStudios::Audio::Amplitude

#endif // _AM_IMPLEMENTATION_AMBISONICS_SPHERE_QUADRATURE_H
