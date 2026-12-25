// Copyright (c) 2021-present Sparky Studios. All rights reserved.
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

#include <SparkyStudios/Audio/Amplitude/Amplitude.h>

#include <Core/EntityInternalState.h>

#include "ComponentTestCase.h"
#include "TestRegistry.h"

using namespace SparkyStudios::Audio::Amplitude;

namespace SparkyStudios::Audio::Amplitude::Tests
{
    AM_TEST_CASE(ComponentTestCase, core_entity, handles_location_changes)
    {
    public:
        void Run() override
        {
            EntityInternalState state;
            state.SetId(1);

            fplutil::intrusive_list entity_list(&EntityInternalState::node);
            entity_list.push_back(state);

            // Test state directly
            const AmVector3 location = { 10, 20, 30 };
            state.SetLocation(location);

            AM_EXPECT_EQ(state.GetLocation(), location);

            // It was not anywhere before.
            state.Update(20.0);
            AM_EXPECT_EQ(state.GetVelocity(), kVector3Zero);

            // Test with wrapper
            Entity wrapper(&state);
            AM_EXPECT_EQ(wrapper.GetState(), &state);

            const auto lastWrapperLocation = state.GetLocation();
            const auto wrapperLocation = AmVector3{ 100, 200, 300 };
            wrapper.SetLocation(wrapperLocation);

            AM_EXPECT_EQ(wrapper.GetLocation(), wrapperLocation);
            AM_EXPECT_EQ(wrapper.GetLocation(), state.GetLocation());

            // In units per second: a frame of 20 ms is a fiftieth of one.
            wrapper.Update(20.0);
            const auto wrapperVelocity = Scale(Sub(wrapperLocation, lastWrapperLocation), 50.0f);
            AM_EXPECT(Length(Sub(wrapper.GetVelocity(), wrapperVelocity)) < 1e-2f);

            // No time elapsed: there is nothing to measure.
            wrapper.Update(0.0);
            AM_EXPECT(Length(Sub(wrapper.GetVelocity(), wrapperVelocity)) < 1e-2f);

            // It stopped, and setting the same location again is not a movement.
            wrapper.SetLocation(wrapperLocation);
            wrapper.Update(20.0);
            AM_EXPECT_EQ(wrapper.GetVelocity(), kVector3Zero);
        }
    };

    AM_REGISTER_TEST(core_entity, handles_location_changes);
} // namespace SparkyStudios::Audio::Amplitude::Tests
