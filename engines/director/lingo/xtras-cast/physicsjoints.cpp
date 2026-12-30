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
 * The springs and constraints of the Xtra Physics, D11+. They are the same in D11 to D12.
 *
 * As in Director, setting the properties of a constraint does nothing.
 *
 *************************************/

#include "director/director.h"
#include "director/lingo/xtras-cast/physicsvalues.h"
#include "director/lingo/xtras-cast/physicsworld.h"
#include "director/lingo/xtras-cast/physicsxtra.h"

namespace Director {

using namespace PhysicsValues;
using namespace PhysicsXtra;

typedef Math::Vector3d Vec;

bool DynamicsJoint::isValid() const {
	return bodies[0].get() != bodies[1].get() && ((bodies[0] && !bodies[0]->isFixed) || (bodies[1] && !bodies[1]->isFixed));
}

void DynamicsJoint::update() {
	for (int i = 0; i < 2; i++) {
		// A fixed body is a part of the world
		const bool isWorld = !bodies[i] || bodies[i]->isFixed;
		joint->bodies[i] = isWorld ? PhysicsBodyPtr() : PhysicsBodyPtr(bodies[i]);
		if (type != kSixWays)
			joint->points[i] = isWorld && bodies[i] ? bodies[i]->toWorld(points[i]) : points[i];
	}

	if (type == kSpring || type == kAngular) {
		getDistance().stiffness = stiffness;
		getDistance().damping = damping;
	} else if (type == kLinear) {
		// Bodies are turned to the angle with a spring, and can not turn more than halfway around from it
		PhysicsFreeJoint &free = getFree();
		for (int i = 0; i < 2; i++) {
			free.setFrame(i, Vec(1, 0, 0), Vec(0, 1, 0));
			free.swingLimits[i] = PhysicsFreeJoint::Limit(M_PI_2, stiffness, damping, 0.1f);
			free.twistLimits[i] = i ? PhysicsFreeJoint::Limit(M_PI_2, 50, damping, 0.1f) : PhysicsFreeJoint::Limit(-M_PI_2, stiffness, 1, 0.1f);
			free.motions[PhysicsFreeJoint::kSwing1 + i] = PhysicsFreeJoint::kLimited;
		}

		free.motions[PhysicsFreeJoint::kTwist] = PhysicsFreeJoint::kLimited;
		free.orientationDrive.isOn = true;
		free.orientationDrive.stiffness = stiffness;
		free.orientationDrive.damping = damping;
	}
}

// Without an axis and a normal set by Lingo it uses other ones than it tells
void DynamicsJoint::setAnchor(const Vec &anchor) {
	globalAnchor = anchor;
	for (int i = 0; i < 2; i++)
		joint->points[i] = joint->bodies[i] ? joint->bodies[i]->toLocal(anchor) : anchor;
}

// Turns which are limited to nothing are locked, and stay so when they get another limit
void DynamicsJoint::setFree(PhysicsFreeJoint changed) {
	typedef PhysicsFreeJoint Free;
	const bool isTwistLimited = changed.motions[Free::kTwist] == Free::kLimited;
	const float low = changed.twistLimits[0].value, high = changed.twistLimits[1].value;
	bool isAccepted = !isTwistLimited || (low >= -(float)M_PI && high <= (float)M_PI);
	for (int i = 0; i < 2; i++) {
		if (changed.motions[Free::kSwing1 + i] != Free::kLimited)
			continue;

		const Free::Limit &limit = changed.swingLimits[i];
		const float most = changed.motions[Free::kSwing2 - i] == Free::kFree ? M_PI_2 : M_PI;
		isAccepted = isAccepted && limit.value >= 0 && limit.value <= most;
		if (limit.value == 0 && limit.stiffness == 0)
			changed.motions[Free::kSwing1 + i] = Free::kLocked;
	}

	if (isTwistLimited && low == 0 && high == 0 && changed.twistLimits[1].stiffness == 0)
		changed.motions[Free::kTwist] = Free::kLocked;
	if (isAccepted)
		getFree() = changed;
}

DynamicsJointPtr DynamicsWorld::findJoint(const Common::String &name) const {
	for (auto &it : joints)
		if (it->name.equalsIgnoreCase(name))
			return it;
	return DynamicsJointPtr();
}

void DynamicsWorld::removeJoint(const DynamicsJointPtr &joint) {
	joint->isRemoved = true;
	for (int i = joints.size() - 1; i >= 0; i--)
		if (joints[i].get() == joint.get())
			joints.remove_at(i);
}

void DynamicsWorld::addRows(Common::Array<PhysicsRow> &rows) {
	for (auto &it : joints)
		if ((it->bodies[0] && it->bodies[0]->isActive) || (it->bodies[1] && it->bodies[1]->isActive))
			it->joint->addRows(rows);
}

namespace {

// What ConstraintDesc() returns
class DynamicsJointDescObject : public ValueObject<DynamicsJointDescObject> {
public:
	DynamicsJointDescObject() : ValueObject("PhysicsConstraintDesc") {}

	Common::String asString() override { return "(Constraint Descriptor)"; }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;

	Common::String _name;
	DynamicsWorldPtr _world;	// nullptr without bodies
	DynamicsBodyPtr _bodies[2];
	Vec _points[2];
	float _stiffness = 0, _damping = 0;
};

// spring("name") or constraint("name")
class DynamicsJointObject : public ValueObject<DynamicsJointObject> {
public:
	DynamicsJointObject(const DynamicsWorldPtr &world, const DynamicsJointPtr &joint) : ValueObject(getTypeName(joint->type)), _world(world), _joint(joint) {}

	Common::String asString() override { return _joint->isRemoved ? Common::String("<Void>") : Common::String::format("%s(\"%s\")", _joint->type == DynamicsJoint::kSpring ? "spring" : "constraint", _joint->name.c_str()); }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;
	Symbol getMethod(const Common::String &methodName) override;
	bool equals(const AbstractObject *obj) const override {
		const DynamicsJointObject *other = dynamic_cast<const DynamicsJointObject *>(obj);
		return other && other->_joint.get() == _joint.get();
	}

	const DynamicsWorldPtr _world;
	const DynamicsJointPtr _joint;

private:
	static const char *getTypeName(DynamicsJoint::Type type) { return type == DynamicsJoint::kSpring ? "PhysicsSpring" : type == DynamicsJoint::kSixWays ? "d6joint" : "PhysicsConstraint"; }
	Datum getFreeProp(int prop) const;
	void setFreeProp(int prop, const Datum &value);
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

static bool checkSymbol(const Datum &value, const char *const *names, int &index) {
	if (value.type != SYMBOL) {
		reportError("Symbol expected");
		return false;
	}

	index = findName(names, value.asString());
	if (index < 0)
		reportError("Invalid parameter");
	return index >= 0;
}

static bool checkString(const Datum &value) {
	if (value.type != STRING)
		reportError("String expected");
	return value.type == STRING;
}

// A body or nothing, a name is not enough
static bool checkBody(const Datum &value, DynamicsBodyPtr &body, DynamicsWorldPtr *world = nullptr) {
	const DynamicsBodyObject *object = value.type == OBJECT ? dynamic_cast<DynamicsBodyObject *>(value.u.obj) : nullptr;
	if (value.type != VOID && (!object || object->_body->isRemoved)) {
		reportError("Invalid parameter");
		return false;
	}

	body = object ? object->_body : DynamicsBodyPtr();
	if (object && world)
		*world = object->_world;
	return true;
}

// ConstraintDesc

static const char *const jointProps[] = {
	"name", "objectA", "objectB", "pointA", "pointB", "stiffness", "damping",
	"constraintType", "properties", "restLength", "flags", nullptr
};
enum {
	kJointName, kJointObjectA, kJointObjectB, kJointPointA, kJointPointB, kJointStiffness, kJointDamping,
	kDescPropCount, kJointConstraintType = kDescPropCount, kJointProperties, kJointRestLength, kJointFlags
};

bool DynamicsJointDescObject::hasProp(const Common::String &propName) {
	const int prop = findName(jointProps, propName);
	return prop >= 0 && prop < kDescPropCount;
}

Datum DynamicsJointDescObject::getProp(const Common::String &propName) {
	const int prop = findName(jointProps, propName);
	switch (prop) {
	case kJointName:
		return Datum(_name);
	case kJointObjectA:
	case kJointObjectB: {
		const DynamicsBodyPtr &body = _bodies[prop - kJointObjectA];
		return body ? makeBody(_world, body) : Datum();
	}
	case kJointPointA:
	case kJointPointB:
		return makeVector(_points[prop - kJointPointA]);
	default:
		return Datum(prop == kJointStiffness ? _stiffness : _damping);
	}
}

void DynamicsJointDescObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	const int prop = findName(jointProps, propName);
	switch (prop) {
	case kJointName:
		if (checkString(value))
			_name = value.asString();
		break;
	case kJointObjectA:
	case kJointObjectB:
		// It loses the old one also if the new one is wrong
		_bodies[prop - kJointObjectA].reset();
		checkBody(value, _bodies[prop - kJointObjectA], &_world);
		break;
	case kJointPointA:
	case kJointPointB:
		checkVector(value, _points[prop - kJointPointA]);
		break;
	default:
		checkNumber(value, prop == kJointStiffness ? _stiffness : _damping);
		break;
	}
}

// ConstraintDesc(name, objectA, objectB, pointA, pointB, stiffness, damping)
void PhysicsXtra::b_constraintDesc(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	DynamicsJointDescObject *desc = new DynamicsJointDescObject();
	Datum result(desc);
	if (args.size() != 7) {
		reportError("Wrong number of parameters");
		return;
	}

	if (!checkString(args[0]))
		return;

	desc->_name = args[0].asString();

	for (int i = 0; i < 2; i++) {
		if (!checkBody(args[1 + i], desc->_bodies[i], &desc->_world))
			return;

		getVector(args[3 + i], desc->_points[i]);	// Other values are not an error
	}

	if (checkNumber(args[5], desc->_stiffness) && checkNumber(args[6], desc->_damping))
		g_lingo->push(result);
}

// Springs and constraints

static const char *const forceModes[] = { "kDuringExpansion", "kDuringCompression", "kBoth", nullptr };
static const char *const jointTypes[] = { "spring", "angular", "linear", "d6joint", nullptr };

static const char *const freeProps[] = {
	"name", "objectA", "objectB", "constraintType", "globalAnchor", "localAnchorA", "localAnchorB", "localAxisA", "localAxisB", "localNormalA", "localNormalB",
	"axisMotion", "normalMotion", "binormalMotion", "twistMotion", "swing1Motion", "swing2Motion", "linearLimit", "twistLimit", "swing1Limit", "swing2Limit",
	"axisDrive", "normalDrive", "binormalDrive", "twistDrive", "swingDrive", "drivePosition", "driveOrientation", "driveLinearVelocity", "driveAngularVelocity", nullptr
};
enum {
	kFreeName, kFreeObjectA, kFreeObjectB, kFreeConstraintType, kFreeGlobalAnchor, kFreeLocalAnchorA, kFreeLocalAnchorB, kFreeLocalAxisA, kFreeLocalAxisB, kFreeLocalNormalA, kFreeLocalNormalB,
	kFreeAxisMotion, kFreeNormalMotion, kFreeBinormalMotion, kFreeTwistMotion, kFreeSwing1Motion, kFreeSwing2Motion, kFreeLinearLimit, kFreeTwistLimit, kFreeSwing1Limit, kFreeSwing2Limit,
	kFreeAxisDrive, kFreeNormalDrive, kFreeBinormalDrive, kFreeTwistDrive, kFreeSwingDrive, kFreeDrivePosition, kFreeDriveOrientation, kFreeDriveLinearVelocity, kFreeDriveAngularVelocity
};
static const char *const motionNames[] = { "locked", "limited", "free", nullptr };
static const char *const driveTypes[] = { "position", "velocity", nullptr };
static const char *const limitParts[] = { "limitValue", "stiffness", "damping", "restitution", nullptr };
static const char *const driveParts[] = { "driveType", "stiffness", "damping", "forceLimit", nullptr };

bool DynamicsJointObject::hasProp(const Common::String &propName) {
	if (_joint->isRemoved)
		return true;	// Another error
	if (_joint->type == DynamicsJoint::kSixWays)
		return findName(freeProps, propName) >= 0;
	return _joint->type != DynamicsJoint::kSpring || (findName(jointProps, propName) >= 0 && findName(jointProps, propName) != kJointProperties);
}

static Datum makeSymbolOf(const char *const *names, int index) {
	return makeSymbol(names[index]);
}

static Datum makeJointBody(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body) {
	return body ? makeBody(world, body) : Datum();
}

Datum DynamicsJointObject::getProp(const Common::String &propName) {
	if (_joint->isRemoved) {
		g_lingo->lingoError("Operation disabled");
		return Datum();
	}
	if (_joint->type == DynamicsJoint::kSixWays)
		return getFreeProp(findName(freeProps, propName));

	const DynamicsJoint &joint = *_joint;
	const bool isSpring = joint.type == DynamicsJoint::kSpring;
	const int prop = findName(jointProps, propName);
	switch (prop) {
	case kJointName:
		return Datum(joint.name);

	case kJointObjectA:
	case kJointObjectB:
		return makeJointBody(_world, joint.bodies[prop - kJointObjectA]);

	case kJointPointA:
	case kJointPointB:
		return makeVector(joint.points[prop - kJointPointA]);

	case kJointStiffness:
		return Datum(joint.stiffness);

	case kJointDamping:
		return Datum(joint.damping);

	case kJointConstraintType:
		return makeSymbolOf(jointTypes, joint.type);

	case kJointProperties: {
		Datum list = makePropList();
		if (joint.type == DynamicsJoint::kAngular) {
			addProp(list, "length", Datum(joint.getDistance().length));
		} else {
			addProp(list, "axis", makeVector(joint.axis));
			addProp(list, "angle", Datum(joint.angle));
		}

		return list;
	}

	case kJointRestLength:
		return isSpring ? Datum(joint.getDistance().length) : Datum(0);

	case kJointFlags:
		return isSpring ? makeSymbolOf(forceModes, joint.getDistance().mode) : Datum(0);

	default:
		return Datum(0);
	}
}

void DynamicsJointObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	DynamicsJoint &joint = *_joint;
	if (joint.isRemoved) {
		g_lingo->lingoError("Operation disabled");
		return;
	}

	if (joint.type == DynamicsJoint::kSixWays) {
		setFreeProp(findName(freeProps, propName), value);
		return;
	}

	const bool isSpring = joint.type == DynamicsJoint::kSpring;
	const int prop = findName(jointProps, propName);
	switch (prop) {
	case kJointStiffness:
		checkNumber(value, joint.stiffness);
		break;

	case kJointDamping:
		checkNumber(value, joint.damping);
		break;

	case kJointObjectA:
	case kJointObjectB:
		if (isSpring) {
			const DynamicsBodyPtr old = joint.bodies[prop - kJointObjectA];
			checkBody(value, joint.bodies[prop - kJointObjectA]);

			if (!joint.isValid()) {
				joint.bodies[prop - kJointObjectA] = old;
				g_lingo->lingoError("Operation disabled");
			}
			break;
		}

		// Fall through
	case kJointPointA:
	case kJointPointB:
		if (isSpring) {
			checkVector(value, joint.points[prop - kJointPointA]);
			break;
		}

		// Fall through
	case kJointName:
	case kJointConstraintType:
		g_lingo->lingoError("Cannot set this property");
		break;

	case kJointRestLength:
		if (isSpring)
			checkNumber(value, joint.getDistance().length);
		break;

	case kJointFlags: {
		int mode;
		if (isSpring && checkSymbol(value, forceModes, mode))
			joint.getDistance().mode = (PhysicsDistanceJoint::Mode)mode;
		break;
	}

	default:	// Setting the properties changes nothing
		break;
	}

	joint.update();
}

static Datum makeLimit(const PhysicsFreeJoint::Limit &limit) {
	Datum list = makePropList();
	const float parts[] = { limit.value, limit.stiffness, limit.damping, limit.restitution };
	for (int i = 0; i < 4; i++)
		addProp(list, limitParts[i], Datum(parts[i]));
	return list;
}

// These are always 0 in Director 11.5, but not before and after it
static bool areDrivesHidden() {
	return g_director->getVersion() >= 1150 && g_director->getVersion() < 1200;
}

Datum DynamicsJointObject::getFreeProp(int prop) const {
	const DynamicsJoint &joint = *_joint;
	const PhysicsFreeJoint &free = joint.getFree();
	switch (prop) {
	case kFreeName:
		return Datum(joint.name);

	case kFreeObjectA:
	case kFreeObjectB:
		return makeJointBody(_world, joint.bodies[prop - kFreeObjectA]);

	case kFreeConstraintType:
		return makeSymbolOf(jointTypes, joint.type);

	case kFreeGlobalAnchor:
		return makeVector(joint.globalAnchor);

	case kFreeLocalAnchorA:
	case kFreeLocalAnchorB:
		return makeVector(free.points[prop - kFreeLocalAnchorA]);

	case kFreeLocalAxisA:
	case kFreeLocalAxisB:
		return makeVector(joint.axes[prop - kFreeLocalAxisA]);

	case kFreeLocalNormalA:
	case kFreeLocalNormalB:
		return makeVector(joint.normals[prop - kFreeLocalNormalA]);

	case kFreeLinearLimit:
		return makeLimit(free.linearLimit);

	case kFreeTwistLimit:
		return makeLimit(joint.twistLimit);

	case kFreeSwing1Limit:
	case kFreeSwing2Limit:
		return makeLimit(joint.swingLimits[prop - kFreeSwing1Limit]);

	case kFreeDrivePosition:
		return makeVector(areDrivesHidden() ? Vec() : joint.drivePosition);

	case kFreeDriveOrientation: {
		Datum list = makeList();
		list.u.farr->arr.push_back(makeVector(areDrivesHidden() ? Vec() : joint.driveAxis));
		list.u.farr->arr.push_back(Datum(areDrivesHidden() ? std::numeric_limits<double>::quiet_NaN() : (double)joint.driveAngle));
		return list;
	}

	case kFreeDriveLinearVelocity:
		return makeVector(free.driveLinearVelocity);

	case kFreeDriveAngularVelocity:
		return makeVector(free.driveAngularVelocity);

	default:
		break;
	}

	if (prop >= kFreeAxisMotion && prop <= kFreeSwing2Motion)
		return makeSymbolOf(motionNames, joint.motions[prop - kFreeAxisMotion]);

	const PhysicsFreeJoint::Drive &drive = free.drives[prop - kFreeAxisDrive];
	Datum list = makePropList();
	addProp(list, driveParts[0], makeSymbolOf(driveTypes, drive.isVelocity));
	addProp(list, driveParts[1], Datum(drive.stiffness));
	addProp(list, driveParts[2], Datum(drive.damping));
	addProp(list, driveParts[3], Datum(drive.forceLimit));

	return list;
}

// Property lists are used like others, whatever their properties are
static bool checkListOf(const Datum &value, uint count, Common::Array<Datum> &list) {
	if (value.type == ARRAY)
		list = value.u.farr->arr;
	else if (value.type == PARRAY)
		for (auto &it : value.u.parr->arr)
			list.push_back(it.v);
	if (list.size() != count)
		reportError("Value out of range");
	return list.size() == count;
}

static bool checkRotation(const Datum &value, Vec &axis, float &angle) {
	Common::Array<Datum> list;
	return checkListOf(value, 2, list) && checkVector(list[0], axis) && checkNumber(list[1], angle);
}

static Math::Quaternion makeQuaternion(const Vec &axis, float angle) {
	const float half = angle * (float)M_PI / 360;
	const Vec part = axis * (sinf(half) / axis.length());
	return Math::Quaternion(part.x(), part.y(), part.z(), cosf(half));
}

static bool checkLimit(const Datum &value, PhysicsFreeJoint::Limit &limit) {
	Common::Array<Datum> list;
	float parts[4];
	if (!checkListOf(value, 4, list))
		return false;
	for (int i = 0; i < 4; i++)
		if (!checkNumber(list[i], parts[i]))
			return false;

	limit = PhysicsFreeJoint::Limit(parts[0], parts[1], parts[2], parts[3]);
	return true;
}

void DynamicsJointObject::setFreeProp(int prop, const Datum &value) {
	DynamicsJoint &joint = *_joint;
	PhysicsFreeJoint &free = joint.getFree();
	Vec vector;

	switch (prop) {
	case kFreeName:
	case kFreeObjectA:
	case kFreeObjectB:
	case kFreeConstraintType:
		g_lingo->lingoError("Property not found");
		return;

	case kFreeGlobalAnchor:
		if (checkVector(value, vector))
			joint.setAnchor(vector);
		return;

	case kFreeLocalAnchorA:
	case kFreeLocalAnchorB:
		checkVector(value, free.points[prop - kFreeLocalAnchorA]);
		return;

	case kFreeLocalAxisA:
	case kFreeLocalAxisB:	// Not used before the normal is set
		checkVector(value, joint.axes[prop - kFreeLocalAxisA]);
		return;

	case kFreeLocalNormalA:
	case kFreeLocalNormalB: {
		const int body = prop - kFreeLocalNormalA;
		if (!checkVector(value, joint.normals[body]))
			return;

		if (fabsf(Vec::dotProduct(joint.axes[body], joint.normals[body])) > 0.1f)
			g_lingo->lingoError("Property not found");
		else
			free.setFrame(body, joint.axes[body], joint.normals[body]);

		return;
	}

	case kFreeLinearLimit:
		checkLimit(value, free.linearLimit);
		return;

	case kFreeTwistLimit:
		if (checkLimit(value, joint.twistLimit)) {
			joint.twistLimit.value = fabsf(joint.twistLimit.value);
			PhysicsFreeJoint changed = free;
			changed.twistLimits[0] = changed.twistLimits[1] = joint.twistLimit;
			changed.twistLimits[0].value = -joint.twistLimit.value;
			joint.setFree(changed);
		}

		return;

	case kFreeSwing1Limit:
	case kFreeSwing2Limit: {
		const int swing = prop - kFreeSwing1Limit;
		if (checkLimit(value, joint.swingLimits[swing])) {
			PhysicsFreeJoint changed = free;
			changed.swingLimits[swing] = joint.swingLimits[swing];
			joint.setFree(changed);
		}

		return;
	}

	case kFreeDrivePosition:
		if (checkVector(value, free.drivePosition))
			joint.drivePosition = free.drivePosition;
		return;

	case kFreeDriveOrientation: {
		float angle;
		if (!checkRotation(value, vector, angle))
			return;

		if (vector.length() == 0) {
			g_lingo->lingoError("Invalid parameter");
			return;
		}

		free.driveOrientation = makeQuaternion(vector, angle);
		joint.driveAxis = vector;
		joint.driveAngle = angle;
		return;
	}

	case kFreeDriveLinearVelocity:
		checkVector(value, free.driveLinearVelocity);
		return;

	case kFreeDriveAngularVelocity:
		checkVector(value, free.driveAngularVelocity);
		return;

	default:
		break;
	}

	if (prop >= kFreeAxisMotion && prop <= kFreeSwing2Motion) {
		int motion;
		if (checkSymbol(value, motionNames, motion)) {
			PhysicsFreeJoint changed = free;
			changed.motions[prop - kFreeAxisMotion] = joint.motions[prop - kFreeAxisMotion] = (PhysicsFreeJoint::Motion)motion;
			joint.setFree(changed);
		}

		return;
	}

	Common::Array<Datum> list;
	PhysicsFreeJoint::Drive drive;
	if (!checkListOf(value, 4, list))
		return;

	if (list[0].type != SYMBOL) {
		g_lingo->lingoError("Symbol expected");
		return;
	}

	const int type = findName(driveTypes, list[0].asString());
	if (type < 0) {
		g_lingo->lingoError("Property not found");
	} else if (checkNumber(list[1], drive.stiffness) && checkNumber(list[2], drive.damping) && checkNumber(list[3], drive.forceLimit)) {
		drive.isOn = true;
		drive.isVelocity = type == 1;
		free.drives[prop - kFreeAxisDrive] = drive;
	}
}

// joint.linearLimit[#damping] = 5, only of the ones made with createD6Joint(). With a number as
// the index it does nothing, also for the lists of the others.
static void m_setPart(int nargs) {
	const Datum value = g_lingo->pop();
	const Datum part = g_lingo->pop();
	const Common::String name = g_lingo->pop().asString();
	DynamicsJointObject *me = static_cast<DynamicsJointObject *>(g_lingo->_state->me.u.obj);
	Datum list = me->hasProp(name) ? me->getProp(name) : Datum();
	if (list.type == ARRAY && !areDrivesHidden() && me->_joint->type == DynamicsJoint::kSixWays && part.asInt() >= 1 && part.asInt() <= 2) {
		list.u.farr->arr[part.asInt() - 1] = value;	// The driveOrientation
		me->setProp(name, list);
	} else if (list.type != PARRAY && me->_joint->type == DynamicsJoint::kSixWays) {
		g_lingo->lingoError("Handler not found in object");
	} else if (list.type == PARRAY && part.type == SYMBOL && me->_joint->type == DynamicsJoint::kSixWays) {
		for (auto &it : list.u.parr->arr) {
			if (!it.p.asString().equalsIgnoreCase(part.asString()))
				continue;

			if (it.p.asString().equalsIgnoreCase(driveParts[0])) {
				if (findName(driveTypes, value.asString()) < 0)
					break;
			} else if (!isNumber(value)) {
				g_lingo->lingoError("Handler not found in object");
				break;
			}

			it.v = value;
			me->setProp(name, list);
			break;
		}
	}

	g_lingo->pushVoid();
}

static const MethodProto jointMethods[] = {
	{ "setProp",	m_setPart,	3, 3, 1100 },
	{ nullptr, nullptr, 0, 0, 0 }
};

Symbol DynamicsJointObject::getMethod(const Common::String &methodName) {
	return findMethod(jointMethods, methodName, this);
}

// The member

static Datum makeJoint(const DynamicsWorldPtr &world, const DynamicsJointPtr &joint) {
	return Datum(new DynamicsJointObject(world, joint));
}

// Of the type or, for -1, all constraints
static Datum makeJoints(const DynamicsWorldPtr &world, int type) {
	Datum list = makeList();
	if (world)
		for (auto &it : world->joints)
			if (type < 0 ? it->type != DynamicsJoint::kSpring : it->type == type)
				list.u.farr->arr.push_back(makeJoint(world, it));
	return list;
}

// Reports an error, and returns nullptr, if it is none
static DynamicsJointDescObject *getDesc(const Datum &value) {
	DynamicsJointDescObject *desc = value.type == OBJECT ? dynamic_cast<DynamicsJointDescObject *>(value.u.obj) : nullptr;
	if (!desc)
		reportError("Wrong type");
	return desc;
}

static void addJoint(const DynamicsWorldPtr &world, const DynamicsJointPtr &joint) {
	joint->name.toLowercase();
	if (!world || !joint->isValid() || world->findJoint(joint->name)) {
		reportError("Error");
		return;
	}

	joint->update();
	world->joints.push_back(joint);
	g_lingo->push(makeJoint(world, joint));
}

static DynamicsJointPtr makeJointOf(const DynamicsJointDescObject &desc, DynamicsJoint::Type type) {
	DynamicsJointPtr joint(new DynamicsJoint(type));
	if (type == DynamicsJoint::kLinear)
		joint->joint = Common::SharedPtr<PhysicsJoint>(new PhysicsFreeJoint());
	else
		joint->joint = Common::SharedPtr<PhysicsJoint>(new PhysicsDistanceJoint());

	joint->name = desc._name;
	joint->stiffness = desc._stiffness;
	joint->damping = desc._damping;
	for (int i = 0; i < 2; i++) {
		joint->bodies[i] = desc._bodies[i];
		joint->points[i] = desc._points[i];
	}

	return joint;
}

static void addDistance(const DynamicsJointPtr &joint, PhysicsDistanceJoint::Mode mode, float length) {
	if (length < 0 || joint->stiffness < 0 || joint->damping < 0) {
		reportError("Error");
		return;
	}
	joint->getDistance().mode = mode;
	joint->getDistance().length = length;
	addJoint(getWorld(), joint);
}

// createSpring(desc, #kDuringExpansion, #kDuringCompression or #kBoth, restLength)
void PhysicsXtra::m_createSpring(int nargs) {
	Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() < 2) {
		reportError("Wrong number of parameters");
		return;
	}

	args.resize(3);
	const DynamicsJointDescObject *desc = getDesc(args[0]);
	int mode;
	float length;
	if (desc && checkSymbol(args[1], forceModes, mode) && checkNumber(args[2], length))
		addDistance(makeJointOf(*desc, DynamicsJoint::kSpring), (PhysicsDistanceJoint::Mode)mode, length);
}

// createAngularJoint(desc, length)
void PhysicsXtra::m_createAngularJoint(int nargs) {
	Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.empty()) {
		reportError("Wrong number of parameters");
		return;
	}

	args.resize(2);
	const DynamicsJointDescObject *desc = getDesc(args[0]);
	float length;
	if (desc && checkNumber(args[1], length))
		addDistance(makeJointOf(*desc, DynamicsJoint::kAngular), PhysicsDistanceJoint::kAlways, length);
}

// createLinearJoint(desc, [axis, angle])
void PhysicsXtra::m_createLinearJoint(int nargs) {
	Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.empty()) {
		reportError("Wrong number of parameters");
		return;
	}

	args.resize(2);
	const DynamicsJointDescObject *desc = getDesc(args[0]);
	Vec axis;
	float angle;
	if (!desc || !checkRotation(args[1], axis, angle))
		return;

	const DynamicsJointPtr joint = makeJointOf(*desc, DynamicsJoint::kLinear);
	if (axis.length() == 0 || joint->damping < 0) {
		reportError("Error");
		return;
	}

	joint->axis = axis;
	joint->angle = angle;
	joint->getFree().driveOrientation = makeQuaternion(axis, fmodf(angle, 360));
	addJoint(getWorld(), joint);
}

// createD6Joint(name, objectA, objectB, globalAnchor)
void PhysicsXtra::m_createD6Joint(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 4) {
		reportError("Wrong number of parameters");
		return;
	}

	DynamicsJointPtr joint(new DynamicsJoint(DynamicsJoint::kSixWays));
	Vec anchor;
	if (!checkString(args[0]))
		return;

	for (int i = 0; i < 2; i++) {
		// These can also be given by their names
		if (world && args[1 + i].type == STRING)
			joint->bodies[i] = world->findBody(args[1 + i].asString());
		else if (!checkBody(args[1 + i], joint->bodies[i]))
			return;
	}

	if (!checkVector(args[3], anchor)) {
		g_lingo->pushVoid();
		return;
	}

	joint->name = args[0].asString();
	joint->joint = Common::SharedPtr<PhysicsJoint>(new PhysicsFreeJoint());
	joint->update();
	joint->setAnchor(anchor);
	for (int i = 0; i < 2; i++)
		joint->getFree().setFrame(i, Vec(0, 0, 1), Vec(1, 0, 0));
	addJoint(world, joint);
}

static void getJoint(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.empty() || args[0].type != STRING) {
		reportError("String expected");
		return;
	}

	const DynamicsWorldPtr world = getWorld();
	const DynamicsJointPtr joint = world ? world->findJoint(args[0].asString()) : DynamicsJointPtr();
	g_lingo->push(joint ? makeJoint(world, joint) : Datum());
}

void PhysicsXtra::m_getSpring(int nargs) {
	getJoint(nargs);
}

void PhysicsXtra::m_getConstraint(int nargs) {
	getJoint(nargs);
}

void PhysicsXtra::m_getSprings(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(makeJoints(getWorld(), DynamicsJoint::kSpring));
}

// getConstraints(), or only the ones of #angularJoint, #linearJoint or #d6joint
void PhysicsXtra::m_getConstraints(int nargs) {
	static const char *const types[] = { "angularJoint", "linearJoint", "d6joint", nullptr };

	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.empty()) {
		g_lingo->push(makeJoints(getWorld(), -1));
	} else if (args[0].type != SYMBOL) {
		reportError("Symbol expected");
	} else {
		const int type = findName(types, args[0].asString());
		g_lingo->push(type < 0 ? makeList() : makeJoints(getWorld(), DynamicsJoint::kAngular + type));
	}
}

// By its name or itself. deleteConstraint() also takes the name of a spring.
static void deleteJoint(int nargs, bool isSpring) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	const Datum value = args.empty() ? Datum() : args[0];
	const bool isOld = g_director->getVersion() < 1150;
	const DynamicsJointObject *object = value.type == OBJECT ? dynamic_cast<DynamicsJointObject *>(value.u.obj) : nullptr;
	DynamicsJointPtr joint;
	if (object) {
		joint = object->_joint;

		if (!world || joint->isRemoved) {
			reportError("Error");
			return;
		}

		if ((joint->type == DynamicsJoint::kSpring) != isSpring) {
			reportError("Invalid parameter");
			return;
		}
	} else if (value.type == STRING) {
		joint = world ? world->findJoint(value.asString()) : DynamicsJointPtr();

		const bool isOther = joint && isSpring && joint->type != DynamicsJoint::kSpring;
		if ((!joint && isSpring) || ((!joint || isOther) && isOld)) {
			reportError("Error");
			return;
		}

		if (isOther)
			joint.reset();
	} else {
		reportError("Wrong type");
		return;
	}

	if (joint)
		world->removeJoint(joint);
	g_lingo->push(isOld ? Datum() : Datum(joint ? 1 : 0));
}

void PhysicsXtra::m_deleteSpring(int nargs) {
	deleteJoint(nargs, true);
}

void PhysicsXtra::m_deleteConstraint(int nargs) {
	deleteJoint(nargs, false);
}

} // End of namespace Director
