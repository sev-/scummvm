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

/*************************************
 *
 * The terrains of the Xtra Physics, D11+
 *
 *************************************/

#include "director/director.h"
#include "director/lingo/lingo-matrix.h"
#include "director/lingo/xtras-cast/physicsvalues.h"
#include "director/lingo/xtras-cast/physicsworld.h"

namespace Director {

using namespace PhysicsValues;
using namespace PhysicsXtra;

typedef Math::Vector3d Vec;
typedef Common::SharedPtr<DynamicsTerrain> DynamicsTerrainPtr;

namespace {

// What createTerrainDesc() returns
class DynamicsTerrainDescObject : public ValueObject<DynamicsTerrainDescObject> {
public:
	DynamicsTerrainDescObject(const DynamicsTerrain &terrain) : ValueObject("PhysicsTerrainDesc"), _terrain(terrain) {}

	Common::String asString() override { return "(TerrainDesc)"; }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override { g_lingo->lingoError("Cannot set this property"); }

	const DynamicsTerrain _terrain;
};

// terrain("name")
class DynamicsTerrainObject : public ValueObject<DynamicsTerrainObject> {
public:
	DynamicsTerrainObject(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body) : ValueObject("PhysicsTerrain"), _world(world), _body(body) {}

	Common::String asString() override { return _body->isRemoved ? Common::String("<Void>") : Common::String::format("terrain(\"%s\")", _body->name.c_str()); }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;
	bool equals(const AbstractObject *obj) const override {
		const DynamicsTerrainObject *other = dynamic_cast<const DynamicsTerrainObject *>(obj);
		return other && other->_body.get() == _body.get();
	}

	const DynamicsWorldPtr _world;
	const DynamicsBodyPtr _body;
};

} // End of anonymous namespace

static bool checkNumber(const Datum &value, float &number) {
	const bool isValid = isNumber(value);
	if (isValid)
		number = value.asFloat();
	else
		reportError("Floating point number expected");
	return isValid;
}

static Datum copyMatrix(const MatrixObject &source) {
	MatrixObject *matrix = new MatrixObject(source._rows, source._columns);
	for (int i = 0; i < source._rows; i++)
		for (int j = 0; j < source._columns; j++)
			matrix->at(i, j) = source.at(i, j);
	return Datum(matrix);
}

static const char *const descProps[] = { "elevationMatrix", "friction", "restitution", "numRows", "numColumns", nullptr };

bool DynamicsTerrainDescObject::hasProp(const Common::String &propName) {
	return findName(descProps, propName) >= 0;
}

Datum DynamicsTerrainDescObject::getProp(const Common::String &propName) {
	const MatrixObject &matrix = *LingoMatrix::toMatrix(_terrain.matrix);
	switch (findName(descProps, propName)) {
	case 0:
		return copyMatrix(matrix);
	case 1:
		return Datum(_terrain.friction);
	case 2:
		return Datum(_terrain.restitution);
	case 3:
		return Datum(matrix._rows);
	default:
		return Datum(matrix._columns);
	}
}

static const char *const terrainProps[] = {
	"name", "position", "orientation", "terrainDesc", "contactTolerance", "userData", "rowScale", "columnScale", "heightScale", nullptr
};
enum {
	kTerrainName, kTerrainPosition, kTerrainOrientation, kTerrainDesc, kTerrainContactTolerance, kTerrainUserData, kTerrainScales
};

bool DynamicsTerrainObject::hasProp(const Common::String &propName) {
	const int prop = findName(terrainProps, propName);
	return _body->isRemoved || (prop >= 0 && (prop != kTerrainUserData || g_director->getVersion() >= 1150));
}

Datum DynamicsTerrainObject::getProp(const Common::String &propName) {
	if (_body->isRemoved) {
		g_lingo->lingoError("Operation disabled");
		return Datum();
	}

	const DynamicsTerrain &terrain = *_body->terrain;
	const int prop = findName(terrainProps, propName);
	switch (prop) {
	case kTerrainName:
		return Datum(_body->name);

	case kTerrainPosition:
		return makeVector(terrain.position);

	case kTerrainOrientation: {
		Datum list = makeList();
		for (auto &it : terrain.orientation.u.farr->arr)
			list.u.farr->arr.push_back(it);
		return list;
	}

	case kTerrainDesc:
		return Datum(new DynamicsTerrainDescObject(terrain));

	case kTerrainContactTolerance:
		return Datum(_body->tolerance);

	case kTerrainUserData:
		return _body->userData;

	default:
		return Datum(terrain.scales[prop - kTerrainScales]);
	}
}

void DynamicsTerrainObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	const int prop = findName(terrainProps, propName);
	float tolerance;
	if (_body->isRemoved)
		g_lingo->lingoError("Operation disabled");
	else if (prop == kTerrainUserData)
		_body->userData = value;
	else if (prop != kTerrainContactTolerance)
		g_lingo->lingoError("Cannot set this property");
	else if (!checkNumber(value, tolerance))
		return;
	else if (tolerance < 0)
		g_lingo->lingoError("Operation disabled");
	else
		_body->setValue(kValueContactTolerance, tolerance);
}

// createTerrainDesc(matrix, friction, restitution)
void PhysicsXtra::m_createTerrainDesc(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 3) {
		reportError("Wrong number of parameters");
		return;
	}

	const MatrixObject *matrix = LingoMatrix::toMatrix(args[0]);
	DynamicsTerrain terrain;
	if (!matrix) {
		reportError("Wrong type");
	} else if (checkNumber(args[1], terrain.friction) && checkNumber(args[2], terrain.restitution)) {
		if (terrain.friction < 0 || terrain.restitution < 0) {
			reportError("Invalid parameter");
		} else if (matrix->_rows < 2 || matrix->_columns < 2) {
			reportError("Error");
		} else {
			terrain.matrix = copyMatrix(*matrix);
			g_lingo->push(Datum(new DynamicsTerrainDescObject(terrain)));
		}
	}
}

// The rows are along the x axis, the columns along the z axis, and the heights along the y axis.
// Director cuts the heights to whole numbers with 16 bits.
static Common::Array<Vec> makeTriangles(const DynamicsTerrain &terrain) {
	const MatrixObject &matrix = *LingoMatrix::toMatrix(terrain.matrix);
	const auto getPoint = [&](int row, int column) {
		const int16 height = (int16)(int32)CLIP<double>(matrix.at(row, column), -2147483647, 2147483647);
		return Vec(row * terrain.scales[0], height * terrain.scales[2], column * terrain.scales[1]);
	};

	Common::Array<Vec> triangles;
	triangles.reserve((matrix._rows - 1) * (matrix._columns - 1) * 6);

	for (int i = 0; i + 1 < matrix._rows; i++) {
		for (int j = 0; j + 1 < matrix._columns; j++) {
			triangles.push_back(getPoint(i, j));
			triangles.push_back(getPoint(i, j + 1));
			triangles.push_back(getPoint(i + 1, j));
			triangles.push_back(getPoint(i + 1, j + 1));
			triangles.push_back(getPoint(i + 1, j));
			triangles.push_back(getPoint(i, j + 1));
		}
	}

	return triangles;
}

// createTerrain(name, terrainDesc, position, orientation, rowScale, columnScale, heightScale)
void PhysicsXtra::m_createTerrain(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 7) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != STRING) {
		reportError("String expected");
		return;
	}

	const DynamicsTerrainDescObject *desc = args[1].type == OBJECT ? dynamic_cast<DynamicsTerrainDescObject *>(args[1].u.obj) : nullptr;
	if (!desc) {
		reportError("Wrong type");
		return;
	}

	const DynamicsTerrainPtr terrain(new DynamicsTerrain(desc->_terrain));
	const DynamicsBodyPtr body(new DynamicsBody());
	Vec axis;
	float angle;
	if (!checkVector(args[2], terrain->position))
		return;

	if (args[3].type != ARRAY || args[3].u.farr->arr.size() != 2) {
		g_lingo->pushVoid();	// Without an error
		return;
	}

	if (!checkVector(args[3].u.farr->arr[0], axis) || !checkNumber(args[3].u.farr->arr[1], angle))
		return;
	for (int i = 0; i < 3; i++)
		if (!checkNumber(args[4 + i], terrain->scales[i]))
			return;

	const DynamicsWorldPtr world = getWorld();
	if (terrain->scales[0] <= 0 || terrain->scales[1] <= 0 || terrain->scales[2] <= 0) {
		reportError("Invalid parameter");
		return;
	}

	body->name = args[0].asString();
	body->name.toLowercase();
	if (!world || world->findBody(body->name)) {
		reportError("Error");
		return;
	}

	Datum rotation = makeList();
	rotation.u.farr->arr.push_back(args[3].u.farr->arr[0]);
	rotation.u.farr->arr.push_back(Datum(fmod(angle, 360)));
	getRotation(rotation, body->rotation);
	body->position = terrain->position;
	terrain->orientation = makeRotation(body->rotation);

	const bool isPlaced = axis.length() > 0;	// Nothing touches it otherwise
	if (!isPlaced) {
		const Datum nothing(std::numeric_limits<double>::quiet_NaN());
		const float none = std::numeric_limits<float>::quiet_NaN();
		terrain->orientation.u.farr->arr[0] = makeVector(Vec(none, none, none));
		terrain->orientation.u.farr->arr[1] = nothing;
	}

	body->shape.reset(new PhysicsShape(PhysicsShape::kConcave, isPlaced ? makeTriangles(*terrain) : Common::Array<Vec>()));	// Without a mass
	body->shape->isTerrain = true;
	body->terrain = terrain;
	body->isFixed = true;
	for (int i = 0; i < kValueCount; i++)
		body->setValue(i, world->values[i]);

	body->setValue(kValueFriction, terrain->friction);
	body->setValue(kValueRestitution, terrain->restitution);
	world->_bodies.push_back(body);
	g_lingo->push(makeTerrain(world, body));
}

Datum PhysicsXtra::makeTerrain(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body) {
	return Datum(new DynamicsTerrainObject(world, body));
}

DynamicsBodyPtr PhysicsXtra::getTerrain(const DynamicsWorldPtr &world, const Datum &value) {
	const DynamicsTerrainObject *object = value.type == OBJECT ? dynamic_cast<DynamicsTerrainObject *>(value.u.obj) : nullptr;
	return object && !object->_body->isRemoved && object->_world.get() == world.get() ? object->_body : DynamicsBodyPtr();
}

static DynamicsBodyPtr findTerrain(const DynamicsWorldPtr &world, const Common::String &name) {
	const DynamicsBodyPtr body = world ? world->findBody(name) : DynamicsBodyPtr();
	return body && body->terrain ? body : DynamicsBodyPtr();
}

void PhysicsXtra::m_getTerrain(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 1) {
		reportError("Wrong number of parameters");
	} else if (args[0].type != STRING) {
		reportError("String expected");
	} else {
		const DynamicsBodyPtr body = findTerrain(world, args[0].asString());
		g_lingo->push(body ? makeTerrain(world, body) : Datum());
	}
}

void PhysicsXtra::m_getTerrains(int nargs) {
	g_lingo->dropStack(nargs);
	const DynamicsWorldPtr world = getWorld();
	Datum list = makeList();
	if (world) {
		for (auto &it : world->_bodies) {
			const DynamicsBodyPtr body = it.staticCast<DynamicsBody>();
			if (body->terrain)
				list.u.farr->arr.push_back(makeTerrain(world, body));
		}
	}

	g_lingo->push(list);
}

// By its name or itself
void PhysicsXtra::m_deleteTerrain(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 1) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != STRING && args[0].type != OBJECT) {
		reportError("Wrong type");
		return;
	}

	const bool isOld = g_director->getVersion() < 1150;
	const DynamicsBodyPtr body = args[0].type == OBJECT ? getTerrain(world, args[0]) : findTerrain(world, args[0].asString());
	if (!body && (args[0].type == OBJECT || isOld)) {
		reportError("Error");
		return;
	}

	if (body)
		world->removeBody(body);
	g_lingo->push(isOld ? Datum() : Datum(body ? 1 : 0));
}

} // End of namespace Director
