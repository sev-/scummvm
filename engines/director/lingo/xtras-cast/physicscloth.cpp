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
 * Cloth of the Xtra Physics, D11.5+
 *
 * Differences to Director:
 * - It corrects the edges of a cloth in another order, which changes the movement
 *   a little.
 * - A name instead of a body, or a value of a wrong type, crashes Director in
 *   attachRigidBody().
 *
 *************************************/

#include "director/director.h"
#include "director/lingo/xtras-cast/physicsvalues.h"
#include "director/lingo/xtras-cast/physicsworld.h"
#include "director/lingo/xtras-cast/shockwave3dobject.h"

namespace Director {

using namespace PhysicsValues;
using namespace PhysicsXtra;

typedef Math::Vector3d Vec;

// How long a cloth stays awake after wakeUp()
static const float kWakeTime = 1.0f;

namespace {

// Only for the model it was made of
class DynamicsClothResource : public ValueObject<DynamicsClothResource> {
public:
	DynamicsClothResource(const Common::SharedPtr<W3DNode> &model, bool isFlipped) : ValueObject("ClothResource"), _model(model), _isFlipped(isFlipped) {}

	Common::String asString() override { return "Cloth Resource"; }

	const Common::SharedPtr<W3DNode> _model;
	const bool _isFlipped;
};

// cloth("name")
class DynamicsClothObject : public ValueObject<DynamicsClothObject> {
public:
	DynamicsClothObject(const DynamicsWorldPtr &world, const DynamicsClothPtr &cloth) : ValueObject("Cloth"), _world(world), _cloth(cloth) {}

	Common::String asString() override { return _cloth->isRemoved ? Common::String("<Void>") : Common::String::format("cloth(\"%s\")", _cloth->name.c_str()); }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;
	Symbol getMethod(const Common::String &methodName) override;
	bool equals(const AbstractObject *obj) const override {
		const DynamicsClothObject *other = dynamic_cast<const DynamicsClothObject *>(obj);
		return other && other->_cloth.get() == _cloth.get();
	}

	const DynamicsWorldPtr _world;
	const DynamicsClothPtr _cloth;
};

} // End of anonymous namespace

static Datum makeCloth(const DynamicsWorldPtr &world, const DynamicsClothPtr &cloth) {
	return Datum(new DynamicsClothObject(world, cloth));
}

static Common::SharedPtr<W3DNode> getModel(const Datum &value) {
	const Shockwave3DObject *object = value.type == OBJECT ? dynamic_cast<Shockwave3DObject *>(value.u.obj) : nullptr;
	return object && object->isModel() ? object->sharedNode() : Common::SharedPtr<W3DNode>();
}

static const struct {
	const char *name;
	bool PhysicsCloth::*value;
} clothFlags[] = {
	{ "staticState",			&PhysicsCloth::_isStatic },
	{ "enableGravity",			&PhysicsCloth::_hasGravity },
	{ "enablePressure",			&PhysicsCloth::_hasPressure },
	{ "enableBending",			&PhysicsCloth::_hasBending },
	{ "enableCollision",		&PhysicsCloth::_hasCollision },
	{ "enableDamping",			&PhysicsCloth::_hasDamping },
	{ "enableTwowayCollision",	&PhysicsCloth::_hasTwoWayCollision },
	{ "enableSelfCollision",	&PhysicsCloth::_hasSelfCollision }
};

// Director ignores values which are too small, some have a largest value
static const struct {
	const char *name;
	float PhysicsCloth::*value;
	bool canBeZero, isPart;
} clothNumbers[] = {
	{ "pressure",						&PhysicsCloth::_pressure,			true,	false },
	{ "thickness",						&PhysicsCloth::_thickness,			false,	false },
	{ "bendingStiffness",				&PhysicsCloth::_bending,			true,	true },
	{ "dampingCoefficient",				&PhysicsCloth::_damping,			false,	true },
	{ "collisionResponseCoefficient",	&PhysicsCloth::_response,			false,	false },
	{ "stretchingStiffness",			&PhysicsCloth::_stretching,			false,	true },
	{ "attachmentResponseCoefficient",	&PhysicsCloth::_attachmentResponse,	false,	false },
	{ "friction",						&PhysicsCloth::_friction,			true,	true },
	{ "sleepLinearVelocity",			&PhysicsCloth::_sleepVelocity,		false,	false }
};

static const char *const clothProps[] = { "name", "density", "userData", "solverIterations", "externalAcceleration", "position", nullptr };
enum {
	kClothName, kClothDensity, kClothUserData, kClothIterations, kClothAcceleration, kClothPosition
};

bool DynamicsClothObject::hasProp(const Common::String &propName) {
	if (_cloth->isRemoved)
		return false;
	for (auto &it : clothFlags)
		if (propName.equalsIgnoreCase(it.name))
			return true;
	for (auto &it : clothNumbers)
		if (propName.equalsIgnoreCase(it.name))
			return true;

	return findName(clothProps, propName) >= 0;
}

Datum DynamicsClothObject::getProp(const Common::String &propName) {
	for (auto &it : clothFlags)
		if (propName.equalsIgnoreCase(it.name))
			return Datum((*_cloth).*it.value ? 1 : 0);
	for (auto &it : clothNumbers)
		if (propName.equalsIgnoreCase(it.name))
			return Datum((*_cloth).*it.value);

	switch (findName(clothProps, propName)) {
	case kClothName:
		return Datum(_cloth->name);
	case kClothDensity:
		return Datum(_cloth->_density);
	case kClothIterations:
		return Datum(_cloth->_iterations);
	case kClothAcceleration:
		return makeVector(_cloth->_acceleration);
	case kClothPosition:	// Director always has this
		return makeVector(Vec());
	default:
		return _cloth->userData;
	}
}

void DynamicsClothObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	bool *flag = nullptr;
	for (auto &it : clothFlags)
		if (propName.equalsIgnoreCase(it.name))
			flag = &((*_cloth).*it.value);

	if (flag) {
		if (value.type != INT) {
			g_lingo->lingoError("Integer expected");
			return;
		}

		*flag = value.u.i != 0;
		return;
	}

	const int prop = findName(clothProps, propName);
	if (prop == kClothUserData) {
		_cloth->userData = value;
		return;
	}

	if (prop == kClothAcceleration) {
		Vec acceleration;
		if (checkVector(value, acceleration))
			_cloth->_acceleration = acceleration;
		return;
	}

	if (prop >= 0 && prop != kClothIterations) {
		g_lingo->lingoError("Cannot set this property");
		return;
	}

	if (!isNumber(value)) {
		g_lingo->lingoError("Floating point number expected");
		return;
	}

	const float number = value.asFloat();
	if (prop == kClothIterations) {
		if (number >= 1)
			_cloth->_iterations = value.asInt();
		return;
	}

	for (auto &it : clothNumbers) {
		if (!propName.equalsIgnoreCase(it.name))
			continue;

		if (number > 0 || (it.canBeZero && number == 0))
			(*_cloth).*it.value = it.isPart ? MIN(number, 1.0f) : number;
		else if (it.value == &PhysicsCloth::_sleepVelocity)
			g_lingo->lingoError("Property not found");
	}
}

static DynamicsClothObject *getMe() {
	return static_cast<DynamicsClothObject *>(g_lingo->_state->me.u.obj);
}

static void m_isSleeping(int nargs) {
	g_lingo->dropStack(nargs);
	const DynamicsCloth &cloth = *getMe()->_cloth;
	g_lingo->push(Datum(!cloth.isRemoved && cloth._isAsleep ? 1 : 0));
}

static void m_putToSleep(int nargs) {
	g_lingo->dropStack(nargs);
	getMe()->_cloth->sleep();
	g_lingo->pushVoid();
}

static void m_wakeUp(int nargs) {
	g_lingo->dropStack(nargs);
	getMe()->_cloth->wake(kWakeTime);
	g_lingo->pushVoid();
}

template<bool isAttached>
static void m_attachRigidBody(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsClothObject &me = *getMe();
	if (args.size() != 1) {
		reportError("One parameter expected");
		return;
	}

	DynamicsBodyPtr body;
	if (args[0].type == STRING) {
		if (!isAttached) {	// This has no effect in Director
			g_lingo->pushVoid();
			return;
		}

		body = me._world->findBody(args[0].asString());
	} else if (args[0].type == OBJECT) {
		if (const DynamicsBodyObject *object = dynamic_cast<DynamicsBodyObject *>(args[0].u.obj))
			body = object->_body;
	}

	if (!body || body->isRemoved) {
		reportError("Wrong type");
		return;
	}

	if (isAttached)
		me._cloth->attach(body, false);
	else
		me._cloth->detach(*body);

	g_lingo->pushVoid();
}

static void m_attachToCollidingShapes(int nargs) {
	g_lingo->dropStack(nargs);
	if (nargs) {
		reportError("Zero parameters expected");
		return;
	}

	for (auto &body : getMe()->_world->_bodies)
		getMe()->_cloth->attach(body, true);
	g_lingo->pushVoid();
}

// applyForceAtPos(position, magnitude, radius, mode) pushes away from there,
// applyDirectedForceAtPos(position, force, radius, mode) into one direction
template<bool isDirected>
static void m_applyForce(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 4) {
		reportError("Four parameters expected");
		return;
	}

	Vec position, force;
	if (!isDirected && args[0].type != OBJECT && args[0].type != ARRAY) {
		reportError("Invalid parameter");
		return;
	}

	if (!checkVector(args[0], position) || (isDirected && !checkVector(args[1], force))) {
		g_lingo->pushVoid();
		return;
	}

	if ((!isDirected && !isNumber(args[1])) || !isNumber(args[2])) {
		reportError("Floating point number expected");
		return;
	}

	if (args[3].type != SYMBOL) {
		reportError("Symbol expected");
		return;
	}

	const bool isImpulse = args[3].asString().equalsIgnoreCase("impulse");
	if (!isImpulse && !args[3].asString().equalsIgnoreCase("force")) {
		reportError("Handler not found in object");
		return;
	}

	if (isImpulse)	// #force has no effect in Director
		getMe()->_cloth->push(position, isDirected ? &force : nullptr, isDirected ? 1 : args[1].asFloat(), args[2].asFloat());
	g_lingo->pushVoid();
}

static const MethodProto clothMethods[] = {
	{ "applyDirectedForceAtPos",	m_applyForce<true>,			-1, 0, 1150 },
	{ "applyForceAtPos",			m_applyForce<false>,		-1, 0, 1150 },
	{ "attachRigidBody",			m_attachRigidBody<true>,	-1, 0, 1150 },
	{ "attachToCollidingShapes",	m_attachToCollidingShapes,	-1, 0, 1150 },
	{ "detachRigidBody",			m_attachRigidBody<false>,	-1, 0, 1150 },
	{ "isSleeping",					m_isSleeping,				-1, 0, 1150 },
	{ "putToSleep",					m_putToSleep,				-1, 0, 1150 },
	{ "wakeUp",						m_wakeUp,					-1, 0, 1150 },
	{ nullptr, nullptr, 0, 0, 0 }
};

Symbol DynamicsClothObject::getMethod(const Common::String &methodName) {
	return findMethod(clothMethods, methodName, this);
}

DynamicsClothPtr DynamicsWorld::findCloth(const Common::String &name) const {
	for (auto &it : cloths)
		if (it->name.equalsIgnoreCase(name))
			return it;
	return DynamicsClothPtr();
}

void DynamicsWorld::removeCloth(const DynamicsClothPtr &cloth) {
	cloth->isRemoved = true;
	cloth->userData = Datum();
	for (int i = cloths.size() - 1; i >= 0; i--)
		if (cloths[i].get() == cloth.get())
			cloths.remove_at(i);
}

bool DynamicsWorld::showCloths() {
	bool isComplete = true;
	for (auto &it : cloths) {
		if (Common::find(models->_nodes.begin(), models->_nodes.end(), it->_model) == models->_nodes.end())
			isComplete = false;
		else if (it->_hasMoved)
			it->updateModel(*models);
	}

	return isComplete;
}

// createClothResource(model [, whether the normals are on the other side])
void PhysicsXtra::m_createClothResource(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.empty() || args.size() > 2) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != OBJECT) {
		reportError("Wrong type");
		return;
	}

	if (args.size() > 1 && args[1].type != INT) {
		reportError("Integer expected");
		return;
	}

	const Common::SharedPtr<W3DNode> model = getModel(args[0]);
	const W3DModelResource *resource = model && world ? world->models->getModelResource(*model) : nullptr;
	if (!resource || !resource->hasMeshDeform) {
		reportError("Error");
		return;
	}

	g_lingo->push(Datum(new DynamicsClothResource(model, args.size() > 1 && args[1].u.i)));
}

// createCloth(name, resource, model, density, thickness)
void PhysicsXtra::m_createCloth(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 5) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != STRING) {
		reportError("String expected");
		return;
	}

	const DynamicsClothResource *resource = args[1].type == OBJECT ? dynamic_cast<DynamicsClothResource *>(args[1].u.obj) : nullptr;
	const Common::SharedPtr<W3DNode> model = getModel(args[2]);
	if (!resource || !model) {
		reportError("Wrong type");
		return;
	}

	if (!isNumber(args[3]) || !isNumber(args[4])) {
		reportError("Floating point number expected");
		return;
	}

	if (args[3].asFloat() <= 0 || args[4].asFloat() <= 0) {
		reportError("Value out of range");
		return;
	}

	const DynamicsClothPtr cloth(new DynamicsCloth());
	cloth->_density = args[3].asFloat();
	cloth->_thickness = args[4].asFloat();
	if (!world || world->findCloth(args[0].asString()) || resource->_model.get() != model.get() ||
			!cloth->setModel(*world->models, model, resource->_isFlipped)) {
		reportError("Error");
		return;
	}

	cloth->name = args[0].asString();
	cloth->name.toLowercase();
	world->cloths.push_back(cloth);
	g_lingo->push(makeCloth(world, cloth));
}

void PhysicsXtra::m_getCloth(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 1 || args[0].type != STRING) {
		reportError("String expected");
		return;
	}

	const DynamicsClothPtr cloth = world ? world->findCloth(args[0].asString()) : DynamicsClothPtr();
	g_lingo->push(cloth ? makeCloth(world, cloth) : Datum());
}

void PhysicsXtra::m_getCloths(int nargs) {
	g_lingo->dropStack(nargs);
	const DynamicsWorldPtr world = getWorld();
	Datum list = makeList();
	if (world)
		for (auto &it : world->cloths)
			list.u.farr->arr.push_back(makeCloth(world, it));
	g_lingo->push(list);
}

// By its name or itself
void PhysicsXtra::m_deleteCloth(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 1 || (args[0].type != STRING && args[0].type != OBJECT)) {
		reportError("Wrong type");
		return;
	}

	DynamicsClothPtr cloth;
	if (world && args[0].type == STRING) {
		cloth = world->findCloth(args[0].asString());
	} else if (world) {
		const DynamicsClothObject *object = dynamic_cast<DynamicsClothObject *>(args[0].u.obj);
		if (object && !object->_cloth->isRemoved && object->_world.get() == world.get())
			cloth = object->_cloth;
	}

	if (!cloth) {
		reportError("Error");
		return;
	}

	world->removeCloth(cloth);
	g_lingo->push(Datum(1));
}

} // End of namespace Director
