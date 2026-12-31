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
#include "director/w3d/w3dcloth.h"
#include "director/w3d/w3dcontroller.h"
#include "director/w3d/w3djoints.h"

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

// A static body with the shape of a matrix with heights
struct DynamicsTerrain {
	Datum matrix;		// A copy which nobody else has
	float friction = 0, restitution = 0;
	Math::Vector3d position;
	Datum orientation;
	float scales[3];	// Of the rows, the columns and the heights
};

struct DynamicsBody : public PhysicsBody {
	Common::SharedPtr<DynamicsTerrain> terrain;	// It is another object for Lingo then
	float shownMass = 0;	// The one Lingo gets, until it is set the body moves as with a mass of 1
	float values[kValueCount];
	bool isOwnValue[kValueCount] = {};
	float sleepVelocity = 0.15f, sleepEnergy = 0;	// The threshold which was set last for each mode
	Math::Vector3d impulse, angularImpulse, waitingForce, waitingTorque;	// Until the next simulate()
	bool isPushed = false, isMoved = false;	// Since the last simulate(), these wake it up
	bool isStopping = false;		// It sleeps then
	bool isStirred = false;			// A pinned body looks awake then
	bool isShownAsleep = false;		// What Lingo sees, as it was after the last simulate()
	Datum userData, collisionGroup = Datum(0);
	bool axisAffinity = true;		// Only kept

	DynamicsBody() { mass = 1; }
	void setValue(int value, float number);
	void applyPending();
};

typedef Common::SharedPtr<DynamicsBody> DynamicsBodyPtr;

struct DynamicsReport {
	DynamicsBodyPtr bodies[2];
	Common::Array<Math::Vector3d> points;
	Math::Vector3d normal;
};

// A spring or constraint as Lingo sees it, and what it does in the world
struct DynamicsJoint {
	enum Type {
		kSpring,
		kAngular,
		kLinear,
		kSixWays
	};
	Type type;
	Common::String name;
	DynamicsBodyPtr bodies[2];		// Nothing for the world
	Math::Vector3d points[2];
	float stiffness = 0, damping = 0;
	Math::Vector3d axis;			// Only of kLinear
	float angle = 0;
	Math::Vector3d drivePosition, driveAxis;
	float driveAngle = 0;
	Math::Vector3d globalAnchor, axes[2], normals[2];	// These and the others only of kSixWays
	// As they were set, the joint may have refused them
	PhysicsFreeJoint::Motion motions[PhysicsFreeJoint::kMotionCount];
	PhysicsFreeJoint::Limit twistLimit, swingLimits[2];
	Common::SharedPtr<PhysicsJoint> joint;
	bool isRemoved = false;			// Lingo may still have it

	DynamicsJoint(Type newType) : type(newType) {
		for (auto &motion : motions)
			motion = PhysicsFreeJoint::kFree;
	}
	PhysicsDistanceJoint &getDistance() const { return static_cast<PhysicsDistanceJoint &>(*joint); }
	PhysicsFreeJoint &getFree() const { return static_cast<PhysicsFreeJoint &>(*joint); }
	bool isValid() const;			// One of the ends has to be able to move
	void update();					// The joint, when a value changed
	void setAnchor(const Math::Vector3d &anchor);
	void setFree(PhysicsFreeJoint changed);	// If it is valid
};

typedef Common::SharedPtr<DynamicsJoint> DynamicsJointPtr;

struct DynamicsController : public PhysicsController {
	Common::String name;
	Common::SharedPtr<W3DNode> model;
	Math::Vector3d smoothPosition, shownPosition;	// The second one since the last simulate()
	Datum userData;
	bool isRemoved = false;			// Lingo may still have it
};

typedef Common::SharedPtr<DynamicsController> DynamicsControllerPtr;

struct DynamicsCloth : public PhysicsCloth {
	Common::String name;
	Datum userData;
	bool isRemoved = false;			// Lingo may still have it
};

typedef Common::SharedPtr<DynamicsCloth> DynamicsClothPtr;

struct DynamicsHit {
	DynamicsControllerPtr controller, other;	// The other one or the body of the hit
	PhysicsController::Hit hit;
};

// A handler which Lingo has registered
struct DynamicsCallback {
	Common::String name;
	Datum script;

	void set(const Common::Array<Datum> &args);	// The name and maybe the script
	void clear() { *this = DynamicsCallback(); }
	void call(const Datum &list) const;
};

struct DynamicsWorld : public PhysicsSpace {
	DynamicsWorld() : PhysicsSpace(kPhysicsImplicit) {}

	Common::SharedPtr<W3DWorld> models;
	Math::Vector3d scalingFactor;
	float values[kValueCount] = { 0, 0, 0, 0, 0.01f, 0, 0 };
	bool isPaused = false;
	double time = 0;
	DynamicsCallback callback, bodyHitCallback, controllerHitCallback;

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
	Common::Array<DynamicsJointPtr> joints;
	Common::Array<DynamicsControllerPtr> controllers;
	Common::Array<DynamicsClothPtr> cloths;
	Common::Array<DynamicsHit> bodyHits, controllerHits;	// Since the last simulate()

	DynamicsBodyPtr findBody(const Common::String &name) const;
	void removeBody(const DynamicsBodyPtr &body);
	DynamicsJointPtr findJoint(const Common::String &name) const;
	void removeJoint(const DynamicsJointPtr &joint);
	DynamicsControllerPtr findController(const Common::String &controllerName) const;
	void removeController(const DynamicsControllerPtr &controller);
	bool showControllers();	// Moves their models, returns false if one is gone
	DynamicsClothPtr findCloth(const Common::String &name) const;
	void removeCloth(const DynamicsClothPtr &cloth);
	bool showCloths();		// The same
	void clear();
	void setPairs(PairList &list, const DynamicsBody *a, const DynamicsBody *b, bool isAdded) const;	// nullptr for all
	// What stands on something fixed, if one of the two is this body (and the other one the partner)
	void wakeTouching(DynamicsBody &body, const DynamicsBody *partner = nullptr);
	Common::Array<DynamicsReport> simulate(float duration, int count);

protected:
	bool canCollide(const PhysicsBody &a, const PhysicsBody &b) override;
	void addRows(Common::Array<PhysicsRow> &rows) override;
	void countRest(PhysicsBody &body, float step) override;

private:
	void fallAsleep();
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

// Gives the body what the world has
Datum addBody(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body, const Common::String &name, bool isStatic);

Datum makeTerrain(const DynamicsWorldPtr &world, const DynamicsBodyPtr &body);
DynamicsBodyPtr getTerrain(const DynamicsWorldPtr &world, const Datum &value);	// Of the object

// The methods of the member for terrains
void m_createTerrainDesc(int nargs);
void m_createTerrain(int nargs);
void m_getTerrain(int nargs);
void m_getTerrains(int nargs);
void m_deleteTerrain(int nargs);

// For controllers
void m_createController(int nargs);
void m_getController(int nargs);
void m_getControllers(int nargs);
void m_deleteController(int nargs);
Datum makeHits(const DynamicsWorldPtr &world, const Common::Array<DynamicsHit> &hits);

// For proxy templates
void m_createProxyTemplate(int nargs);
void m_addProxyTemplate(int nargs);
void m_loadProxyTemplate(int nargs);
void m_createRigidBodyFromProxy(int nargs);

// For cloth
void m_createClothResource(int nargs);
void m_createCloth(int nargs);
void m_getCloth(int nargs);
void m_getCloths(int nargs);
void m_deleteCloth(int nargs);

// For springs and constraints
void m_createSpring(int nargs);
void m_createAngularJoint(int nargs);
void m_createLinearJoint(int nargs);
void m_createD6Joint(int nargs);
void m_getSpring(int nargs);
void m_getSprings(int nargs);
void m_getConstraint(int nargs);
void m_getConstraints(int nargs);
void m_deleteSpring(int nargs);
void m_deleteConstraint(int nargs);

} // End of namespace PhysicsXtra

} // End of namespace Director

#endif
