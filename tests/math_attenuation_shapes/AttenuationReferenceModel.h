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

#ifndef _AM_TESTS_ATTENUATION_REFERENCE_MODEL_H
#define _AM_TESTS_ATTENUATION_REFERENCE_MODEL_H

#include <algorithm>
#include <cmath>

/// What each attenuation shape is meant to do, written without any of the engine's vector, rotation, curve or shape code.
///
/// Every point is in the frame of the sound: x to its right, y forward, z up. Gain curves are linear, from 1 at the sound
/// to 0 at the maximum distance.
namespace AttenuationReference
{
    struct Point
    {
        double x, y, z;
    };

    struct Setup
    {
        double maxDistance;
        double maxAttenuationFactor;
    };

    inline double Norm(double x, double y, double z)
    {
        return std::sqrt(x * x + y * y + z * z);
    }

    inline double Norm(const Point& p)
    {
        return Norm(p.x, p.y, p.z);
    }

    /// The point, given in the frame of a sound turned by Rz(yaw) * Ry(pitch) * Rx(roll), as an offset in the world.
    inline Point ToWorld(const Point& p, double yaw, double pitch, double roll)
    {
        const Point rolled{ p.x, p.y * std::cos(roll) - p.z * std::sin(roll), p.y * std::sin(roll) + p.z * std::cos(roll) };
        const Point pitched{ rolled.x * std::cos(pitch) + rolled.z * std::sin(pitch), rolled.y,
                             -rolled.x * std::sin(pitch) + rolled.z * std::cos(pitch) };
        return { pitched.x * std::cos(yaw) - pitched.y * std::sin(yaw), pitched.x * std::sin(yaw) + pitched.y * std::cos(yaw), pitched.z };
    }

    inline double Curve(const Setup& setup, double distance)
    {
        return std::max(0.0, 1.0 - distance / setup.maxDistance);
    }

    /// Full gain at @c factor 1, the maximum attenuation at 0.
    inline double Blend(const Setup& setup, double factor)
    {
        return setup.maxAttenuationFactor + std::clamp(factor, 0.0, 1.0) * (1.0 - setup.maxAttenuationFactor);
    }

    inline double Sphere(const Setup& setup, const Point& p, double inner, double outer)
    {
        const double d = Norm(p);
        if (d >= setup.maxDistance)
            return 0.0;

        return Curve(setup, d) * Blend(setup, (outer - d) / (outer - inner));
    }

    struct BoxExtents
    {
        double width, height, depth; // half extents along x, z and y
    };

    inline double Box(const Setup& setup, const Point& p, const BoxExtents& inner, const BoxExtents& outer)
    {
        const double d = Norm(p);
        if (d >= setup.maxDistance)
            return 0.0;

        const double x = std::abs(p.x), y = std::abs(p.y), z = std::abs(p.z);
        double factor = 0.0;
        if (x <= inner.width && y <= inner.depth && z <= inner.height)
            factor = 1.0;
        else if (x <= outer.width && y <= outer.depth && z <= outer.height)
            // The distance to each pair of outer faces, relative to the thickness of the transition on that axis.
            factor = std::min(
                { (outer.width - x) / (outer.width - inner.width), (outer.depth - y) / (outer.depth - inner.depth),
                  (outer.height - z) / (outer.height - inner.height) });

        return Curve(setup, d) * Blend(setup, factor);
    }

    struct Cone
    {
        double radius, height; // apex at the sound, opening forward
    };

    inline double Radial(const Point& p)
    {
        return std::sqrt(p.x * p.x + p.z * p.z);
    }

    inline bool InCone(const Cone& cone, const Point& p)
    {
        return p.y >= 0.0 && p.y <= cone.height && Radial(p) <= p.y / cone.height * cone.radius;
    }

    /// Positive inside, negative outside.
    inline double ConeDistanceToEdge(const Cone& cone, const Point& p)
    {
        if (p.y < 0.0)
            return -Norm(p);

        if (p.y > cone.height)
        {
            const double axial = p.y - cone.height;
            return Radial(p) <= cone.radius ? -axial : -Norm(axial, Radial(p) - cone.radius, 0.0);
        }

        const double side = p.y / cone.height * cone.radius - Radial(p);
        return side >= 0.0 ? std::min(cone.height - p.y, side) : side;
    }

    inline double OrientedCone(const Setup& setup, const Point& p, const Cone& inner, const Cone& outer)
    {
        const double d = Norm(p);
        if (d >= setup.maxDistance)
            return 0.0;

        if (!InCone(outer, p))
            return Curve(setup, d) * setup.maxAttenuationFactor;

        double factor = 1.0;
        if (!InCone(inner, p))
        {
            const double in = ConeDistanceToEdge(inner, p);
            const double out = ConeDistanceToEdge(outer, p);
            factor = out / (std::abs(in) + out);
        }

        return Curve(setup, d) * Blend(setup, factor);
    }

    /// Without an orientation there is no direction to aim the cone at: only the distance counts.
    inline double UnorientedCone(const Setup& setup, const Point& p)
    {
        return Norm(p) >= setup.maxDistance ? 0.0 : Curve(setup, Norm(p));
    }

    struct Capsule
    {
        double radius, halfHeight; // upright along z, the half height includes the caps
    };

    /// Distance to the segment joining the centres of the two caps.
    inline double DistanceToSegment(const Capsule& capsule, const Point& p)
    {
        const double half = std::max(capsule.halfHeight - capsule.radius, 0.0);
        return Norm(p.x, p.y, p.z - std::clamp(p.z, -half, half));
    }

    inline double CapsuleGain(const Setup& setup, const Point& p, const Capsule& inner, const Capsule& outer)
    {
        const double innerDistance = DistanceToSegment(inner, p);
        const double outerDistance = DistanceToSegment(outer, p);
        if (outerDistance >= setup.maxDistance)
            return 0.0;

        const double gain = Curve(setup, innerDistance);
        if (innerDistance <= inner.radius)
            return gain;

        const double radial = 1.0 - (outerDistance - inner.radius) / (outer.radius - inner.radius);
        const double axial = 1.0 - (Norm(p) - inner.halfHeight) / (outer.halfHeight - inner.halfHeight);
        return gain * Blend(setup, std::min(radial, axial));
    }
} // namespace AttenuationReference

#endif // _AM_TESTS_ATTENUATION_REFERENCE_MODEL_H
