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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Ambisonics/SphereQuadrature.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, ambisonics_decoder, sphere_rules_are_exact)
    {
    public:
        void Run() override
        {
            const auto octahedral = MakeOctahedralSphereRule();
            CheckExact(octahedral, 7);

            for (const AmUInt32 rings : { 1u, 2u, 5u, 30u })
            {
                const auto product = MakeProductSphereRule(rings);
                AM_EXPECT_EQ(static_cast<std::size_t>(2 * rings * rings), product.size());
                CheckExact(product, static_cast<int>(AM_MIN(2 * rings - 1, 15u)));
            }
        }

    private:
        /// Checks every monomial up to @p degree against its mean over the sphere.
        template<typename Points>
        void CheckExact(const Points& points, int degree)
        {
            for (const SpherePoint& p : points)
                AM_EXPECT(std::abs(p.x * p.x + p.y * p.y + p.z * p.z - 1.0) < 1e-12);

            for (int a = 0; a <= degree; ++a)
                for (int b = 0; a + b <= degree; ++b)
                    for (int c = 0; a + b + c <= degree; ++c)
                    {
                        AmReal64 mean = 0.0;
                        for (const SpherePoint& p : points)
                            mean += p.weight * std::pow(p.x, a) * std::pow(p.y, b) * std::pow(p.z, c);

                        AM_EXPECT(std::abs(mean - Expected(a, b, c)) < 1e-12);
                    }
        }

        /// Mean of x^a y^b z^c over the unit sphere: (a-1)!! (b-1)!! (c-1)!! / (a+b+c+1)!! when all are even, else 0.
        static AmReal64 Expected(int a, int b, int c)
        {
            if (a % 2 != 0 || b % 2 != 0 || c % 2 != 0)
                return 0.0;

            const auto doubleFactorial = [](int n)
            {
                AmReal64 result = 1.0;
                for (; n > 1; n -= 2)
                    result *= n;
                return result;
            };

            return doubleFactorial(a - 1) * doubleFactorial(b - 1) * doubleFactorial(c - 1) / doubleFactorial(a + b + c + 1);
        }
    };

    AM_REGISTER_TEST(ambisonics_decoder, sphere_rules_are_exact);
} // namespace SparkyStudios::Audio::Amplitude::Tests
