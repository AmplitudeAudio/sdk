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

#include <cmath>
#include <cstdlib>
#include <numbers>

#include <Ambisonics/SphereQuadrature.h>

namespace SparkyStudios::Audio::Amplitude
{
    std::array<SpherePoint, 26> MakeOctahedralSphereRule()
    {
        // The points of {-1, 0, 1}^3 other than the origin, projected on the sphere. Requiring the even moments of degree
        // 2, 4 and 6 to be exact leaves one weight per kind of point.
        constexpr AmReal64 kWeights[] = { 1.0 / 21.0, 4.0 / 105.0, 9.0 / 280.0 };

        std::array<SpherePoint, 26> points{};
        std::size_t count = 0;

        for (AmInt32 x = -1; x <= 1; ++x)
            for (AmInt32 y = -1; y <= 1; ++y)
                for (AmInt32 z = -1; z <= 1; ++z)
                {
                    const AmInt32 axes = std::abs(x) + std::abs(y) + std::abs(z);
                    if (axes == 0)
                        continue;

                    const AmReal64 scale = 1.0 / std::sqrt(static_cast<AmReal64>(axes));
                    points[count++] = { x * scale, y * scale, z * scale, kWeights[axes - 1] };
                }

        return points;
    }

    std::vector<SpherePoint> MakeProductSphereRule(AmUInt32 rings)
    {
        constexpr AmReal64 kPi = std::numbers::pi;
        constexpr AmUInt32 kMaxIterations = 100;

        std::vector<SpherePoint> points;
        points.reserve(static_cast<std::size_t>(rings) * rings * 2);

        const AmReal64 n = rings;
        for (AmUInt32 ring = 0; ring < rings; ++ring)
        {
            // Newton's method on the Legendre polynomial of degree n, from the usual estimate of its root.
            AmReal64 z = std::cos(kPi * (ring + 0.75) / (n + 0.5));
            AmReal64 derivative = 1.0;
            for (AmUInt32 iteration = 0; iteration < kMaxIterations; ++iteration)
            {
                AmReal64 previous = 1.0;
                AmReal64 value = z;
                for (AmUInt32 degree = 2; degree <= rings; ++degree)
                {
                    const AmReal64 next = ((2.0 * degree - 1.0) * z * value - (degree - 1.0) * previous) / degree;
                    previous = value;
                    value = next;
                }

                derivative = n * (z * value - previous) / (z * z - 1.0);
                const AmReal64 step = value / derivative;
                z -= step;

                if (std::abs(step) < 1e-15)
                    break;
            }

            // The ring's Gauss weight over [-1, 1] is 2 / ((1 - z²) P'(z)²): half of it, shared by the 2n points.
            const AmReal64 radius = std::sqrt(1.0 - z * z);
            const AmReal64 weight = 1.0 / ((1.0 - z * z) * derivative * derivative * 2.0 * n);

            // Offset by half a step, so that the grid is symmetric and no point sits on the front/back seam.
            for (AmUInt32 i = 0; i < 2 * rings; ++i)
            {
                const AmReal64 azimuth = kPi * (i + 0.5) / n;
                points.push_back({ radius * std::cos(azimuth), radius * std::sin(azimuth), z, weight });
            }
        }

        return points;
    }
} // namespace SparkyStudios::Audio::Amplitude
