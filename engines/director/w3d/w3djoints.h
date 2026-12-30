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


#ifndef DIRECTOR_W3D_W3DJOINTS_H
#define DIRECTOR_W3D_W3DJOINTS_H

#include "director/w3d/w3dphysics.h"

namespace Director {

// What holds two bodies together, only used by kPhysicsImplicit. Without a body it is the world.
struct PhysicsJoint {
	PhysicsBodyPtr bodies[2];
	Math::Vector3d points[2];	// In the spaces of the bodies

	virtual ~PhysicsJoint() {}
	virtual void addRows(Common::Array<PhysicsRow> &rows) const = 0;

	Math::Vector3d getPoint(int body) const;	// In the world

protected:
	// Along the direction, or around it. The error is what is missing of the first body, or too much of the second one.
	PhysicsRow makeRow(bool isAngular, const Math::Vector3d &direction, float error) const;
};

// Keeps the distance of the points
struct PhysicsDistanceJoint : public PhysicsJoint {
	enum Mode {
		kIfLonger,
		kIfShorter,
		kAlways
	};

	Mode mode = kAlways;
	float length = 0;
	float stiffness = 0, damping = 0;

	void addRows(Common::Array<PhysicsRow> &rows) const override;
};

// Each of the 6 ways to move can be free, limited or locked. The first three are along the axis,
// the normal and the binormal of the first body, the others are turns around those of the second one.
struct PhysicsFreeJoint : public PhysicsJoint {
	enum { kAxis, kNormal, kBinormal, kTwist, kSwing1, kSwing2, kMotionCount };
	enum Motion {
		kLocked,
		kLimited,
		kFree
	};
	struct Limit {
		float value, stiffness, damping, restitution;

		Limit(float newValue = 0, float newStiffness = 0, float newDamping = 0, float newRestitution = 0) :
			value(newValue), stiffness(newStiffness), damping(newDamping), restitution(newRestitution) {}
	};
	// Leads to a position or to a velocity
	struct Drive {
		bool isOn = false, isVelocity = false;
		float stiffness = 0, damping = 0, forceLimit = 0;
	};
	enum { kTwistDrive = 3, kSwingDrive, kDriveCount };

	Motion motions[kMotionCount] = { kFree, kFree, kFree, kFree, kFree, kFree };
	Limit linearLimit, twistLimits[2], swingLimits[2];	// Of the twist the low and the high one
	Drive drives[kDriveCount];
	Drive orientationDrive;		// For all turns at once, used instead of the two others if none is locked
	Math::Vector3d drivePosition, driveLinearVelocity, driveAngularVelocity;
	Math::Quaternion driveOrientation;
	Math::Quaternion frames[2];	// The axis, normal and binormal in the spaces of the bodies

	void setFrame(int body, const Math::Vector3d &axis, const Math::Vector3d &normal);
	void addRows(Common::Array<PhysicsRow> &rows) const override;

private:
	// The bodies as the joint sees them
	struct Pose {
		Math::Vector3d axes[2][3];
		Math::Quaternion rotations[2];
		Math::Vector3d offset;		// From the first point to the second one, along the axes of the first body
		Math::Vector3d worldOffset;
		Math::Quaternion turn;		// Of the second body seen from the first one
	};
	void addDrives(const Pose &pose, Common::Array<PhysicsRow> &rows) const;
	void addOrientation(const Pose &pose, const Math::Quaternion &target, const Drive *drive, const bool *isUsed, Common::Array<PhysicsRow> &rows) const;
	void addLockedTurns(const Pose &pose, Common::Array<PhysicsRow> &rows) const;
	void addTurnLimits(const Pose &pose, Common::Array<PhysicsRow> &rows) const;
	void addLinearLimits(const Pose &pose, Common::Array<PhysicsRow> &rows) const;
	void addLimit(bool isAngular, const Math::Vector3d &direction, float error, const Limit &limit, Common::Array<PhysicsRow> &rows) const;
};

} // End of namespace Director

#endif
