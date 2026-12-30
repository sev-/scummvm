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

#include "director/w3d/w3dcontroller.h"

namespace Director {

typedef Math::Vector3d Vec;

// What stays free between it and others, more for a capsule
static const float kSkin = 0.1f, kCapsuleSkin = 0.11f;
static const int kMaxSlides = 10;
static const int kMaxSteps = 64;
static const float kPrecision = 0.0001f;

namespace {

// Where two things are closest, the normal is from the second one to the first one
struct Closest {
	float distance = std::numeric_limits<float>::max();
	Vec normal, point;	// The point is on the second one

	void add(const Vec &first, const Vec &second) {
		const Vec way = first - second;
		const float length = way.length();
		if (length >= distance)
			return;

		distance = length;
		point = second;
		if (length > 0)
			normal = way * (1 / length);
	}
};

// Another box with a radius, or the corners of a triangle
struct Obstacle {
	bool isTriangle;
	Vec corners[3];
	Vec center, core;
	float radius;
};

} // End of anonymous namespace

static float dot(const Vec &a, const Vec &b) {
	return Vec::dotProduct(a, b);
}

static Vec getCorner(const Vec &center, const Vec &core, int index) {
	return center + Vec(index & 1 ? core.x() : -core.x(), index & 2 ? core.y() : -core.y(), index & 4 ? core.z() : -core.z());
}

static void addLines(Closest &closest, const Vec &a, const Vec &toA, const Vec &b, const Vec &toB) {
	const float aa = dot(toA, toA), bb = dot(toB, toB), ab = dot(toA, toB);
	const Vec way = b - a;
	const float divisor = aa * bb - ab * ab;
	if (divisor <= 0.000001f * aa * bb)
		return;	// Parallel or a point, the corners are enough then

	const float partA = CLIP<float>((dot(way, toA) * bb - dot(way, toB) * ab) / divisor, 0, 1);
	const float partB = CLIP<float>((partA * ab - dot(way, toB)) / bb, 0, 1);
	closest.add(a + toA * CLIP<float>((dot(way, toA) + partB * ab) / aa, 0, 1), b + toB * partB);
}

// They must not overlap
static Closest getClosest(const Vec &center, const Vec &core, const Obstacle &obstacle) {
	Closest closest;
	if (!obstacle.isTriangle) {
		Vec a = center, b = obstacle.center;
		for (int i = 0; i < 3; i++) {
			const float way = b.getValue(i) - a.getValue(i), reach = core.getValue(i) + obstacle.core.getValue(i);
			const float side = way < 0 ? -1 : 1;
			if (fabsf(way) > reach) {
				a.setValue(i, a.getValue(i) + side * core.getValue(i));
				b.setValue(i, b.getValue(i) - side * obstacle.core.getValue(i));
			} else {	// Next to each other
				b.setValue(i, a.getValue(i) + way * (reach > 0 ? core.getValue(i) / reach : 0));
				a.setValue(i, b.getValue(i));
			}
		}

		closest.add(a, b);
		return closest;
	}

	const Vec *corners = obstacle.corners;
	if (core.x() == 0 && core.y() == 0 && core.z() == 0) {	// A ball
		closest.add(center, getClosestOnTriangle(center, corners[0], corners[1], corners[2]));
		return closest;
	}

	for (int i = 0; i < 8; i++) {
		const Vec corner = getCorner(center, core, i);
		closest.add(corner, getClosestOnTriangle(corner, corners[0], corners[1], corners[2]));
	}

	for (int i = 0; i < 3; i++) {
		Vec inBox;
		for (int j = 0; j < 3; j++)
			inBox.setValue(j, CLIP(corners[i].getValue(j), center.getValue(j) - core.getValue(j), center.getValue(j) + core.getValue(j)));
		closest.add(inBox, corners[i]);

		for (int j = 0; j < 8; j++) {
			for (int k = 1; k < 8; k <<= 1) {
				if (j & k)
					continue;

				const Vec from = getCorner(center, core, j);
				addLines(closest, from, getCorner(center, core, j | k) - from, corners[i], corners[(i + 1) % 3] - corners[i]);
			}
		}
	}

	return closest;
}

// Whether no plane is between the box and the convex shape, which has these corners, edges and sides
static bool overlaps(const Vec &center, const Vec &core, const Common::Array<Vec> &corners, const Common::Array<Vec> &edges, const Common::Array<Vec> &normals) {
	Common::Array<Vec> axes = normals;
	for (int i = 0; i < 3; i++) {
		Vec axis;
		axis.setValue(i, 1);
		axes.push_back(axis);
		for (const Vec &edge : edges)
			axes.push_back(Vec::crossProduct(axis, edge));
	}

	for (const Vec &axis : axes) {
		const float reach = core.x() * fabsf(axis.x()) + core.y() * fabsf(axis.y()) + core.z() * fabsf(axis.z());
		float low = std::numeric_limits<float>::max(), high = -low;
		for (const Vec &corner : corners) {
			const float place = dot(corner - center, axis);
			low = MIN(low, place);
			high = MAX(high, place);
		}

		if (axis.length() > 0.0001f && (low >= reach || high <= -reach))
			return false;
	}

	return true;
}

static bool overlaps(const Vec &center, const Vec &core, const Vec *triangle) {
	const Common::Array<Vec> corners(triangle, 3);
	const Vec sides[3] = { triangle[1] - triangle[0], triangle[2] - triangle[1], triangle[0] - triangle[2] };
	const Vec normal = Vec::crossProduct(sides[0], sides[1]);
	return overlaps(center, core, corners, Common::Array<Vec>(sides, 3), Common::Array<Vec>(&normal, 1));
}

// Goes ahead by the distance which is surely free, again and again
static bool sweep(const Vec &center, const Vec &core, float radius, const Obstacle &obstacle, const Vec &direction, float length, float &distance, Vec &normal, Vec &point) {
	if (obstacle.isTriangle && overlaps(center, core, obstacle.corners))
		return false;

	distance = 0;

	for (int i = 0; i < kMaxSteps; i++) {
		const Closest closest = getClosest(center + direction * distance, core, obstacle);
		const float gap = closest.distance - radius - (obstacle.isTriangle ? 0 : obstacle.radius);

		// Too close for a direction, the one of before is still good
		if (i == 0 || closest.distance > 0.001f)
			normal = closest.normal;
		point = closest.point;
		if (!obstacle.isTriangle)
			point += normal * obstacle.radius;
		const float speed = -dot(direction, normal);

		// A box does not see what it already touches
		if (speed <= 0.000001f || (i == 0 && gap <= 0 && radius == 0))
			return false;
		if (gap <= kPrecision)
			return true;

		distance += gap / speed;
		if (distance > length)
			return false;
	}

	return true;
}

bool PhysicsController::findContact(const Obstacles &obstacles, const Vec &direction, float length, Contact &contact) const {
	PhysicsBody::Bounds bounds;
	for (int i = 0; i < 3; i++) {
		const float from = _position.getValue(i), to = from + direction.getValue(i) * length;
		const float reach = _core.getValue(i) + _radius;
		bounds.low.setValue(i, MIN(from, to) - reach);
		bounds.high.setValue(i, MAX(from, to) + reach);
	}

	const auto isNear = [&](const PhysicsBody::Bounds &other) {
		for (int i = 0; i < 3; i++)
			if (other.low.getValue(i) > bounds.high.getValue(i) || other.high.getValue(i) < bounds.low.getValue(i))
				return false;

		return true;
	};

	contact.distance = std::numeric_limits<float>::max();
	const auto test = [&](const Obstacle &obstacle) {
		float distance;
		Vec normal, point;
		if (!sweep(_position, _core, _radius, obstacle, direction, length, distance, normal, point) || distance >= contact.distance)
			return false;

		contact.body.reset();
		contact.other = nullptr;
		contact.hasSurface = false;
		contact.distance = distance;
		contact.normal = normal;
		contact.point = point;
		return true;
	};

	for (auto &body : obstacles.bodies) {
		body->updateWorld();
		const PhysicsShape &shape = *body->shape;
		Obstacle obstacle;
		obstacle.isTriangle = shape.type != PhysicsShape::kSphere;

		if (!obstacle.isTriangle) {
			obstacle.center = body->center;
			obstacle.radius = shape.radius;
			if (test(obstacle))
				contact.body = body;
			continue;
		}

		if (!isNear(body->bounds) || (shape.type == PhysicsShape::kBox && !_radius && overlaps(_position, _core, body->vertices, body->directions, body->normals)))
			continue;

		for (uint i = 0; i < shape.faces.size(); i++) {
			// Only from the front
			if (dot(body->normals[i], direction) >= 0 || (shape.type == PhysicsShape::kConcave && !isNear(body->faceBounds[i])))
				continue;

			const Common::Array<uint> &face = shape.faces[i].vertices;
			for (uint j = 2; j < face.size(); j++) {
				obstacle.corners[0] = body->vertices[face[0]];
				obstacle.corners[1] = body->vertices[face[j - 1]];
				obstacle.corners[2] = body->vertices[face[j]];
				if (!test(obstacle))
					continue;

				contact.body = body;
				contact.hasSurface = shape.type != PhysicsShape::kBox;	// Those are never too steep
				contact.surface = body->normals[i];
			}
		}
	}

	for (auto &other : obstacles.others) {
		Obstacle obstacle;
		obstacle.isTriangle = false;
		obstacle.center = other->_position;
		obstacle.core = other->_core;
		obstacle.radius = other->_radius;

		if (test(obstacle))
			contact.other = other;
	}

	return contact.distance < std::numeric_limits<float>::max();
}

bool PhysicsController::slide(const Obstacles &obstacles, const Vec &way, float minimum, int count, Contact &contact, bool isLevel) {
	const float skin = _radius ? kCapsuleSkin : kSkin;
	Vec target = _position + way;
	bool isStopped = false;
	for (int i = 0; i < count; i++) {
		Vec direction = target - _position;
		const float length = direction.length();
		if (length <= 0 || length < minimum || dot(direction, way) <= 0)
			break;

		direction = direction * (1 / length);
		if (!findContact(obstacles, direction, length + skin, contact)) {
			_position = target;
			break;
		}

		isStopped = true;
		contact.direction = direction;
		contact.length = length;

		// Director does not calculate the point if one of the sides of a box hits something
		if (!_radius && MAX(MAX(fabsf(contact.normal.x()), fabsf(contact.normal.y())), fabsf(contact.normal.z())) > 0.9999f)
			contact.point = _position + direction * (length * 0.5f);
		_hits.push_back(contact);
		if (!_radius && contact.body && contact.body->shape->type == PhysicsShape::kSphere)
			_hits.back().normal = contact.normal * -1;	// As Director has it
		if (contact.distance > skin)
			_position += direction * (contact.distance - skin);

		Vec normal = contact.normal;
		if (isLevel) {
			normal.setValue(_up, 0);
			normal.normalize();
		}

		const Vec rest = target - _position;
		target = _position + rest - normal * dot(rest, normal);
	}

	return isStopped;
}

void PhysicsController::move(const Common::Array<PhysicsBodyPtr> &bodies, const Common::Array<const PhysicsController *> &others, const Vec &way, float minimum) {
	const Obstacles obstacles = { bodies, others };
	const Vec start = _position;
	Vec up, side = way;
	up.setValue(_up, 1);
	side.setValue(_up, 0);

	const float height = way.getValue(_up), rise = MAX<float>(height, 0), fall = MAX<float>(-height, 0);
	const float step = side.length() > 0 ? _stepOffset : 0;
	const float highest = start.getValue(_up) - _core.getValue(_up) - _radius + step;
	const uint count = _hits.size();	// Nobody gets the ones on the way up
	Contact contact;

	slide(obstacles, up * (rise + step), minimum, kMaxSlides, contact);
	_hits.resize(count);
	const float climbed = _position.getValue(_up) - start.getValue(_up);
	slide(obstacles, side, minimum, kMaxSlides, contact);
	if (!slide(obstacles, up * -(fall + CLIP<float>(climbed - rise, 0, step)), 0, 1, contact))
		return;

	const auto isTooSteep = [&]() {
		return contact.hasSurface && contact.surface.getValue(_up) < _slopeLimit;
	};

	if (!isTooSteep() && (!_radius || contact.point.getValue(_up) <= highest))
		return;

	// It can not stand there, so it starts again without the step, and does not climb
	_position = start;
	const uint countBefore = _hits.size();
	slide(obstacles, up * rise, minimum, kMaxSlides, contact);
	_hits.resize(countBefore);
	slide(obstacles, side, minimum, kMaxSlides, contact, true);

	for (int i = 0; i <= kMaxSlides; i++)
		if (!slide(obstacles, up * -(i ? fall : fall + step), 0, 1, contact) || !isTooSteep())
			break;
}

} // End of namespace Director
