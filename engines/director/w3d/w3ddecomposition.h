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

#ifndef DIRECTOR_W3D_W3DDECOMPOSITION_H
#define DIRECTOR_W3D_W3DDECOMPOSITION_H

#include "director/w3d/w3dphysics.h"

namespace Director {

// The shape of a body which was made before, in the space of the model resource and without a scale
struct PhysicsTemplate {
	bool isConcave = false;
	Common::Array<Common::Array<Math::Vector3d>> parts;	// The points of each convex part, or the triangles

	// A mesh as some convex parts. It is cut into halves up to this number of times, while the space
	// between a part and its convex shape is more than the concavity. Then two parts are merged if
	// that makes them larger by less than the merge volume. Both are percentages.
	void decompose(const Common::Array<Math::Vector3d> &triangles, int depth, float concavity, float mergeVolume);
	void setBody(PhysicsBody &body, const Math::Vector3d &scale, bool isFlipped) const;
};

} // End of namespace Director

#endif
