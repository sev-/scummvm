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

#include "director/w3d/w3dcloth.h"
#include "director/w3d/w3dcontroller.h"

namespace Director {

typedef Math::Vector3d Vec;

static const float kGap = 0.0001f;		// What stays free in front of a body besides the thickness
static const float kSleepTime = 0.4f;
static const float kWakeVelocity = 0.15f;	// A weaker push does not wake a body

static float dot(const Vec &a, const Vec &b) {
	return Vec::dotProduct(a, b);
}

bool PhysicsCloth::setModel(const W3DWorld &world, const Common::SharedPtr<W3DNode> &node, bool isFlipped) {
	const W3DModelResource *resource = world.getModelResource(*node);
	const Math::Matrix4 toWorld = world.getWorldTransform(*node);
	_toModel = toWorld;
	if (!resource || !_toModel.inverse())
		return false;

	_model = node;
	_isFlipped = isFlipped;
	Common::Array<float> areas;
	for (auto &mesh : resource->meshes) {
		Common::Array<uint> corners;
		for (Vec position : mesh.positions) {
			toWorld.transform(&position, true);

			// shortcut: takes the square of the number of vertices, sort them if a movie
			// makes cloth of very fine meshes
			uint index = 0;
			while (index < _vertices.size() && _vertices[index].position != position)
				index++;

			if (index == _vertices.size()) {
				_vertices.push_back(Vertex());
				_vertices.back().position = position;
				_vertices.back().start = position;
				areas.push_back(0);
			}

			corners.push_back(index);
		}

		for (auto &face : mesh.faces) {
			Triangle triangle;
			for (int i = 0; i < 3; i++)
				triangle.vertices[isFlipped ? 2 - i : i] = corners[face.vertices[i]];

			const uint *vertices = triangle.vertices;
			const Vec &first = _vertices[vertices[0]].position;
			const float area = Vec::crossProduct(_vertices[vertices[1]].position - first, _vertices[vertices[2]].position - first).length() * 0.5f;
			if (area <= 0)
				continue;

			_triangles.push_back(triangle);

			for (int i = 0; i < 3; i++) {
				areas[vertices[i]] += area / 3;
				Edge edge;
				edge.vertices[0] = MIN(vertices[i], vertices[(i + 1) % 3]);
				edge.vertices[1] = MAX(vertices[i], vertices[(i + 1) % 3]);
				edge.opposite[0] = vertices[(i + 2) % 3];
				_edges.push_back(edge);
			}
		}

		_corners.push_back(corners);
	}

	if (_triangles.empty())
		return false;
	for (uint i = 0; i < _vertices.size(); i++)	// The ones without triangles do not move
		_vertices[i].inverseMass = areas[i] > 0 ? 1 / (areas[i] * _density) : 0;

	// Each edge once. Director also puts them into groups for the processor. A cloth of 4 units is
	// up to 0.02 units elsewhere without this after a few steps, and 0.1 after a second of swinging.
	Common::sort(_edges.begin(), _edges.end(), [](const Edge &a, const Edge &b) {
		return a.vertices[0] != b.vertices[0] ? a.vertices[0] < b.vertices[0] : a.vertices[1] < b.vertices[1];
	});

	uint count = 0;
	for (uint i = 0; i < _edges.size(); i++) {
		const Edge edge = _edges[i];
		if (count && _edges[count - 1].vertices[0] == edge.vertices[0] && _edges[count - 1].vertices[1] == edge.vertices[1]) {
			if (_edges[count - 1].opposite[1] < 0)
				_edges[count - 1].opposite[1] = edge.opposite[0];
			continue;
		}

		_edges[count++] = edge;
	}

	_edges.resize(count);

	for (auto &edge : _edges) {
		edge.length = (_vertices[edge.vertices[0]].position - _vertices[edge.vertices[1]].position).length();
		if (edge.opposite[1] >= 0)
			edge.oppositeLength = (_vertices[edge.opposite[0]].position - _vertices[edge.opposite[1]].position).length();
	}

	for (auto &vertex : _vertices)
		vertex.target = vertex.position;
	_volume = getVolume();
	_restTime = kSleepTime;

	return true;
}

// Changes the speeds of vertices which would come closer than the thickness. They are sorted into
// cells, only the ones in the same cell meet. What is close to a border gets another chance with
// shifted cells.
void PhysicsCloth::keepApart(float time) {
	const double size = _thickness * 10.0;
	const float shifts[] = { 0, _thickness, -2 * _thickness };
	if (size <= 0)
		return;

	for (int round = 0; round < 3; round++) {
		Common::Array<Common::Array<uint>> cells(256);
		for (uint i = 0; i < _vertices.size(); i++) {
			const Vec next = _vertices[i].position + _vertices[i].velocity * time;
			int cell[3];
			bool isInside = true;
			for (int j = 0; j < 3; j++) {
				const double place = floor((next.getValue(j) - shifts[round]) / size);
				const double rest = next.getValue(j) - place * size;
				cell[j] = (int)place;
				isInside = isInside && (round == 1 ? rest < size - 2 * _thickness : rest <= 4 * _thickness);
			}

			if (round == 0 || (round == 1 && !isInside) || (round == 2 && isInside))
				cells[((-9 * cell[0]) ^ (75 * cell[1]) ^ (25 * cell[2])) & 255].push_back(i);
		}

		for (auto &cell : cells)
			for (uint i = 0; i < cell.size(); i++)
				for (uint j = i + 1; j < cell.size(); j++)
					keepApart(_vertices[cell[i]], _vertices[cell[j]], time);
	}
}

void PhysicsCloth::keepApart(Vertex &a, Vertex &b, float time) const {
	const float limit = _thickness * _thickness;
	const Vec way = b.position + b.velocity * time - a.position - a.velocity * time;
	const float weightA = a.isHeld() ? 0 : a.inverseMass, weightB = b.isHeld() ? 0 : b.inverseMass;
	const float distance = way.length();
	if ((b.start - a.start).getSquareMagnitude() <= limit || dot(way, way) >= limit || weightA + weightB <= 0 || distance <= 0)
		return;

	const Vec change = way * ((distance - _thickness) / distance / (weightA + weightB) / time);
	a.velocity += change * weightA;
	b.velocity -= change * weightB;
	const Vec slide = (b.velocity - a.velocity) * (_friction * 0.5f / (weightA + weightB));
	a.velocity += slide * weightA;
	b.velocity -= slide * weightB;
}

// Together with the origin of the world, if it is open
float PhysicsCloth::getVolume() const {
	float volume = 0;
	for (auto &triangle : _triangles) {
		const Vec &a = _vertices[triangle.vertices[0]].target;
		volume += dot(Vec::crossProduct(_vertices[triangle.vertices[1]].target - a, _vertices[triangle.vertices[2]].target - a), a);
	}
	return volume / 6;
}

void PhysicsCloth::inflate() {
	Common::Array<Vec> ways(_vertices.size());
	for (auto &triangle : _triangles)
		for (int i = 0; i < 3; i++)
			ways[triangle.vertices[i]] += Vec::crossProduct(_vertices[triangle.vertices[(i + 1) % 3]].target, _vertices[triangle.vertices[(i + 2) % 3]].target);

	float sum = 0, weight = 0;
	for (uint i = 0; i < ways.size(); i++) {
		sum += dot(ways[i], ways[i]);
		weight += _vertices[i].inverseMass;
	}

	if (sum <= 0 || weight <= 0)
		return;

	const float strength = 3 * (_pressure * _volume - getVolume()) / sum / (weight / ways.size());
	for (uint i = 0; i < ways.size(); i++)
		_vertices[i].target += ways[i] * (_vertices[i].inverseMass * strength);
}

void PhysicsCloth::keepLength(uint first, uint second, float length, float stiffness) {
	Vertex &a = _vertices[first], &b = _vertices[second];
	const float weightA = a.isHeld() ? 0 : a.inverseMass, weightB = b.isHeld() ? 0 : b.inverseMass;
	const Vec way = b.target - a.target;
	const float current = way.length();
	if (weightA + weightB <= 0 || current <= 0)
		return;

	const Vec change = way * (stiffness * (current - length) / current / (weightA + weightB));
	a.target += change * weightA;
	b.target -= change * weightB;
}

void PhysicsCloth::updateBounds(PhysicsBody::Bounds &bounds) const {
	const float limit = std::numeric_limits<float>::max(), reach = _thickness * 0.5f + kGap;
	bounds.low = Vec(limit, limit, limit);
	bounds.high = bounds.low * -1;

	for (auto &vertex : _vertices) {
		for (int i = 0; i < 3; i++) {
			bounds.low.setValue(i, MIN(bounds.low.getValue(i), MIN(vertex.position.getValue(i), vertex.target.getValue(i)) - reach));
			bounds.high.setValue(i, MAX(bounds.high.getValue(i), MAX(vertex.position.getValue(i), vertex.target.getValue(i)) + reach));
		}
	}
}

static bool isNear(const PhysicsBody &body, const PhysicsBody::Bounds &bounds) {
	const float radius = body.shape->type == PhysicsShape::kSphere ? body.shape->radius : 0;
	for (int i = 0; i < 3; i++) {
		const float low = radius ? body.center.getValue(i) - radius : body.bounds.low.getValue(i);
		const float high = radius ? body.center.getValue(i) + radius : body.bounds.high.getValue(i);
		if (low > bounds.high.getValue(i) || high < bounds.low.getValue(i))
			return false;
	}

	return true;
}

// How far the point is outside of a box or a convex shape, negative if it is in it
static float getDepth(const PhysicsBody &body, const Vec &point, uint &face) {
	float depth = -std::numeric_limits<float>::max();
	for (uint i = 0; i < body.normals.size(); i++) {
		const float height = dot(body.normals[i], point - body.vertices[body.shape->faces[i].vertices[0]]);
		if (height > depth) {
			depth = height;
			face = i;
		}
	}

	return depth;
}

static bool isSolid(const PhysicsBody &body) {
	return body.parts.empty() && (body.shape->type == PhysicsShape::kBox || body.shape->type == PhysicsShape::kConvex);
}

// Each vertex is a ball whose diameter is the thickness
void PhysicsCloth::findObstacles(const Common::Array<PhysicsBodyPtr> &bodies, const Common::Array<Place> &places) {
	PhysicsBody::Bounds bounds;
	updateBounds(bounds);
	PhysicsController ball;
	ball._radius = _thickness * 0.5f;

	for (uint i = 0; i < bodies.size(); i++) {
		PhysicsBody &body = *bodies[i];
		body.updateWorld();
		if (!isNear(body, bounds))
			continue;

		const Common::Array<PhysicsBodyPtr> obstacle(1, bodies[i]);
		const Math::Quaternion toStart = places[i].rotation.inverse();
		for (auto &vertex : _vertices) {
			if (vertex.holder)
				continue;

			// The body may have moved, too
			Vec start = vertex.position;
			if (!body.isFixed) {
				start -= places[i].position;
				toStart.transform(start);
				body.rotation.transform(start);
				start += body.position;
			}

			uint face = 0;
			if (isSolid(body) && getDepth(body, start, face) <= 0) {	// It goes back to the closest side
				const float distance = dot(body.normals[face], body.vertices[body.shape->faces[face].vertices[0]]) + ball._radius + kGap;
				vertex.obstacle = bodies[i];
				vertex.normal = body.normals[face];
				vertex.distance = distance;
				continue;
			}

			Vec direction = vertex.target - start;
			const float length = direction.length();
			if (length <= 0)
				continue;

			direction = direction * (1 / length);
			ball._position = start;
			PhysicsController::Contact contact;
			if (!ball.findContact({ obstacle, {} }, direction, length, contact))
				continue;

			const float distance = dot(contact.normal, contact.point) + ball._radius + kGap;

			// shortcut: of two bodies only the one which was hit deeper counts, as in Director
			if (vertex.obstacle && dot(vertex.normal, vertex.target) - vertex.distance < dot(contact.normal, vertex.target) - distance)
				continue;

			vertex.obstacle = bodies[i];
			vertex.normal = contact.normal;
			vertex.distance = distance;
		}
	}
}

void PhysicsCloth::step(const Common::Array<PhysicsBodyPtr> &bodies, const Common::Array<Place> &places, const Vec &gravity, float time) {
	if (_isStatic || time <= 0)
		return;

	if (_isAsleep) {
		PhysicsBody::Bounds bounds;
		updateBounds(bounds);

		for (auto &body : bodies) {
			if (body->isFixed || !body->isActive)
				continue;

			body->updateWorld();
			if (isNear(*body, bounds)) {
				wake(kSleepTime);
				break;
			}
		}

		if (_isAsleep)
			return;
	}

	if (_hasSelfCollision)
		keepApart(time);
	const Vec change = (_acceleration + (_hasGravity ? gravity : Vec())) * time;
	for (auto &vertex : _vertices) {
		// Also what is attached, this comes back during the first iteration
		if (vertex.inverseMass > 0)
			vertex.velocity += change;
		vertex.target = vertex.position + vertex.velocity * time;
		vertex.obstacle.reset();
		vertex.impulse = Vec();
	}

	if (_hasPressure)
		inflate();
	if (_hasCollision)
		findObstacles(bodies, places);

	const float stretching = 1 - powf(1 - _stretching, 1.0f / _iterations), bending = 1 - powf(1 - _bending, 1.0f / _iterations);
	for (int i = 0; i < _iterations; i++) {
		for (auto &edge : _edges) {
			keepLength(edge.vertices[0], edge.vertices[1], edge.length, stretching);
			if (_hasBending && edge.opposite[1] >= 0)
				keepLength(edge.opposite[0], edge.opposite[1], edge.oppositeLength, bending);
		}

		for (auto &vertex : _vertices) {
			if (vertex.holder) {
				const Vec way = vertex.holder->toWorld(vertex.anchor) - vertex.target;
				const float weight = vertex.holder->isFixed ? 0 : 1 / vertex.holder->mass;
				if (vertex.isTwoWay && vertex.inverseMass + weight > 0) {
					vertex.target += way * (vertex.inverseMass / (vertex.inverseMass + weight));
					vertex.impulse = way * (-1 / (vertex.inverseMass + weight) / time);
				} else {
					vertex.target += way;
				}
			} else if (vertex.obstacle && vertex.inverseMass > 0) {
				const float depth = vertex.distance - dot(vertex.normal, vertex.target);
				if (depth > 0) {
					vertex.target += vertex.normal * depth;
					vertex.impulse -= vertex.normal * (depth / vertex.inverseMass / time);
				}
			}
		}
	}

	_hasMoved = true;
	bool isSlow = true;
	for (auto &vertex : _vertices) {
		vertex.velocity = (vertex.target - vertex.position) * (1 / time);
		if (vertex.holder)
			vertex.target = vertex.holder->toWorld(vertex.anchor);
		vertex.position = vertex.target;
		isSlow = isSlow && vertex.velocity.length() < _sleepVelocity;
	}

	if (_hasDamping) {
		for (auto &edge : _edges) {
			Vertex &a = _vertices[edge.vertices[0]], &b = _vertices[edge.vertices[1]];
			if (a.isHeld() || b.isHeld())
				continue;

			const Vec difference = (b.velocity - a.velocity) * (_damping * 0.5f);
			a.velocity += difference;
			b.velocity -= difference;
		}
	}

	for (auto &vertex : _vertices) {
		if (vertex.obstacle && _friction > 0) {
			const Vec other = vertex.obstacle->isFixed ? Vec() : vertex.obstacle->getVelocity(vertex.position);
			const Vec speed = vertex.velocity - other;
			const Vec slide = speed - vertex.normal * dot(speed, vertex.normal);
			vertex.velocity -= slide * _friction;

			if (dot(speed, vertex.normal) < 0)
				vertex.velocity -= vertex.normal * dot(speed, vertex.normal);
			if (vertex.inverseMass > 0)
				vertex.impulse += slide * (_friction / vertex.inverseMass);
		}

		PhysicsBody *body = vertex.holder ? vertex.holder.get() : _hasTwoWayCollision ? vertex.obstacle.get() : nullptr;
		if (!body || body->isFixed)
			continue;

		const Vec impulse = vertex.impulse * (vertex.holder ? _attachmentResponse : _response);
		if (!body->isActive && impulse.length() <= kWakeVelocity * body->mass)
			continue;

		if (impulse.length() > 0) {
			body->activate();
			body->applyImpulse(impulse, vertex.position);
		}
	}

	if (!isSlow) {
		_restTime = kSleepTime;
	} else {
		_restTime -= time;
		if (_restTime <= 0)
			sleep();
	}
}

void PhysicsCloth::updateModel(const W3DWorld &world) {
	_hasMoved = false;
	W3DModelResource *resource = world.getModelResource(*_model);
	if (!resource)
		return;

	Common::Array<Vec> positions, normals(_vertices.size());
	for (auto &vertex : _vertices) {
		positions.push_back(vertex.position);
		_toModel.transform(&positions.back(), true);
	}

	for (auto &triangle : _triangles) {
		const Vec &first = positions[triangle.vertices[0]];
		const Vec normal = Vec::crossProduct(positions[triangle.vertices[1]] - first, positions[triangle.vertices[2]] - first);
		for (uint vertex : triangle.vertices)
			normals[vertex] += normal;
	}

	for (auto &normal : normals)
		normal.normalize();

	for (uint i = 0; i < _corners.size() && i < resource->meshes.size(); i++) {
		W3DMesh &mesh = resource->meshes[i];
		for (uint j = 0; j < _corners[i].size() && j < mesh.positions.size(); j++) {
			mesh.positions[j] = positions[_corners[i][j]];
			if (j < mesh.normals.size())
				mesh.normals[j] = normals[_corners[i][j]];
		}
	}
}

static bool touches(PhysicsBody &body, const Vec &point, float reach) {
	body.updateWorld();
	uint face;
	if (body.shape->type == PhysicsShape::kSphere)
		return (point - body.center).length() <= body.shape->radius + reach;
	if (isSolid(body))
		return getDepth(body, point, face) <= reach;

	for (auto &it : body.shape->faces)
		for (uint i = 2; i < it.vertices.size(); i++)
			if ((getClosestOnTriangle(point, body.vertices[it.vertices[0]], body.vertices[it.vertices[i - 1]], body.vertices[it.vertices[i]]) - point).length() <= reach)
				return true;

	return false;
}

void PhysicsCloth::attach(const PhysicsBodyPtr &body, bool isTwoWay) {
	for (auto &vertex : _vertices) {
		if (vertex.inverseMass <= 0 || !touches(*body, vertex.position, _thickness * 0.5f))
			continue;

		vertex.holder = body;
		vertex.anchor = body->toLocal(vertex.position);
		vertex.isTwoWay = isTwoWay;
	}

	wake(kSleepTime);
}

void PhysicsCloth::detach(const PhysicsBody &body) {
	for (auto &vertex : _vertices) {
		if (vertex.obstacle.get() == &body)
			vertex.obstacle.reset();
		if (vertex.holder.get() != &body)
			continue;

		vertex.holder.reset();
		wake(kSleepTime);
	}
}

void PhysicsCloth::push(const Vec &point, const Vec *direction, float strength, float radius) {
	const auto getPart = [&](const Vertex &vertex) {
		const Vec way = vertex.position - point;
		return radius > 0 ? 1 - dot(way, way) / (radius * radius) : 0;
	};

	uint count = 0;
	for (auto &vertex : _vertices)
		if (getPart(vertex) > 0)
			count++;

	for (auto &vertex : _vertices) {
		const float part = getPart(vertex);
		if (part <= 0)
			continue;

		Vec way = direction ? *direction : vertex.position - point;
		if (!direction)
			way.normalize();
		vertex.velocity += way * (strength * part * vertex.inverseMass / count);
	}

	if (count)
		wake(kSleepTime);
}

void PhysicsCloth::sleep() {
	_isAsleep = true;
	for (auto &vertex : _vertices)
		vertex.velocity = Vec();
}

void PhysicsCloth::wake(float time) {
	_isAsleep = false;
	_restTime = MAX(_restTime, time);
}

} // End of namespace Director
