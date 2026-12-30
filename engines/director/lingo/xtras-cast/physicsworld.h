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

#ifndef DIRECTOR_LINGO_XTRAS_CAST_PHYSICSWORLD_H
#define DIRECTOR_LINGO_XTRAS_CAST_PHYSICSWORLD_H

#include "director/lingo/lingo-values.h"
#include "director/w3d/w3dphysics.h"

namespace Director {

// What the parts of the Xtra Physics share

// The values which a body has from the world, until it gets its own
enum DynamicsValue {
	kValueFriction,
	kValueRestitution,
	kValueLinearDamping,
	kValueAngularDamping,
	kValueContactTolerance,
	kValueSleepThreshold,
	kValueSleepMode,	// 1 for #linearVelocity, otherwise #energy
	kValueCount
};

struct DynamicsBody : public PhysicsBody {
	float values[kValueCount];
	bool isOwnValue[kValueCount] = {};
	float sleepVelocity = 0.15f, sleepEnergy = 0;	// The threshold which was set last for each mode
	Math::Vector3d impulse, angularImpulse, waitingForce, waitingTorque;	// Until the next simulate()
	bool isPushed = false, isMoved = false;	// Since the last simulate(), these wake it up
	bool isStopping = false;		// It sleeps then
	Datum userData, collisionGroup = Datum(0), axisAffinity = Datum(1);

	void setValue(int value, float number);
	void applyPending();
};

typedef Common::SharedPtr<DynamicsBody> DynamicsBodyPtr;

struct DynamicsReport {
	DynamicsBodyPtr bodies[2];
	Common::Array<Math::Vector3d> points;
	Math::Vector3d normal;
};

struct DynamicsWorld : public PhysicsSpace {
	DynamicsWorld() : PhysicsSpace(kPhysicsImplicit) {}

	Common::SharedPtr<W3DWorld> models;
	Math::Vector3d scalingFactor;
	float values[kValueCount] = { 0, 0, 0, 0, 0.01f, 0, 0 };
	bool isPaused = false;
	double time = 0;
	Common::String callback;
	Datum callbackScript;

	// Pairs of bodies
	struct Pair {
		const PhysicsBody *bodies[2];
		Pair(const PhysicsBody *a, const PhysicsBody *b) : bodies{ a, b } {}
		bool operator==(const Pair &other) const {
			return (bodies[0] == other.bodies[0] && bodies[1] == other.bodies[1]) || (bodies[0] == other.bodies[1] && bodies[1] == other.bodies[0]);
		}
	};
	typedef Common::Array<Pair> PairList;
	PairList disabledPairs;	// They do not collide
	PairList reportedPairs;	// The handler is called for them

	DynamicsBodyPtr findBody(const Common::String &name) const;
	void removeBody(const DynamicsBodyPtr &body);
	void clear();
	void setPairs(PairList &list, const DynamicsBody *a, const DynamicsBody *b, bool isAdded) const;	// nullptr for all
	Common::Array<DynamicsReport> simulate(float duration, int count);

protected:
	bool canCollide(const PhysicsBody &a, const PhysicsBody &b) override;
	bool isResting(PhysicsBody &body, float step) override;
};

typedef Common::SharedPtr<DynamicsWorld> DynamicsWorldPtr;

// rigidBody("name"). Every access makes a new object, they are equal if they stand for the same body.
class DynamicsBodyObject : public ValueObject<DynamicsBodyObject> {
public:
	DynamicsBodyObject(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body) : ValueObject("PhysicsRigidBody"), _world(world), _body(body) {}

	Common::String asString() override { return _body->isRemoved ? Common::String("<Void>") : Common::String::format("rigidBody(\"%s\")", _body->name.c_str()); }
	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;
	Symbol getMethod(const Common::String &methodName) override;
	bool equals(const AbstractObject *obj) const override {
		const DynamicsBodyObject *other = dynamic_cast<const DynamicsBodyObject *>(obj);
		return other && other->_body.get() == _body.get();
	}

	DynamicsWorldPtr _world;
	DynamicsBodyPtr _body;
};

namespace PhysicsXtra {

DynamicsWorldPtr getWorld();	// Of the member whose method is called
void reportError(const char *error);
void addProp(Datum &list, const char *name, const Datum &value);
Datum makePropList();
Datum makeBody(const DynamicsWorldPtr &world, const PhysicsBodyPtr &body);

} // End of namespace PhysicsXtra

} // End of namespace Director

#endif
