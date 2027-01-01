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

/**************************************************
 *
 * USED IN:
 * Shipped with Director 11-12
 *
 **************************************************/

/*************************************
 *
 * The Xtra Physics, D11+: rigid bodies for the models of a shockwave3d member.
 *
 * Differences to Director:
 * - The vertices of #convexShape and #concaveShape have another order in the
 *   properties of a body, and each one is there only once.
 * - #convexDecomposed: deeper than 4 cuts, Director also gets thin boxes from
 *   flat pieces.
 * - axisAffinity rounds very small numbers to 0 in Director, here it is only kept.
 * - The bodies which rayCastAll() finds have another order.
 *
 * Not implemented:
 * - Templates made by addProxyTemplate() are not saved with the 3D member.
 *
 *************************************/

#include "common/system.h"

#include "director/director.h"
#include "director/lingo/xtras-cast/physicsvalues.h"
#include "director/lingo/xtras-cast/physicsworld.h"
#include "director/lingo/xtras-cast/physicsxtra.h"
#include "director/lingo/xtras-cast/shockwave3dobject.h"
#include "director/lingo/xtras-cast/shockwave3dxtra.h"

namespace Director {

using namespace PhysicsValues;
using namespace PhysicsXtra;

typedef Math::Vector3d Vec;

// How long a body has to be slow until it sleeps, and the slowest turn which wakes it
static const float kSleepTime = 0.4f;
static const float kSleepAngularVelocity = 0.15f;

static const char *const valueNames[] = {
	"friction", "restitution", "linearDamping", "angularDamping", "contactTolerance", "sleepThreshold", "sleepMode", nullptr
};

static bool hasPair(const DynamicsWorld::PairList &list, const PhysicsBody &a, const PhysicsBody &b) {
	return Common::find(list.begin(), list.end(), DynamicsWorld::Pair(&a, &b)) != list.end();
}

void DynamicsBody::setValue(int value, float number) {
	values[value] = number;

	switch (value) {
	case kValueFriction:
		friction = number;
		break;
	case kValueRestitution:
		restitution = number;
		break;
	case kValueLinearDamping:
		linearDamping = number;
		break;
	case kValueAngularDamping:
		angularDamping = number;
		break;
	case kValueContactTolerance:
		tolerance = number;
		break;
	case kValueSleepThreshold:
		(values[kValueSleepMode] ? sleepVelocity : sleepEnergy) = number;
		break;
	default:
		break;
	}
}

void DynamicsBody::applyPending() {
	if (isStopping) {	// The forces wait until it is active again
		stop();
		isActive = isStopping = isPushed = isMoved = false;
		impulse = angularImpulse = Vec();
		return;
	}

	const bool isSleeping = !isActive && !isPushed, wasPushed = isPushed;
	if (isMoved && !isPinned)
		activate();
	isPushed = isMoved = false;
	if (isSleeping)
		return;

	// A push of zero keeps it awake as well
	if (wasPushed && !isPinned) {
		activate();
		restTime = 0;
	}

	if (impulse == Vec() && angularImpulse == Vec() && waitingForce == Vec() && waitingTorque == Vec())
		return;

	if (!isPinned && !isFixed) {
		activate();
		force = waitingForce;
		torque = waitingTorque;
		applyImpulse(impulse);
		applyAngularImpulse(angularImpulse);
	}

	impulse = angularImpulse = waitingForce = waitingTorque = Vec();
}

DynamicsBodyPtr DynamicsWorld::findBody(const Common::String &name) const {
	for (auto &it : _bodies)
		if (it->name.equalsIgnoreCase(name))
			return it.staticCast<DynamicsBody>();
	return DynamicsBodyPtr();
}

void DynamicsWorld::removeBody(const DynamicsBodyPtr &body) {
	body->isRemoved = true;
	body->userData = Datum();
	for (int i = _bodies.size() - 1; i >= 0; i--)
		if (_bodies[i].get() == body.get())
			_bodies.remove_at(i);
	for (auto &it : cloths)
		it->detach(*body);

	setPairs(disabledPairs, body.get(), nullptr, false);
	setPairs(reportedPairs, body.get(), nullptr, false);
	for (int i = joints.size() - 1; i >= 0; i--)
		if (joints[i]->bodies[0].get() == body.get() || joints[i]->bodies[1].get() == body.get())
			removeJoint(joints[i]);

	_contacts.clear();	// They may be of this body
}

void DynamicsWorld::clear() {
	while (!_bodies.empty())
		removeBody(_bodies.back().staticCast<DynamicsBody>());
	while (!controllers.empty())
		removeController(controllers.back());
	while (!cloths.empty())
		removeCloth(cloths.back());

	bodyHits.clear();
	controllerHits.clear();
	callback.clear();
	bodyHitCallback.clear();
	controllerHitCallback.clear();
}

void DynamicsCallback::set(const Common::Array<Datum> &args) {
	name = args[0].asString();
	script = args.size() > 1 ? args[1] : Datum();
}

void DynamicsCallback::call(const Datum &list) const {
	const DynamicsCallback handler = *this;	// It may register another one
	const bool hasScript = handler.script.type == OBJECT;
	if (hasScript)
		g_lingo->push(handler.script);
	g_lingo->push(list);
	g_lingo->executeHandler(handler.name, hasScript ? 2 : 1);
}

void DynamicsWorld::setPairs(PairList &list, const DynamicsBody *a, const DynamicsBody *b, bool isAdded) const {
	for (int i = list.size() - 1; i >= 0; i--) {
		const Pair &it = list[i];
		if ((!a || it.bodies[0] == a || it.bodies[1] == a) && (!b || it.bodies[0] == b || it.bodies[1] == b))
			list.remove_at(i);
	}

	if (!isAdded)
		return;

	for (uint i = 0; i < _bodies.size(); i++) {
		for (uint j = i + 1; j < _bodies.size(); j++) {
			const PhysicsBody *first = _bodies[i].get(), *second = _bodies[j].get();
			if ((!a || first == a || second == a) && (!b || first == b || second == b))
				list.push_back(Pair(first, second));
		}
	}
}

bool DynamicsWorld::canCollide(const PhysicsBody &a, const PhysicsBody &b) {
	return !hasPair(disabledPairs, a, b);
}

void DynamicsWorld::countRest(PhysicsBody &body, float step) {
	const DynamicsBody &it = static_cast<DynamicsBody &>(body);
	bool isSlow;
	if (it.values[kValueSleepMode])
		isSlow = body.linearVelocity.length() < it.sleepVelocity && body.angularVelocity.length() < kSleepAngularVelocity;
	else
		isSlow = (Vec::dotProduct(body.linearVelocity, body.linearVelocity) * body.mass + Vec::dotProduct(body.angularVelocity, body.getAngularMomentum())) * 0.5f <= it.sleepEnergy;
	body.restTime = isSlow ? body.restTime + step : 0;
}

// Bodies which are joined or touch each other only fall asleep together
void DynamicsWorld::fallAsleep() {
	PairList pairs;
	for (auto &it : joints)
		pairs.push_back(Pair(it->bodies[0].get(), it->bodies[1].get()));
	for (auto &it : _contacts)
		pairs.push_back(Pair(it.bodies[0], it.bodies[1]));

	Common::Array<const PhysicsBody *> restless;
	for (auto &it : _bodies)
		if (it->canMove() && it->isActive && it->restTime < kSleepTime)
			restless.push_back(it.get());

	for (uint i = 0; i < restless.size(); i++) {
		for (auto &it : pairs) {
			const PhysicsBody *other = it.bodies[0] == restless[i] ? it.bodies[1] : it.bodies[1] == restless[i] ? it.bodies[0] : nullptr;
			if (other && other->canMove() && other->isActive && Common::find(restless.begin(), restless.end(), other) == restless.end())
				restless.push_back(other);
		}
	}

	for (auto &it : _bodies) {
		if (!it->canMove() || !it->isActive || Common::find(restless.begin(), restless.end(), it.get()) != restless.end())
			continue;

		it->isActive = false;
		it->stop();
	}
}

void DynamicsWorld::wakeTouching(DynamicsBody &body, const DynamicsBody *partner) {
	body.updateWorld();

	for (auto &it : _bodies) {
		if (it->isFixed == body.isFixed || (partner && it.get() != partner) || !canCollide(*it, body))
			continue;

		Common::Array<PhysicsContact> contacts;
		it->updateWorld();
		collide(*it, body, 0, contacts);
		if (!contacts.empty())
			(body.isFixed ? *it.staticCast<DynamicsBody>() : body).isPushed = true;
	}
}

static bool isSurfaceValue(int index) {
	return index == kValueFriction || index == kValueRestitution || index == kValueContactTolerance;
}

// Lingo

static const char *const bodyProps[] = {
	"name", "model", "position", "orientation", "mass", "linearVelocity", "angularVelocity", "linearMomentum", "angularMomentum",
	"centerOfMass", "isPinned", "isSleeping", "properties", "shape", "type", "userData", "collisionGroup", "axisAffinity", nullptr
};
enum {
	kBodyName, kBodyModel, kBodyPosition, kBodyOrientation, kBodyMass, kBodyLinearVelocity, kBodyAngularVelocity, kBodyLinearMomentum, kBodyAngularMomentum,
	kBodyCenterOfMass, kBodyIsPinned, kBodyIsSleeping, kBodyProperties, kBodyShape, kBodyType, kBodyUserData, kBodyCollisionGroup, kBodyAxisAffinity
};

namespace {

// What the handler of registerCollisionCallback() gets a list of
class DynamicsReportObject : public ValueObject<DynamicsReportObject> {
public:
	DynamicsReportObject(const DynamicsWorldPtr &world, const DynamicsReport &report) : ValueObject("PhysicsCollisionReport"), _world(world), _report(report) {}

	Common::String asString() override { return "(Contact Report)"; }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;

private:
	DynamicsWorldPtr _world;
	DynamicsReport _report;
};

} // End of anonymous namespace

bool DynamicsBodyObject::hasProp(const Common::String &propName) {
	return !_body->isRemoved && (findName(bodyProps, propName) >= 0 || findName(valueNames, propName) >= 0);
}

Datum PhysicsXtra::makeBody(const DynamicsWorldPtr &world, const PhysicsBodyPtr &body) {
	if (body.staticCast<DynamicsBody>()->terrain)
		return makeTerrain(world, body.staticCast<DynamicsBody>());
	return Datum(new DynamicsBodyObject(world, body.staticCast<DynamicsBody>()));
}

static Datum makeSleepMode(float value) {
	return makeSymbol(value ? "linearVelocity" : "energy");
}

// Returns false if it is not a value for it
static bool getValue(int value, const Datum &datum, float &number) {
	if (value != kValueSleepMode) {
		number = datum.asFloat();
		return isNumber(datum);
	}
	const Common::String mode = datum.asString();
	number = mode.equalsIgnoreCase("linearVelocity") ? 1 : 0;
	return datum.type == SYMBOL && (number || mode.equalsIgnoreCase("energy"));
}

void PhysicsXtra::addProp(Datum &list, const char *name, const Datum &value) {
	list.u.parr->arr.push_back(PCell(makeSymbol(name), value));
}

Datum PhysicsXtra::makePropList() {
	Datum d;
	d.type = PARRAY;
	d.u.parr = new PArray;
	return d;
}

static Datum makeShapeProps(const PhysicsShape &shape) {
	Datum list = makePropList();
	switch (shape.type) {
	case PhysicsShape::kBox:
		addProp(list, "length", Datum(shape.size.z()));
		addProp(list, "width", Datum(shape.size.x()));
		addProp(list, "height", Datum(shape.size.y()));
		addProp(list, "center", makeVector(shape.center));
		break;

	case PhysicsShape::kSphere:
		addProp(list, "radius", Datum(shape.radius));
		addProp(list, "center", makeVector(shape.center));
		break;

	default: {
		Datum vertices = makeList(), faces = makeList();
		for (auto &it : shape.vertices)
			vertices.u.farr->arr.push_back(makeVector(it));

		for (auto &it : shape.faces) {
			for (uint i = 1; i + 1 < it.vertices.size(); i++) {
				Datum corners = makeList(), face = makePropList();
				corners.u.farr->arr.push_back(Datum((int)it.vertices[0] + 1));
				corners.u.farr->arr.push_back(Datum((int)it.vertices[i] + 1));
				corners.u.farr->arr.push_back(Datum((int)it.vertices[i + 1] + 1));
				addProp(face, "vertices", corners);
				faces.u.farr->arr.push_back(face);
			}
		}

		addProp(list, "numVertices", Datum((int)vertices.u.farr->arr.size()));
		addProp(list, "numFaces", Datum((int)faces.u.farr->arr.size()));
		addProp(list, "vertexList", vertices);
		addProp(list, "face", faces);
		break;
	}
	}

	return list;
}

Datum DynamicsBodyObject::getProp(const Common::String &propName) {
	static const char *const shapes[] = { "box", "sphere", "convex", "concave" };

	const DynamicsBody &body = *_body;
	switch (findName(bodyProps, propName)) {
	case kBodyName:
		return Datum(body.name);
	case kBodyModel:
		return Datum(new Shockwave3DObject(_world->models, Shockwave3DObject::kModel, body.model));
	case kBodyPosition:
		return makeVector(body.position);
	case kBodyOrientation:
		return makeRotation(body.rotation);
	case kBodyMass:
		return Datum(body.shownMass);
	case kBodyLinearVelocity:
		return makeVector(body.linearVelocity);
	case kBodyAngularVelocity:
		return makeVector(body.angularVelocity);
	case kBodyLinearMomentum:
		return makeVector(body.linearVelocity * body.mass);
	case kBodyAngularMomentum:
		return makeVector(body.getAngularMomentum());
	case kBodyCenterOfMass:
		return makeVector(body.centerOfMass);
	case kBodyIsPinned:
		return Datum(body.isPinned);
	case kBodyIsSleeping:
		return Datum(body.isFixed || body.isShownAsleep);
	case kBodyProperties:
		return makeShapeProps(*body.shape);
	case kBodyShape:
		return makeSymbol(shapes[body.shape->type]);
	case kBodyType:
		return makeSymbol(body.isFixed ? "static" : "dynamic");
	case kBodyUserData:
		return body.userData;
	case kBodyCollisionGroup:
		return body.collisionGroup;
	case kBodyAxisAffinity:
		return Datum(body.axisAffinity ? 1 : 0);
	default: {
		const int value = findName(valueNames, propName);
		return value == kValueSleepMode ? makeSleepMode(body.values[value]) : Datum(body.values[value]);
	}
	}
}

void DynamicsBodyObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	DynamicsBody &body = *_body;
	Vec vector;
	const int prop = findName(bodyProps, propName);
	switch (prop) {
	case kBodyPosition:
	case kBodyOrientation: {
		const Vec position = body.position;
		const Math::Quaternion rotation = body.rotation;
		if (prop == kBodyPosition ? !getVector(value, body.position) : !getRotation(value, body.rotation))
			break;

		body.isMoved |= position != body.position || !(rotation == body.rotation);
		body.updateModel(*_world->models);
		break;
	}

	case kBodyMass:
		if (isNumber(value)) {
			body.shownMass = value.asFloat();
			if (body.shownMass <= 0)
				break;

			// What is waiting acts on the mass of before
			const float factor = body.shownMass / body.mass;
			body.impulse *= factor;
			body.angularImpulse *= factor;
			body.waitingForce *= factor;
			body.waitingTorque *= factor;
			body.mass = body.shownMass;
		}
		break;

	case kBodyLinearVelocity:
	case kBodyLinearMomentum:
		if (!getVector(value, vector) || body.isFixed || body.isPinned || (prop == kBodyLinearMomentum && body.shownMass == 0))
			break;

		body.linearVelocity = prop == kBodyLinearVelocity ? vector : vector * (1 / body.mass);
		body.impulse = Vec();	// Not the forces
		if (body.linearVelocity.length() > body.sleepVelocity)
			body.activate();
		break;

	case kBodyAngularVelocity:
	case kBodyAngularMomentum:
		if (!getVector(value, vector) || body.isFixed || body.isPinned)
			break;

		if (prop == kBodyAngularVelocity)
			body.angularVelocity = vector;
		else
			body.setAngularMomentum(vector);

		body.angularImpulse = Vec();
		if (body.angularVelocity.length() > kSleepAngularVelocity)
			body.activate();
		break;

	case kBodyCenterOfMass:
		getVector(value, body.centerOfMass);
		body.isMoved = true;
		break;

	case kBodyIsPinned:
	case kBodyIsSleeping: {
		if (body.isFixed)
			break;

		const bool isStopped = value.asInt() != 0;
		if (prop == kBodyIsPinned) {
			body.isPinned = isStopped;
		} else {
			body.isStopping = isStopped;
			body.isPushed |= !isStopped;
			body.isStirred |= !isStopped && body.isPinned;
			break;
		}

		if (isStopped) {
			body.stop();
			body.isActive = false;
			body.isStirred = true;
		} else {
			body.activate();
		}
		break;
	}

	case kBodyUserData:
		body.userData = value;
		break;

	case kBodyCollisionGroup:
		body.collisionGroup = value;
		break;

	case kBodyAxisAffinity:
		if (value.type != INT && value.type != FLOAT && value.type != VOID)
			g_lingo->lingoError("Integer expected");
		else
			body.axisAffinity = value.type != VOID && value.asInt() != 0;
		break;

	case -1: {
		const int index = findName(valueNames, propName);
		float number;
		if (index >= 0 && getValue(index, value, number)) {
			const bool isChanged = body.values[index] != number;
			body.setValue(index, number);
			body.isOwnValue[index] = true;
			if (isChanged && isSurfaceValue(index))
				_world->wakeTouching(body);
		}
		break;
	}

	default:
		g_lingo->lingoError("Cannot set this property");
		break;
	}
}

// Forces and impulses have an effect with the next simulate(). The vector is
// one of the world, the point one of the body.
template<bool isImpulse, bool isAngular>
static void m_push(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	DynamicsBody &body = *static_cast<DynamicsBodyObject *>(g_lingo->_state->me.u.obj)->_body;
	Vec vector, point;
	if (checkVector(args.empty() ? Datum() : args[0], vector) && !body.isFixed) {
		body.isPushed = true;

		if (isAngular)
			(isImpulse ? body.angularImpulse : body.waitingTorque) += vector;
		else
			(isImpulse ? body.impulse : body.waitingForce) += vector;
		if (!isAngular && args.size() > 1 && checkVector(args[1], point))
			(isImpulse ? body.angularImpulse : body.waitingTorque) += Vec::crossProduct(body.toWorld(point) - body.getMassPoint(), vector);
	}

	g_lingo->pushVoid();
}

// Only moves it if there is nothing else, and returns whether it did
static void m_attemptMoveTo(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	DynamicsBodyObject *me = static_cast<DynamicsBodyObject *>(g_lingo->_state->me.u.obj);
	DynamicsBody &body = *me->_body;
	Vec position;
	bool isMoved = false;

	if (args.empty() || (args.size() > 1 && !isNumber(args[1]))) {
		g_lingo->push(Datum(0));
		return;
	}

	if (checkVector(args[0], position) && !body.isRemoved) {
		isMoved = !me->_world->isBlocked(body, position, body.rotation);

		if (isMoved) {
			body.position = position;
			body.updateModel(*me->_world->models);
			body.isMoved = true;
		}
	}

	g_lingo->push(Datum(isMoved));
}

// setProp(#mass, 5), setProp(#orientation, 2, 90)
static void m_setBodyProp(int nargs) {
	if (nargs == 2) {
		LingoValues::m_setProp(nargs);
		return;
	}

	Datum value = g_lingo->pop();
	const int i = g_lingo->pop().asInt() - 1;
	const Common::String propName = g_lingo->pop().asString();
	AbstractObject *body = g_lingo->_state->me.u.obj;
	g_lingo->pushVoid();
	if (propName.equalsIgnoreCase("userData"))	// Director does nothing here
		return;

	if (propName.equalsIgnoreCase("orientation")) {
		Datum list = body->getProp(propName);
		if (i < 0 || i >= (int)list.u.farr->arr.size()) {
			g_lingo->lingoError("Object expected");
			return;
		}

		list.u.farr->arr[i] = value.type == VOID ? Datum(0) : value;
		value = list;
	}

	// The others have no elements, Director ignores the index
	if (body->hasProp(propName))
		body->setProp(propName, value);
	else
		g_lingo->lingoError("Handler not found in object");
}

static const MethodProto bodyMethods[] = {
	{ "applyAngularImpulse",	m_push<true, true>,		-1, 0, 1100 },
	{ "applyForce",				m_push<false, false>,	-1, 0, 1100 },
	{ "applyLinearImpulse",		m_push<true, false>,	-1, 0, 1100 },
	{ "applyTorque",			m_push<false, true>,	-1, 0, 1100 },
	{ "attemptMoveTo",			m_attemptMoveTo,		-1, 0, 1100 },
	{ "setProp",				m_setBodyProp,			2, 3, 1100 },
	{ nullptr, nullptr, 0, 0, 0 }
};

Symbol DynamicsBodyObject::getMethod(const Common::String &methodName) {
	return findMethod(bodyMethods, methodName, this);
}

static const char *const reportProps[] = { "objectA", "objectB", "contactPoints", "contactNormals", nullptr };

bool DynamicsReportObject::hasProp(const Common::String &propName) {
	return findName(reportProps, propName) >= 0;
}

Datum DynamicsReportObject::getProp(const Common::String &propName) {
	const int prop = findName(reportProps, propName);
	if (prop < 2)
		return makeBody(_world, _report.bodies[prop]);

	Datum list = makeList();
	if (prop == 3) {
		list.u.farr->arr.push_back(makeVector(_report.normal));
	} else {
		Datum points = makeList();
		for (auto &it : _report.points)
			points.u.farr->arr.push_back(makeVector(it));
		list.u.farr->arr.push_back(points);
	}

	return list;
}

// The pairs of bodies which are in the list, or the ones which are not. The second ones have
// terrains as if they were bodies.
static Datum makePairs(const DynamicsWorldPtr &world, const DynamicsWorld::PairList &list, bool isInList) {
	Datum result = makeList();
	const Common::Array<PhysicsBodyPtr> &bodies = world->_bodies;
	for (uint i = 0; i < bodies.size(); i++) {
		for (uint j = i + 1; j < bodies.size(); j++) {
			if (hasPair(list, *bodies[i], *bodies[j]) != isInList)
				continue;

			Datum pair = makeList();
			for (const auto &body : { bodies[i], bodies[j] })
				pair.u.farr->arr.push_back(isInList ? makeBody(world, body) : Datum(new DynamicsBodyObject(world, body.staticCast<DynamicsBody>())));
			result.u.farr->arr.push_back(pair);
		}
	}

	return result;
}

// The cast member

namespace PhysicsXtra {

CastMember *createCastMember(Cast *cast, uint16 castId, XtraCastMember *xtra) {
	return new PhysicsXtraCastMember(cast, castId, *xtra);
}

} // End of namespace PhysicsXtra

PhysicsXtraCastMember::PhysicsXtraCastMember(Cast *cast, uint16 castId, XtraCastMember &source) : XtraCastMember(cast, castId, source) {
}

static const char *const worldProps[] = {
	"isInitialized", "gravity", "scalingFactor", "timeStep", "timeStepMode", "subSteps", nullptr
};
enum {
	kWorldIsInitialized, kWorldGravity, kWorldScalingFactor, kWorldTimeStep, kWorldTimeStepMode, kWorldSubSteps
};

bool PhysicsXtraCastMember::hasProp(const Common::String &propName) {
	return findName(worldProps, propName) >= 0 || findName(valueNames, propName) >= 0 || XtraCastMember::hasProp(propName);
}

Datum PhysicsXtraCastMember::getProp(const Common::String &propName) {
	switch (findName(worldProps, propName)) {
	case kWorldIsInitialized:
		return Datum(_world ? 1 : 0);

	case kWorldGravity:
		return makeVector(_world ? _world->_gravity : Vec());

	case kWorldScalingFactor:
		return makeVector(_world ? _world->scalingFactor : Vec());

	case kWorldTimeStep:
		return Datum(_timeStep);

	case kWorldTimeStepMode:
		return makeSymbol(_isAutomatic ? "automatic" : "equal");

	case kWorldSubSteps:
		return Datum(_subSteps);

	default: {
		const int index = findName(valueNames, propName);
		if (index < 0)
			return XtraCastMember::getProp(propName);

		const float value = _world ? _world->values[index] : (index == kValueContactTolerance ? 0.01f : 0);
		return index == kValueSleepMode ? makeSleepMode(value) : Datum(value);
	}
	}
}

// Returns false if it is none
static bool getTimeStepMode(const Datum &value, bool &isAutomatic) {
	isAutomatic = value.asString().equalsIgnoreCase("automatic");
	return value.type == SYMBOL && (isAutomatic || value.asString().equalsIgnoreCase("equal"));
}

void PhysicsXtraCastMember::setProp(const Common::String &propName, const Datum &value, bool force) {
	bool isAutomatic;
	switch (findName(worldProps, propName)) {
	case kWorldGravity:
		if (_world && getVector(value, _world->_gravity))
			for (auto &it : _world->_bodies)
				it.staticCast<DynamicsBody>()->isPushed = true;
		break;

	case kWorldTimeStep:
		if (isNumber(value))
			_timeStep = value.asFloat();
		break;

	case kWorldTimeStepMode:
		if (getTimeStepMode(value, isAutomatic))
			_isAutomatic = isAutomatic;
		break;

	case kWorldSubSteps:
		if (isNumber(value))
			_subSteps = value.asInt();
		break;

	case -1: {
		const int index = findName(valueNames, propName);
		float number;
		if (index < 0) {
			XtraCastMember::setProp(propName, value, force);
		} else if (_world && getValue(index, value, number)) {
			_world->values[index] = number;

			for (auto &it : _world->_bodies) {
				DynamicsBody &body = *it.staticCast<DynamicsBody>();
				if (body.isOwnValue[index])
					continue;

				const bool isChanged = body.values[index] != number;
				body.setValue(index, number);
				if (isChanged && isSurfaceValue(index))
					_world->wakeTouching(body);
			}
		}
		break;
	}

	default:
		g_lingo->lingoError("Cannot set this property");
		break;
	}
}

void PhysicsXtraCastMember::init(const Common::SharedPtr<W3DWorld> &models, const Vec &scalingFactor, bool isAutomatic, float timeStep, int subSteps) {
	destroy();
	_world = DynamicsWorldPtr(new DynamicsWorld());
	_world->models = models;
	_world->scalingFactor = scalingFactor;	// Has no effect in Director either
	_isAutomatic = isAutomatic;
	_timeStep = timeStep;
	_subSteps = subSteps;

	_lastTime = g_system->getMillis();
}

void PhysicsXtraCastMember::destroy() {
	if (_world)
		_world->clear();
	_world.reset();
}

static PhysicsXtraCastMember *getMember() {
	return static_cast<PhysicsXtraCastMember *>(g_lingo->_state->me.u.obj);
}

DynamicsWorldPtr PhysicsXtra::getWorld() {
	return getMember()->_world;
}

void PhysicsXtra::reportError(const char *error) {
	g_lingo->lingoError("%s", error);
	g_lingo->pushVoid();
}

// init(3D member, scalingFactor, #equal or #automatic, timeStep, subSteps)
static void m_init(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 5) {
		reportError("Wrong number of parameters");
		return;
	}

	Shockwave3DXtraCastMember *models = getWorldMember(args[0]);
	Vec scale;
	if (!models || !checkVector(args[1], scale)) {
		g_lingo->pushVoid();
		return;
	}

	bool isAutomatic;
	const bool isValid = getTimeStepMode(args[2], isAutomatic);
	if (isValid)
		getMember()->init(models->_world, scale, isAutomatic, args[3].asFloat(), args[4].asInt());
	g_lingo->push(Datum(isValid));
}

static void m_destroy(int nargs) {
	g_lingo->dropStack(nargs);
	getMember()->destroy();
	g_lingo->pushVoid();
}

// Returns what the handler has to be told
Common::Array<DynamicsReport> DynamicsWorld::simulate(float duration, int count) {
	for (auto &it : _bodies)
		it.staticCast<DynamicsBody>()->applyPending();
	fallAsleep();

	Common::Array<DynamicsReport> reports;
	for (int step = 0; step < count; step++) {
		Common::Array<PhysicsCloth::Place> places;
		if (!cloths.empty())
			for (auto &it : _bodies)
				places.push_back({ it->position, it->rotation });

		PhysicsSpace::step(duration / count);
		for (auto &it : cloths)
			it->step(_bodies, places, _gravity, duration / count);
		if (callback.name.empty())
			continue;

		for (uint i = 0; i < _contacts.size();) {
			PhysicsBody *const *bodies = _contacts[i].bodies;
			DynamicsReport report;
			report.normal = _contacts[i].normal;

			const uint first = i;
			for (; i < _contacts.size() && _contacts[i].bodies[0] == bodies[0] && _contacts[i].bodies[1] == bodies[1]; i++)
				report.points.push_back(_contacts[i].point);
			if (!hasPair(reportedPairs, *_contacts[first].bodies[0], *_contacts[first].bodies[1]))
				continue;

			for (auto &it : _bodies)
				for (int j = 0; j < 2; j++)
					if (it.get() == _contacts[first].bodies[j])
						report.bodies[j] = it.staticCast<DynamicsBody>();

			reports.push_back(report);
		}
	}

	time += duration;

	for (auto &it : _bodies) {
		DynamicsBody &body = *it.staticCast<DynamicsBody>();
		body.isShownAsleep = !body.isActive && !body.isStirred;
		body.isStirred = false;
		it->force = it->torque = Vec();
		if (!it->isFixed)
			it->updateModel(*models);
	}
	return reports;
}

static void m_simulate(int nargs) {
	g_lingo->dropStack(nargs);
	PhysicsXtraCastMember *member = getMember();
	const DynamicsWorldPtr world = member->_world;
	g_lingo->push(Datum(world ? 1 : 0));
	if (!world)
		return;

	const uint32 now = g_system->getMillis();
	const float duration = member->_isAutomatic ? (now - member->_lastTime) * 0.001f : member->_timeStep;
	member->_lastTime = now;
	if (world->isPaused || duration <= 0 || member->_subSteps <= 0)
		return;

	const Common::Array<DynamicsReport> reports = world->simulate(duration, member->_subSteps);
	const bool hasControllers = world->showControllers();
	if (!world->showCloths() || !hasControllers) {
		g_lingo->pop();
		g_lingo->push(Datum(0));
	}

	const Common::Array<DynamicsHit> bodyHits = world->bodyHits, controllerHits = world->controllerHits;
	world->bodyHits.clear();
	world->controllerHits.clear();

	if (!reports.empty()) {
		Datum list = makeList();
		for (auto &it : reports)
			list.u.farr->arr.push_back(Datum(new DynamicsReportObject(world, it)));
		world->callback.call(list);
	}

	if (!bodyHits.empty() && !world->bodyHitCallback.name.empty())
		world->bodyHitCallback.call(makeHits(world, bodyHits));
	if (!controllerHits.empty() && !world->controllerHitCallback.name.empty())
		world->controllerHitCallback.call(makeHits(world, controllerHits));
}

template<bool isPaused>
static void m_setPaused(int nargs) {
	g_lingo->dropStack(nargs);
	if (getMember()->_world)
		getMember()->_world->isPaused = isPaused;
	g_lingo->pushVoid();
}

static void m_getSimulationTime(int nargs) {
	g_lingo->dropStack(nargs);
	g_lingo->push(Datum(getMember()->_world ? getMember()->_world->time : 0.0));
}

Datum PhysicsXtra::addBody(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body, const Common::String &name, bool isStatic) {
	body->name = name;
	body->name.toLowercase();
	body->isFixed = isStatic;
	body->values[kValueSleepMode] = world->values[kValueSleepMode];
	for (int i = 0; i < kValueCount; i++)
		body->setValue(i, world->values[i]);
	world->_bodies.push_back(body);
	return makeBody(world, body);
}

// createRigidBody(name, model, shape, #static or #dynamic [, #flipNormals])
static void m_createRigidBody(int nargs) {
	static const char *const shapes[] = { "box", "sphere", "convexShape", "concaveShape", nullptr };

	Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (!world) {
		reportError("Error");
		return;
	}

	while (args.size() < 4)
		args.push_back(Datum());
	const int shape = args[2].type == SYMBOL ? findName(shapes, args[2].asString()) : -1;
	const bool isStatic = args[3].asString().equalsIgnoreCase("static");
	if (shape < 0 || args[3].type != SYMBOL || (!isStatic && !args[3].asString().equalsIgnoreCase("dynamic"))) {
		reportError("Symbol expected");
		return;
	}

	const PhysicsShape::Type type = (PhysicsShape::Type)shape;
	if (args.size() > 4 && (type == PhysicsShape::kBox || type == PhysicsShape::kSphere)) {
		reportError("Four parameters expected");
		return;
	}

	const Common::String name = args[0].asString();
	const int node = W3DWorld::find(world->models->_nodes, args[1].asString());
	DynamicsBodyPtr body(new DynamicsBody());
	if (node < 0 || world->models->_nodes[node]->type != kW3DNodeModel || !world->models->getModelResource(*world->models->_nodes[node]) || !world->models->getModelResource(*world->models->_nodes[node])->hasMeshDeform || world->findBody(name) ||
			(type == PhysicsShape::kConcave && !isStatic) || !body->setModel(*world->models, world->models->_nodes[node], type, args.size() > 4)) {
		reportError("Error");
		return;
	}

	g_lingo->push(addBody(world, body, name, isStatic));
}

// A body can be given by its name or itself. Returns nullptr if there is none.
static DynamicsBodyPtr getBody(const DynamicsWorldPtr &world, const Datum &value) {
	if (value.type != OBJECT)
		return world->findBody(value.asString());
	if (const DynamicsBodyPtr terrain = getTerrain(world, value))
		return terrain;
	const DynamicsBodyObject *object = dynamic_cast<DynamicsBodyObject *>(value.u.obj);
	return object && !object->_body->isRemoved && object->_world.get() == world.get() ? object->_body : DynamicsBodyPtr();
}

static void m_deleteRigidBody(int nargs) {
	const Datum value = g_lingo->pop();
	const DynamicsWorldPtr world = getWorld();
	const bool isOld = g_director->getVersion() < 1150;
	if (world && getTerrain(world, value)) {	// Only its name is taken
		reportError("Error");
		return;
	}

	if (value.type != STRING && !(value.type == OBJECT && dynamic_cast<DynamicsBodyObject *>(value.u.obj))) {
		reportError("Wrong type");
		return;
	}

	const DynamicsBodyPtr body = world ? getBody(world, value) : DynamicsBodyPtr();
	if (!body && isOld) {
		reportError("Error");
		return;
	}

	if (body)
		world->removeBody(body);
	g_lingo->push(isOld ? Datum() : Datum(body ? 1 : 0));
}

static void m_getRigidBody(int nargs) {
	const Datum name = g_lingo->pop();
	const DynamicsWorldPtr world = getWorld();
	if (name.type != STRING) {
		reportError("String expected");
		return;
	}

	const DynamicsBodyPtr body = world ? world->findBody(name.asString()) : DynamicsBodyPtr();
	g_lingo->push(body && !body->terrain ? makeBody(world, body) : Datum());
}

template<bool isSleeping>
static void m_getRigidBodies(int nargs) {
	g_lingo->dropStack(nargs);
	const DynamicsWorldPtr world = getWorld();
	Datum list = makeList();
	if (world)
		for (auto &it : world->_bodies)
			if (!it.staticCast<DynamicsBody>()->terrain && (!isSleeping || it->isFixed || it.staticCast<DynamicsBody>()->isShownAsleep))
				list.u.farr->arr.push_back(makeBody(world, it));

	g_lingo->push(list);
}

static Datum makeHit(const DynamicsWorldPtr &world, const PhysicsHit &hit) {
	Datum list = makeList();
	list.u.farr->arr.push_back(makeBody(world, hit.body));
	list.u.farr->arr.push_back(makeVector(hit.point));
	list.u.farr->arr.push_back(makeVector(hit.normal));
	list.u.farr->arr.push_back(Datum(hit.distance));
	return list;
}

static bool isNearer(const PhysicsHit &a, const PhysicsHit &b) {
	return a.distance < b.distance;
}

// Returns [body, point, normal, distance], or a list of these
template<bool isClosest>
static void m_rayCast(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	Vec origin, direction;

	if (args.size() < 2 || (isClosest && args.size() > 2)) {
		reportError("Wrong number of parameters");
		return;
	}

	if (!checkVector(args[0], origin) || !checkVector(args[1], direction)) {
		g_lingo->pushVoid();
		return;
	}

	bool isSorted = false;
	if (args.size() == 3) {	// [#sorted: #distance]
		if (args[2].type != PARRAY) {
			g_lingo->pushVoid();
			return;
		}

		const Datum *order = nullptr;
		for (const PCell &it : args[2].u.parr->arr) {
			if (!order && it.p.asString().equalsIgnoreCase("sorted"))
				order = &it.v;
		}

		if (!order || order->type != SYMBOL) {
			reportError(order ? "Symbol expected" : "Error");
			return;
		}

		isSorted = order->u.s->equalsIgnoreCase("distance");
	}

	Datum list = makeList();
	if (world) {
		Common::Array<PhysicsHit> hits = world->castRay(origin, direction, isClosest);
		if (isSorted)
			Common::sort(hits.begin(), hits.end(), isNearer);

		for (auto &it : hits) {
			if (isClosest)
				list = makeHit(world, it);
			else
				list.u.farr->arr.push_back(makeHit(world, it));
		}
	}

	g_lingo->push(list);
}

static void m_registerCollisionCallback(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (const DynamicsWorldPtr world = getMember()->_world)
		world->callback.set(args);
	g_lingo->pushVoid();
}

static void m_removeCollisionCallback(int nargs) {
	g_lingo->dropStack(nargs);
	if (const DynamicsWorldPtr world = getMember()->_world)
		world->callback.clear();
	g_lingo->pushVoid();
}

// For the hits of controllers
template<DynamicsCallback DynamicsWorld::*callback>
static void m_registerHitCallback(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.empty() || args.size() > 2) {
		reportError("Wrong number of parameters");
	} else if (args[0].type != SYMBOL) {
		reportError("Symbol expected");
	} else {
		if (const DynamicsWorldPtr world = getWorld())
			((*world).*callback).set(args);
		g_lingo->pushVoid();
	}
}

template<DynamicsCallback DynamicsWorld::*callback>
static void m_removeHitCallback(int nargs) {
	g_lingo->dropStack(nargs);
	if (nargs) {
		reportError("Wrong number of parameters");
		return;
	}

	if (const DynamicsWorldPtr world = getWorld())
		((*world).*callback).clear();
	g_lingo->pushVoid();
}

// Without a body it is for all pairs, with one for all pairs with it
template<DynamicsWorld::PairList DynamicsWorld::*pairs, bool isAdded>
static void m_setPairs(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (const DynamicsWorldPtr world = getMember()->_world) {
		DynamicsBodyPtr bodies[2];
		for (uint i = 0; i < args.size(); i++) {
			bodies[i] = getBody(world, args[i]);
			if (!bodies[i]) {
				reportError("Error");
				return;
			}
		}

		if (isAdded && pairs == &DynamicsWorld::disabledPairs) {
			for (auto &it : world->_bodies)
				if (!bodies[0] || it.get() == bodies[0].get())
					world->wakeTouching(*it.staticCast<DynamicsBody>(), bodies[1].get());
		}

		world->setPairs((*world).*pairs, bodies[0].get(), bodies[1].get(), isAdded);
	}

	g_lingo->pushVoid();
}

template<DynamicsWorld::PairList DynamicsWorld::*pairs, bool isInList>
static void m_getPairs(int nargs) {
	g_lingo->dropStack(nargs);
	const DynamicsWorldPtr world = getWorld();
	g_lingo->push(world ? makePairs(world, (*world).*pairs, isInList) : makeList());
}

// There are none of the things which can not be made
static const MethodProto worldMethods[] = {
	{ "addProxyTemplate",			m_addProxyTemplate,							-1, 0, 1150 },
	{ "createAngularJoint",			m_createAngularJoint,						-1, 0, 1100 },
	{ "createCloth",				m_createCloth,								-1, 0, 1150 },
	{ "createClothResource",		m_createClothResource,						-1, 0, 1150 },
	{ "createController",			m_createController,							-1, 0, 1150 },
	{ "createD6Joint",				m_createD6Joint,							-1, 0, 1100 },
	{ "createLinearJoint",			m_createLinearJoint,						-1, 0, 1100 },
	{ "createProxyTemplate",		m_createProxyTemplate,						-1, 0, 1150 },
	{ "createRigidBody",			m_createRigidBody,							-1, 0, 1100 },
	{ "createRigidBodyFromProxy",	m_createRigidBodyFromProxy,					-1, 0, 1150 },
	{ "createSpring",				m_createSpring,								-1, 0, 1100 },
	{ "createTerrain",				m_createTerrain,							-1, 0, 1100 },
	{ "createTerrainDesc",			m_createTerrainDesc,						-1, 0, 1100 },
	{ "deleteCloth",				m_deleteCloth,								-1, 0, 1150 },
	{ "deleteConstraint",			m_deleteConstraint,							-1, 0, 1100 },
	{ "deleteController",			m_deleteController,							-1, 0, 1150 },
	{ "deleteRigidBody",			m_deleteRigidBody,							1, 1, 1100 },
	{ "deleteSpring",				m_deleteSpring,								-1, 0, 1100 },
	{ "deleteTerrain",				m_deleteTerrain,							-1, 0, 1100 },
	{ "destroy",					m_destroy,									-1, 0, 1100 },
	{ "disableCollision",			m_setPairs<&DynamicsWorld::disabledPairs, true>,	0, 2, 1100 },
	{ "disableCollisionCallback",	m_setPairs<&DynamicsWorld::reportedPairs, false>,	0, 2, 1100 },
	{ "enableCollision",			m_setPairs<&DynamicsWorld::disabledPairs, false>,	0, 2, 1100 },
	{ "enableCollisionCallback",	m_setPairs<&DynamicsWorld::reportedPairs, true>,	0, 2, 1100 },
	{ "getCloth",					m_getCloth,									-1, 0, 1150 },
	{ "getCloths",					m_getCloths,								-1, 0, 1150 },
	{ "getCollisionCallbackDisabledPairs",	m_getPairs<&DynamicsWorld::reportedPairs, false>,	0, 0, 1100 },
	{ "getCollisionDisabledPairs",	m_getPairs<&DynamicsWorld::disabledPairs, true>,	0, 0, 1100 },
	{ "getConstraint",				m_getConstraint,								-1, 0, 1100 },
	{ "getConstraints",				m_getConstraints,								-1, 0, 1100 },
	{ "getController",				m_getController,							-1, 0, 1150 },
	{ "getControllers",				m_getControllers,							-1, 0, 1150 },
	{ "getRigidBodies",				m_getRigidBodies<false>,					0, 0, 1100 },
	{ "getRigidBody",				m_getRigidBody,								1, 1, 1100 },
	{ "getSimulationTime",			m_getSimulationTime,						0, 0, 1100 },
	{ "getSleepingBodies",			m_getRigidBodies<true>,						0, 0, 1100 },
	{ "getSpring",					m_getSpring,								-1, 0, 1100 },
	{ "getSprings",					m_getSprings,								-1, 0, 1100 },
	{ "getTerrain",					m_getTerrain,								-1, 0, 1100 },
	{ "getTerrains",				m_getTerrains,								-1, 0, 1100 },
	{ "init",						m_init,										-1, 0, 1100 },
	{ "loadProxyTemplate",			m_loadProxyTemplate,						-1, 0, 1150 },
	{ "pauseSimulation",			m_setPaused<true>,							0, 0, 1100 },
	{ "rayCastAll",					m_rayCast<false>,							-1, 0, 1100 },
	{ "rayCastClosest",				m_rayCast<true>,							-1, 0, 1100 },
	{ "registerCollisionCallback",	m_registerCollisionCallback,				1, 2, 1100 },
	{ "registerControllerHitCallback",			m_registerHitCallback<&DynamicsWorld::controllerHitCallback>,	-1, 0, 1150 },
	{ "registerControllerRigidBodyHitCallback",	m_registerHitCallback<&DynamicsWorld::bodyHitCallback>,	-1, 0, 1150 },
	{ "removeCollisionCallback",	m_removeCollisionCallback,					0, 0, 1100 },
	{ "removeControllerHitCallback",			m_removeHitCallback<&DynamicsWorld::controllerHitCallback>,	-1, 0, 1150 },
	{ "removeControllerRigidBodyHitCallback",	m_removeHitCallback<&DynamicsWorld::bodyHitCallback>,	-1, 0, 1150 },
	{ "resumeSimulation",			m_setPaused<false>,							0, 0, 1100 },
	{ "simulate",					m_simulate,									0, 0, 1100 },
	{ nullptr, nullptr, 0, 0, 0 }
};

Symbol PhysicsXtraCastMember::getMethod(const Common::String &methodName) {
	const Symbol sym = findMethod(worldMethods, methodName, this);
	return sym.type == VOIDSYM ? XtraCastMember::getMethod(methodName) : sym;
}

} // End of namespace Director
