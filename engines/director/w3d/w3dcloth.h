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

#ifndef DIRECTOR_W3D_W3DCLOTH_H
#define DIRECTOR_W3D_W3DCLOTH_H

#include "director/w3d/w3dphysics.h"

namespace Director {

// A model whose vertices hang together and move with the physics. Vertices at the same place are one
// here. The model itself stays where it is.
class PhysicsCloth {
public:
	// Where a body was before the step
	struct Place {
		Math::Vector3d position;
		Math::Quaternion rotation;
	};

	float _thickness = 0;
	float _density = 1;		// The mass of an area
	bool _hasGravity = true, _hasPressure = true, _hasBending = true, _hasCollision = true, _hasDamping = false;
	bool _hasTwoWayCollision = true;	// It pushes the bodies, too
	bool _hasSelfCollision = false;
	bool _isStatic = false;	// Does not move
	float _pressure = 1;	// The volume in it, 1 for the one at the start
	float _stretching = 0.5f, _bending = 0.5f, _damping = 0.5f, _friction = 0.5f;
	float _response = 0.2f, _attachmentResponse = 0.2f;	// Which part of its push a body gets
	float _sleepVelocity = 0.15f;
	int _iterations = 5;
	Math::Vector3d _acceleration;
	bool _isAsleep = false;
	bool _hasMoved = false;	// Since updateModel()
	Common::SharedPtr<W3DNode> _model;

	// Returns false if there is nothing to move. Takes the thickness and the density.
	bool setModel(const W3DWorld &world, const Common::SharedPtr<W3DNode> &node, bool isFlipped);
	// The places are for the bodies in the same order
	void step(const Common::Array<PhysicsBodyPtr> &bodies, const Common::Array<Place> &places, const Math::Vector3d &gravity, float time);
	void updateModel(const W3DWorld &world);
	// What is in the body or touches it stays there
	void attach(const PhysicsBodyPtr &body, bool isTwoWay);
	void detach(const PhysicsBody &body);
	// Changes the speed of what is closer than the radius. Without a direction it goes away from the point.
	void push(const Math::Vector3d &point, const Math::Vector3d *direction, float strength, float radius);
	void sleep();
	void wake(float time);

private:
	struct Vertex {
		Math::Vector3d position, velocity;
		Math::Vector3d target;		// Where it is at the end of the step
		Math::Vector3d start;		// Where it was when the cloth was made
		float inverseMass = 0;
		// The body it is attached to, and where
		PhysicsBodyPtr holder;
		Math::Vector3d anchor;
		bool isTwoWay = false;
		// What it hits in this step, it stays in front of the plane
		PhysicsBodyPtr obstacle;
		Math::Vector3d normal;
		float distance = 0;
		Math::Vector3d impulse;		// For one of the two bodies

		bool isHeld() const { return holder && !isTwoWay; }
	};
	struct Triangle {
		uint vertices[3];
	};
	struct Edge {
		uint vertices[2];
		int opposite[2] = { -1, -1 };	// The other corners of the triangles, the second one may be missing
		float length = 0, oppositeLength = 0;
	};

	void keepApart(float time);
	void keepApart(Vertex &a, Vertex &b, float time) const;
	float getVolume() const;
	void inflate();
	void keepLength(uint first, uint second, float length, float stiffness);
	void findObstacles(const Common::Array<PhysicsBodyPtr> &bodies, const Common::Array<Place> &places);
	void updateBounds(PhysicsBody::Bounds &bounds) const;

	Common::Array<Vertex> _vertices;
	Common::Array<Triangle> _triangles;
	Common::Array<Edge> _edges;
	Common::Array<Common::Array<uint>> _corners;	// For the vertices of each mesh
	Math::Matrix4 _toModel;
	float _volume = 0;
	float _restTime = 0;
	bool _isFlipped = false;
};

} // End of namespace Director

#endif
