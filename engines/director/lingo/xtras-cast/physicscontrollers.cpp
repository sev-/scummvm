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
 * The character controllers of the Xtra Physics, D11.5+
 *
 * Differences to Director:
 * - A ray which hits a controller goes on, Director crashes.
 * - The normals of a capsule have less rounding errors, it slides up to 1 % farther along a wall.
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

namespace {

// controller("name")
class DynamicsControllerObject : public ValueObject<DynamicsControllerObject> {
public:
	DynamicsControllerObject(const DynamicsWorldPtr &world, const DynamicsControllerPtr &controller) : ValueObject("controller"), _world(world), _controller(controller) {}

	Common::String asString() override { return _controller->isRemoved ? Common::String("<Void>") : Common::String::format("controller(\"%s\")", _controller->name.c_str()); }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;
	Symbol getMethod(const Common::String &methodName) override;
	bool equals(const AbstractObject *obj) const override {
		const DynamicsControllerObject *other = dynamic_cast<const DynamicsControllerObject *>(obj);
		return other && other->_controller.get() == _controller.get();
	}

	const DynamicsWorldPtr _world;
	const DynamicsControllerPtr _controller;
};

// What the handlers get lists of
class DynamicsHitObject : public ValueObject<DynamicsHitObject> {
public:
	DynamicsHitObject(const DynamicsWorldPtr &world, const DynamicsHit &hit) : ValueObject("PhysicsControllerHitReport"), _world(world), _hit(hit) {}

	Common::String asString() override { return _hit.other ? "(Controller Hit Report)" : "(RigidBody Controller Hit Report)"; }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;

private:
	const DynamicsWorldPtr _world;
	const DynamicsHit _hit;
};

} // End of anonymous namespace

static Datum makeController(const DynamicsWorldPtr &world, const DynamicsControllerPtr &controller) {
	return Datum(new DynamicsControllerObject(world, controller));
}

static const char *const controllerProps[] = { "name", "model", "type", "slopeLimit", "position", "stepOffset", "userData", nullptr };
enum {
	kControllerName, kControllerModel, kControllerType, kControllerSlopeLimit, kControllerPosition, kControllerStepOffset, kControllerUserData
};

bool DynamicsControllerObject::hasProp(const Common::String &propName) {
	return !_controller->isRemoved && findName(controllerProps, propName) >= 0;
}

Datum DynamicsControllerObject::getProp(const Common::String &propName) {
	switch (findName(controllerProps, propName)) {
	case kControllerName:
		return Datum(_controller->name);
	case kControllerModel:
		return Datum(new Shockwave3DObject(_world->models, Shockwave3DObject::kModel, _controller->model));
	case kControllerType:
		return makeSymbol(_controller->_radius ? "capsule" : "box");
	case kControllerSlopeLimit:
		return Datum(_controller->_slopeLimit);
	case kControllerPosition:
		return makeVector(_controller->shownPosition);
	case kControllerStepOffset:
		return Datum(_controller->_stepOffset);
	default:
		return _controller->userData;
	}
}

void DynamicsControllerObject::setProp(const Common::String &propName, const Datum &value, bool force) {
	Vec position;
	switch (findName(controllerProps, propName)) {
	case kControllerPosition:
		if (checkVector(value, position))
			_controller->_position = _controller->smoothPosition = _controller->shownPosition = position;
		break;

	case kControllerStepOffset:
		if (!isNumber(value))
			g_lingo->lingoError("Floating point number expected");
		else if (value.asFloat() > 0)
			_controller->_stepOffset = value.asFloat();
		break;

	case kControllerUserData:
		_controller->userData = value;
		break;

	default:
		g_lingo->lingoError("Cannot set this property");
		break;
	}
}

static const char *const hitProps[] = { "controller", "other", "rigidBody", "contactPoint", "contactNormal", "contactDir", "contactLength", nullptr };

bool DynamicsHitObject::hasProp(const Common::String &propName) {
	const int prop = findName(hitProps, propName);
	return prop == 0 || (_hit.other ? prop == 1 : prop > 1);
}

Datum DynamicsHitObject::getProp(const Common::String &propName) {
	switch (findName(hitProps, propName)) {
	case 0:
		return makeController(_world, _hit.controller);
	case 1:
		return makeController(_world, _hit.other);
	case 2:
		return makeBody(_world, _hit.hit.body);
	case 3:
		return makeVector(_hit.hit.point);
	case 4:
		return makeVector(_hit.hit.normal);
	case 5:
		return makeVector(_hit.hit.direction);
	default:
		return Datum(_hit.hit.length);
	}
}

// move(displacement, groups, minimumDistance, sharpness): it only meets bodies of these groups, but
// all controllers. This is done at once, but shown with the next simulate().
static void m_move(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsControllerObject *me = static_cast<DynamicsControllerObject *>(g_lingo->_state->me.u.obj);
	DynamicsController &controller = *me->_controller;
	Vec way;
	if (controller.isRemoved || args.size() < 4) {
		g_lingo->pushVoid();
		return;
	}

	if (!checkVector(args[0], way)) {
		g_lingo->pushVoid();
		return;
	}

	if (!isNumber(args[2]) || !isNumber(args[3])) {
		reportError("Floating point number expected");
		return;
	}

	Common::Array<PhysicsBodyPtr> bodies;
	if (args[1].type == ARRAY) {
		for (auto &it : me->_world->_bodies) {
			for (auto &group : args[1].u.farr->arr) {
				if (group.asInt() == it.staticCast<DynamicsBody>()->collisionGroup.asInt()) {
					bodies.push_back(it);
					break;
				}
			}
		}
	}

	Common::Array<const PhysicsController *> others;
	for (auto &it : me->_world->controllers)
		if (it.get() != &controller)
			others.push_back(it.get());

	controller.move(bodies, others, way, args[2].asFloat());

	// Only the height is smoothed
	const float height = controller.smoothPosition.getValue(controller._up);
	controller.smoothPosition = controller._position;
	controller.smoothPosition.setValue(controller._up, height + (controller._position.getValue(controller._up) - height) * args[3].asFloat());

	for (auto &it : controller._hits) {
		DynamicsHit hit;
		hit.controller = me->_controller;
		hit.hit = it;

		for (auto &other : me->_world->controllers)
			if (other.get() == it.other)
				hit.other = other;
		if (hit.other)
			me->_world->controllerHits.push_back(hit);
		else if (!it.body.staticCast<DynamicsBody>()->terrain)	// Those are not reported
			me->_world->bodyHits.push_back(hit);
	}

	controller._hits.clear();
	g_lingo->pushVoid();
}

static const MethodProto controllerMethods[] = {
	{ "move",	m_move,	-1, 0, 1150 },
	{ nullptr, nullptr, 0, 0, 0 }
};

Symbol DynamicsControllerObject::getMethod(const Common::String &methodName) {
	return findMethod(controllerMethods, methodName, this);
}

DynamicsControllerPtr DynamicsWorld::findController(const Common::String &controllerName) const {
	for (auto &it : controllers)
		if (it->name.equalsIgnoreCase(controllerName))
			return it;
	return DynamicsControllerPtr();
}

void DynamicsWorld::removeController(const DynamicsControllerPtr &controller) {
	controller->isRemoved = true;
	controller->userData = Datum();
	for (int i = controllers.size() - 1; i >= 0; i--)
		if (controllers[i].get() == controller.get())
			controllers.remove_at(i);
}

bool DynamicsWorld::showControllers() {
	bool isComplete = true;
	for (auto &it : controllers) {
		it->shownPosition = it->smoothPosition;
		if (Common::find(models->_nodes.begin(), models->_nodes.end(), it->model) == models->_nodes.end()) {
			isComplete = false;
			continue;
		}

		Vec position = it->shownPosition;
		if (const W3DNode *parent = models->getParent(*it->model)) {
			Math::Matrix4 toParent = models->getWorldTransform(*parent);
			if (!toParent.inverse())
				continue;

			toParent.transform(&position, true);
		}

		it->model->transform.setPosition(position);	// Its rotation stays
	}

	return isComplete;
}

Datum PhysicsXtra::makeHits(const DynamicsWorldPtr &world, const Common::Array<DynamicsHit> &hits) {
	Datum list = makeList();
	for (auto &it : hits)
		list.u.farr->arr.push_back(Datum(new DynamicsHitObject(world, it)));
	return list;
}

// createController(name, model, #box or #capsule, upVector, slopeLimit)
void PhysicsXtra::m_createController(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 5) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != STRING || args[1].type != STRING) {
		reportError("String expected");
		return;
	}

	const bool isCapsule = args[2].asString().equalsIgnoreCase("capsule");
	if (args[2].type != SYMBOL || (!isCapsule && !args[2].asString().equalsIgnoreCase("box"))) {
		reportError("Symbol expected");
		return;
	}

	Vec up;
	if (!checkVector(args[3], up)) {
		g_lingo->pushVoid();
		return;
	}

	if (!isNumber(args[4])) {
		reportError("Floating point number expected");
		return;
	}

	const DynamicsWorldPtr world = getWorld();
	const DynamicsControllerPtr controller(new DynamicsController());
	controller->_up = -1;
	for (int i = 0; i < 3; i++)	// Only the axes themselves
		if (up.getValue(i) > 0 && up.getValue(i) == up.length())
			controller->_up = i;

	const int node = world ? W3DWorld::find(world->models->_nodes, args[1].asString()) : -1;
	PhysicsBody body;	// Only for its size
	if (node < 0 || controller->_up < 0 || world->findController(args[0].asString()) || world->models->_nodes[node]->type != kW3DNodeModel ||
			!body.setModel(*world->models, world->models->_nodes[node], PhysicsShape::kBox)) {
		reportError("Error");
		return;
	}

	controller->name = args[0].asString();
	controller->name.toLowercase();
	controller->model = body.model;
	controller->_slopeLimit = args[4].asFloat();
	controller->_position = controller->smoothPosition = controller->shownPosition = body.position;

	const Vec half = body.shape->size * 0.5f;
	if (isCapsule) {	// The line in it is as long as half of the box, so it is higher than the model
		controller->_core.setValue(controller->_up, half.getValue(controller->_up) * 0.5f);
		controller->_radius = MAX(half.getValue((controller->_up + 1) % 3), half.getValue((controller->_up + 2) % 3));
	} else {
		controller->_core = half;
	}

	world->controllers.push_back(controller);
	g_lingo->push(makeController(world, controller));
}

void PhysicsXtra::m_getController(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() != 1) {
		reportError("Wrong number of parameters");
	} else if (args[0].type != STRING) {
		reportError("String expected");
	} else {
		const DynamicsControllerPtr controller = world ? world->findController(args[0].asString()) : DynamicsControllerPtr();
		g_lingo->push(controller ? makeController(world, controller) : Datum());
	}
}

void PhysicsXtra::m_getControllers(int nargs) {
	g_lingo->dropStack(nargs);
	const DynamicsWorldPtr world = getWorld();
	Datum list = makeList();
	if (world)
		for (auto &it : world->controllers)
			list.u.farr->arr.push_back(makeController(world, it));
	g_lingo->push(list);
}

// By its name or itself
void PhysicsXtra::m_deleteController(int nargs) {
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

	DynamicsControllerPtr controller;
	if (args[0].type == OBJECT) {
		const DynamicsControllerObject *object = dynamic_cast<DynamicsControllerObject *>(args[0].u.obj);
		if (!world || !object || object->_controller->isRemoved || object->_world.get() != world.get()) {
			reportError("Error");
			return;
		}

		controller = object->_controller;
	} else if (world) {
		controller = world->findController(args[0].asString());
	}

	if (controller)
		world->removeController(controller);
	g_lingo->push(Datum(controller ? 1 : 0));
}

} // End of namespace Director
