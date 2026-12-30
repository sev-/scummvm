/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef DIRECTOR_W3D_W3DCONTROLLER_H
#define DIRECTOR_W3D_W3DCONTROLLER_H

#include "director/w3d/w3dphysics.h"

namespace Director {

// A figure which a game moves itself, only what is in its way stops it. It never turns, bodies do
// not push it, and they do not notice it.
class PhysicsController {
public:
	struct Hit {
		PhysicsBodyPtr body;		// Otherwise it is the other controller
		const PhysicsController *other = nullptr;
		Math::Vector3d point, normal;
		Math::Vector3d direction;	// Of the movement, with its length
		float length = 0;
	};

	// The shape is a box with everything around it which is not farther away than the radius.
	// Without a radius it is the box, and a line with a radius is a capsule.
	Math::Vector3d _core;	// Half of the size
	float _radius = 0;
	int _up = 2;			// Which axis
	float _stepOffset = 0.5f;
	float _slopeLimit = 0;	// The height of the steepest normal it can stand on
	Math::Vector3d _position;
	Common::Array<Hit> _hits;	// Since somebody emptied it

	// Goes up by a step first if it also moves to the side, and down again afterwards. The way ends
	// if what is left of it is shorter than the minimum.
	void move(const Common::Array<PhysicsBodyPtr> &bodies, const Common::Array<const PhysicsController *> &others, const Math::Vector3d &way, float minimum);

	struct Contact : public Hit {
		float distance = 0;
		bool hasSurface = false;
		Math::Vector3d surface;		// The normal of the triangle, the one of the contact may be from its edge
	};
	struct Obstacles {
		const Common::Array<PhysicsBodyPtr> &bodies;
		const Common::Array<const PhysicsController *> &others;
	};

	// What it meets first on its way
	bool findContact(const Obstacles &obstacles, const Math::Vector3d &direction, float length, Contact &contact) const;
private:
	// Slides along what it meets, returns whether there was something
	bool slide(const Obstacles &obstacles, const Math::Vector3d &way, float minimum, int count, Contact &contact, bool isLevel = false);
};

} // End of namespace Director

#endif
