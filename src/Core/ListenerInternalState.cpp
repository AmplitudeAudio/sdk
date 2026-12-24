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

#include <Core/ListenerInternalState.h>

namespace SparkyStudios::Audio::Amplitude
{
    ListenerInternalState::ListenerInternalState()
        : _id(kAmInvalidObjectId)
        , _location()
        , _orientation(Orientation::Zero())
        , _lastLocation()
        , _velocity()
        , _directivity(0.0f)
        , _directivitySharpness(1.0f)
        , _inverseMatrix(kMatrix4Identity)
        , _playingSoundList(&ChannelInternalState::listener_node)
    {}

    void ListenerInternalState::Reset()
    {
        _id = kAmInvalidObjectId;
        _location = kVector3Zero;
        _orientation = Orientation::Zero();
        _lastLocation = kVector3Zero;
        _velocity = kVector3Zero;
        _directivity = 0.0f;
        _directivitySharpness = 1.0f;
        _inverseMatrix = kMatrix4Identity;
    }

    void ListenerInternalState::CopyFrom(const ListenerInternalState* other)
    {
        _isCopy = true;

        if (other == nullptr)
        {
            _id = kAmInvalidObjectId;
            return;
        }

        _id = other->_id;
        _location = other->_location;
        _orientation = other->_orientation;
        _lastLocation = other->_lastLocation;
        _velocity = other->_velocity;
        _directivity = other->_directivity;
        _directivitySharpness = other->_directivitySharpness;
        _inverseMatrix = other->_inverseMatrix;
    }

    void ListenerInternalState::SetLocation(const AmVector3& location)
    {
        _lastLocation = _location;
        _location = location;
    }

    void ListenerInternalState::SetDirectivity(AmReal32 directivity, AmReal32 sharpness)
    {
        _directivity = directivity;
        _directivitySharpness = sharpness;
    }

    void ListenerInternalState::Update()
    {
        _velocity = Sub(_location, _lastLocation);
        _inverseMatrix = _orientation.GetLookAtMatrix(_location);
    }
} // namespace SparkyStudios::Audio::Amplitude
