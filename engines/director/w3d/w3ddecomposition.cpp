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

#include "director/w3d/w3ddecomposition.h"

namespace Director {

typedef Math::Vector3d Vec;
typedef Common::Array<Vec> Points;

static const float kSkin = 0.01f;		// The parts are larger by this
static const float kNearby = 0.001f;
static const float kCutPrecision = 0.00001f;

namespace {

struct Part {
	Common::SharedPtr<PhysicsShape> shape;
	float volume = 0;

	Part(const Points &points);
};

struct Plane {
	Vec normal;
	float distance = 0;

	float getHeight(const Vec &point) const { return Vec::dotProduct(normal, point) - distance; }
};

// Calls itself for the halves
class Decomposition {
public:
	Decomposition(int depth, float concavity) : _depth(depth), _concavity(concavity) {}
	void add(const Points &triangles, int depth);
	void merge(float mergeVolume);

	Common::Array<Part> _parts;

private:
	const int _depth;
	const float _concavity;
	float _volume = 0;		// Of the first convex shape
};

} // End of anonymous namespace

static float dot(const Vec &a, const Vec &b) {
	return Vec::dotProduct(a, b);
}

static float getDeterminant(const Vec &a, const Vec &b, const Vec &c) {
	return dot(a, Vec::crossProduct(b, c));
}

Part::Part(const Points &points) : shape(new PhysicsShape(PhysicsShape::kConvex, points, true)) {
	if (shape->isFlat)
		return;
	for (auto &face : shape->faces)
		for (uint i = 1; i + 1 < face.vertices.size(); i++)
			volume += getDeterminant(shape->vertices[face.vertices[0]] - shape->center, shape->vertices[face.vertices[i]] - shape->center, shape->vertices[face.vertices[i + 1]] - shape->center) / 6;
}

// The space between the triangles and the sides of the convex shape in front of them
static float getConcavity(const Points &triangles, const PhysicsShape &shape) {
	float result = 0;
	for (uint i = 0; i + 2 < triangles.size(); i += 3) {
		Vec prism[6] = { triangles[i], triangles[i + 1], triangles[i + 2] };
		const Vec normal = Vec::crossProduct(prism[1] - prism[0], prism[2] - prism[0]).getNormalized();
		if (normal.length() < 0.5f)
			continue;

		// The side which has the same direction most, and not the one a ray would hit
		float best = 0.707f;
		Plane side;
		for (auto &face : shape.faces) {
			Plane plane;
			plane.normal = face.normal;
			plane.distance = dot(face.normal, shape.vertices[face.vertices[0]]);

			const float similarity = dot(face.normal, normal);
			float farthest = 0;
			for (int j = 0; j < 3; j++)
				farthest = MAX(farthest, -plane.getHeight(prism[j]));
			if (similarity > 0.99999f && farthest <= kNearby) {	// It is on the outside
				best = 0;
				break;
			}

			if (similarity > best && farthest > kNearby) {
				best = similarity;
				side = plane;
			}
		}

		if (best <= 0.707f)
			continue;

		float height = 0;
		for (int j = 0; j < 3; j++) {
			const float way = -side.getHeight(prism[j]) / dot(side.normal, normal);
			prism[j + 3] = prism[j] + normal * way;
			height = MAX(height, fabsf(way));
		}

		if (height <= 0.05f)
			continue;

		// This is not the volume of the prism, as some of the triangles have the wrong direction. But
		// Director compares the result with the concavity which Lingo gives.
		static const byte sides[8][3] = { { 0, 1, 2 }, { 3, 4, 5 }, { 0, 3, 4 }, { 0, 4, 1 }, { 1, 4, 5 }, { 1, 5, 2 }, { 0, 3, 5 }, { 0, 5, 2 } };
		float volume = 0;
		for (auto &it : sides)
			volume += getDeterminant(prism[it[0]], prism[it[1]], prism[it[2]]) / 6;
		result += fabsf(volume);
	}

	return result;
}

// Through the middle of the smallest box around the points, across its longest side
static Plane findCut(const Points &points) {
	static const int kSteps = 7;	// In each direction
	Vec low = points[0], high = points[0];
	for (auto &it : points) {
		for (int i = 0; i < 3; i++) {
			low.setValue(i, MIN(low.getValue(i), it.getValue(i)));
			high.setValue(i, MAX(high.getValue(i), it.getValue(i)));
		}
	}

	const Vec middle = (low + high) * 0.5f;

	float best = std::numeric_limits<float>::max();
	float angles[3] = {}, bestSize[3] = {};
	Vec bestAxes[3], bestCenter;
	bool isFound = true;
	for (float reach = 45; reach >= 1 && isFound; reach /= 2) {
		isFound = false;

		const float start[3] = { angles[0], angles[1], angles[2] };
		for (int step = 0; step < (2 * kSteps + 1) * (2 * kSteps + 1) * (2 * kSteps + 1); step++) {
			const int steps[3] = { step / (2 * kSteps + 1) / (2 * kSteps + 1), step / (2 * kSteps + 1) % (2 * kSteps + 1), step % (2 * kSteps + 1) };
			float tried[3], sines[3], cosines[3];
			for (int i = 0; i < 3; i++) {
				tried[i] = start[i] + (steps[i] - kSteps) * reach / kSteps;
				sines[i] = sinf(tried[i] * (float)M_PI / 180);
				cosines[i] = cosf(tried[i] * (float)M_PI / 180);
			}

			const Vec axes[3] = {
				Vec(cosines[2] * cosines[1], sines[2] * cosines[1], -sines[1]),
				Vec(cosines[2] * sines[1] * sines[0] - sines[2] * cosines[0], sines[2] * sines[1] * sines[0] + cosines[2] * cosines[0], cosines[1] * sines[0]),
				Vec(cosines[2] * sines[1] * cosines[0] + sines[2] * sines[0], sines[2] * sines[1] * cosines[0] - cosines[2] * sines[0], cosines[1] * cosines[0])
			};

			float size[3], volume = 1;
			Vec center = middle;
			for (int i = 0; i < 3; i++) {
				float from = std::numeric_limits<float>::max(), to = -from;
				for (auto &it : points) {
					const float place = dot(it - middle, axes[i]);
					from = MIN(from, place);
					to = MAX(to, place);
				}

				size[i] = to - from;
				volume *= size[i];
				center += axes[i] * ((from + to) / 2);
			}

			if (volume >= best * 0.99999f)
				continue;

			best = volume;
			isFound = true;
			bestCenter = center;

			for (int i = 0; i < 3; i++) {
				angles[i] = tried[i];
				bestSize[i] = size[i];
				bestAxes[i] = axes[i];
			}
		}
	}

	int longest = 0;
	for (int i = 1; i < 3; i++)
		if (bestSize[i] > bestSize[longest] * 1.0001f)
			longest = i;

	Plane plane;
	plane.normal = bestAxes[longest];
	plane.distance = dot(plane.normal, bestCenter);

	return plane;
}

// What is on the side of the plane where the heights have this sign
static void cut(const Points &triangles, const Plane &plane, float sign, Points &result) {
	for (uint i = 0; i + 2 < triangles.size(); i += 3) {
		Vec corners[4];
		int count = 0;
		for (int j = 0; j < 3; j++) {
			const Vec &from = triangles[i + (j + 2) % 3], &to = triangles[i + j];
			const float fromHeight = plane.getHeight(from) * sign, toHeight = plane.getHeight(to) * sign;
			if ((fromHeight > kCutPrecision && toHeight < -kCutPrecision) || (fromHeight < -kCutPrecision && toHeight > kCutPrecision))
				corners[count++] = from + (to - from) * (fromHeight / (fromHeight - toHeight));
			if (toHeight >= -kCutPrecision)
				corners[count++] = to;
		}

		for (int j = 1; j + 1 < count; j++) {
			if (Vec::crossProduct(corners[j] - corners[0], corners[j + 1] - corners[0]).length() <= kCutPrecision * kCutPrecision)
				continue;

			result.push_back(corners[0]);
			result.push_back(corners[j]);
			result.push_back(corners[j + 1]);
		}
	}
}

void Decomposition::add(const Points &triangles, int depth) {
	if (triangles.empty())
		return;

	const Part part(triangles);
	if (part.volume <= 0)
		return;
	if (depth == 0)
		_volume = part.volume;

	if (depth < _depth && getConcavity(triangles, *part.shape) * 100 / _volume > _concavity) {
		const Plane plane = findCut(part.shape->vertices);
		for (float sign : { 1.0f, -1.0f }) {
			Points half;
			cut(triangles, plane, sign, half);
			add(half, depth + 1);
		}

		return;
	}

	_parts.push_back(part);
}

static bool areNearby(const PhysicsShape &a, const PhysicsShape &b) {
	for (int i = 0; i < 3; i++) {
		float low[2], high[2];
		const PhysicsShape *const shapes[2] = { &a, &b };
		for (int j = 0; j < 2; j++) {
			low[j] = std::numeric_limits<float>::max();
			high[j] = -low[j];

			for (auto &it : shapes[j]->vertices) {
				low[j] = MIN(low[j], it.getValue(i));
				high[j] = MAX(high[j], it.getValue(i));
			}

			const float more = (high[j] - low[j]) * 0.1f;
			low[j] -= more;
			high[j] += more;
		}

		if (low[0] > high[1] || low[1] > high[0])
			return false;
	}

	return true;
}

// Always the first pair which fits, and the smallest parts are the first ones
void Decomposition::merge(float mergeVolume) {
	bool isMerged = true;
	while (isMerged) {
		isMerged = false;
		for (uint i = 1; i < _parts.size(); i++)
			for (uint j = i; j > 0 && _parts[j].volume < _parts[j - 1].volume * 0.9999f; j--)
				SWAP(_parts[j], _parts[j - 1]);

		for (uint i = 0; i < _parts.size() && !isMerged; i++) {
			for (uint j = i + 1; j < _parts.size() && !isMerged; j++) {
				if (!areNearby(*_parts[i].shape, *_parts[j].shape))
					continue;

				Points points = _parts[i].shape->vertices;
				points.push_back(_parts[j].shape->vertices);
				const Part both(points);
				if ((_parts[i].volume + _parts[j].volume) * 100 < both.volume * (100 - mergeVolume) * 0.99999f)
					continue;

				_parts.remove_at(j);
				_parts.remove_at(i);
				_parts.push_back(both);
				isMerged = true;
			}
		}
	}
}

// The corners once all sides are moved to the outside
static Points addSkin(const PhysicsShape &shape) {
	Points result;
	for (uint vertex = 0; vertex < shape.vertices.size(); vertex++) {
		Points normals;
		for (auto &face : shape.faces)
			if (Common::find(face.vertices.begin(), face.vertices.end(), vertex) != face.vertices.end())
				normals.push_back(face.normal);

		// Three sides are enough for a point, take those which are most different
		float best = 0;
		Vec offset;

		for (uint i = 0; i < normals.size(); i++) {
			for (uint j = i + 1; j < normals.size(); j++) {
				for (uint k = j + 1; k < normals.size(); k++) {
					const float determinant = getDeterminant(normals[i], normals[j], normals[k]);
					if (fabsf(determinant) <= fabsf(best) * 1.0001f)
						continue;

					best = determinant;
					offset = (Vec::crossProduct(normals[j], normals[k]) + Vec::crossProduct(normals[k], normals[i]) + Vec::crossProduct(normals[i], normals[j])) * (kSkin / determinant);
				}
			}
		}

		result.push_back(shape.vertices[vertex] + offset);
	}

	return result;
}

void PhysicsTemplate::decompose(const Points &triangles, int depth, float concavity, float mergeVolume) {
	Decomposition decomposition(CLIP(depth, 0, 10), CLIP<float>(concavity, 0, 100));
	decomposition.add(triangles, 0);
	decomposition.merge(CLIP<float>(mergeVolume, 0, 100));
	for (auto &it : decomposition._parts)
		parts.push_back(addSkin(*it.shape));
}

void PhysicsTemplate::setBody(PhysicsBody &body, const Vec &scale, bool isFlipped) const {
	Common::SharedPtr<PhysicsShape> whole;
	for (auto &part : parts) {
		Points points;
		for (uint i = 0; i < part.size(); i++) {
			const Vec &point = part[isConcave && isFlipped ? i - i % 3 + 2 - i % 3 : i];
			points.push_back(Vec(point.x() * scale.x(), point.y() * scale.y(), point.z() * scale.z()));
		}

		const Common::SharedPtr<PhysicsShape> shape(new PhysicsShape(isConcave ? PhysicsShape::kConcave : PhysicsShape::kConvex, points, true));
		if (parts.size() > 1)
			body.addPart(shape);
		if (whole)
			whole->add(*shape);
		else
			whole.reset(new PhysicsShape(*shape));
	}

	body.setShape(whole);
}

} // End of namespace Director
