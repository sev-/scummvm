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


#include "director/w3d/w3djoints.h"

namespace Director {

typedef Math::Vector3d Vec;
typedef Math::Quaternion Quat;

// A spring does nothing if it is only that much too long or too short
static const float kSpringSlack = 0.025f;
// How far away from a limit it begins to work: tangents of a quarter and of half an angle, and a distance
static const float kQuarterSlack = 0.025005f;
static const float kHalfSlack = 0.05001f;
static const float kLinearSlack = 0.01f;

static Vec turned(const Quat &rotation, Vec v) {
	rotation.transform(v);
	return v;
}

static Quat conjugated(const Quat &q) {
	return Quat(-q.x(), -q.y(), -q.z(), q.w());
}

static Quat negated(const Quat &q) {
	return Quat(-q.x(), -q.y(), -q.z(), -q.w());
}

static Vec getVector(const Quat &q) {
	return Vec(q.x(), q.y(), q.z());
}

static Vec getNormalized(const Vec &v) {
	const float length = v.length();
	return length > 0 ? v * (1 / length) : Vec();
}

Vec PhysicsJoint::getPoint(int body) const {
	return bodies[body] ? bodies[body]->toWorld(points[body]) : points[body];
}

PhysicsRow PhysicsJoint::makeRow(bool isAngular, const Vec &direction, float error) const {
	PhysicsRow row;
	row.isAngular = isAngular;
	row.direction = direction;
	row.error = error;

	for (int i = 0; i < 2; i++) {
		row.bodies[i] = bodies[i].get();
		if (bodies[i])
			row.arms[i] = getPoint(i) - bodies[i]->getMassPoint();
	}

	return row;
}

void PhysicsDistanceJoint::addRows(Common::Array<PhysicsRow> &rows) const {
	const Vec offset = getPoint(0) - getPoint(1);
	const float distance = offset.length();
	if ((mode == kIfLonger && distance <= length) || (mode == kIfShorter && distance >= length))
		return;

	const float missing = length - distance;
	PhysicsRow row = makeRow(false, distance < std::numeric_limits<float>::epsilon() ? Vec(1, 0, 0) : offset * (1 / distance), missing > 0 ? MAX(missing - kSpringSlack, 0.0f) : MIN(missing + kSpringSlack, 0.0f));
	row.setSpring(stiffness, damping);
	if (mode == kIfLonger)
		row.high = 0;
	else if (mode == kIfShorter)
		row.low = 0;

	rows.push_back(row);
}

void PhysicsFreeJoint::setFrame(int body, const Vec &axis, const Vec &normal) {
	const Vec x = getNormalized(axis);
	const Vec y = getNormalized(normal - x * Vec::dotProduct(x, normal));
	const Vec z = Vec::crossProduct(x, y);
	Math::Matrix3 matrix;
	for (int i = 0; i < 3; i++) {
		matrix(i, 0) = x.getValue(i);
		matrix(i, 1) = y.getValue(i);
		matrix(i, 2) = z.getValue(i);
	}

	frames[body].fromMatrix(matrix);
}

void PhysicsFreeJoint::addRows(Common::Array<PhysicsRow> &rows) const {
	Pose pose;
	for (int i = 0; i < 2; i++) {
		pose.rotations[i] = bodies[i] ? bodies[i]->rotation * frames[i] : frames[i];

		for (int j = 0; j < 3; j++) {
			Vec axis;
			axis.setValue(j, 1);
			pose.axes[i][j] = turned(pose.rotations[i], axis);
		}
	}

	pose.worldOffset = getPoint(1) - getPoint(0);
	for (int i = 0; i < 3; i++)
		pose.offset.setValue(i, Vec::dotProduct(pose.worldOffset, pose.axes[0][i]));
	pose.turn = conjugated(pose.rotations[0]) * pose.rotations[1];
	if (pose.turn.w() < 0)
		pose.turn = negated(pose.turn);

	addDrives(pose, rows);
	addLockedTurns(pose, rows);
	addTurnLimits(pose, rows);
	addLinearLimits(pose, rows);
}

void PhysicsFreeJoint::addDrives(const Pose &pose, Common::Array<PhysicsRow> &rows) const {
	for (int i = 0; i < 3; i++) {
		const float velocity = driveLinearVelocity.getValue(i), position = pose.offset.getValue(i);
		if (!drives[i].isOn || motions[i] == kLocked)
			continue;
		if (motions[i] == kLimited && ((velocity < 0 && position < -linearLimit.value) || (velocity > 0 && position > linearLimit.value)))
			continue;

		PhysicsRow row = makeRow(false, -pose.axes[0][i], 0);
		if (drives[i].isVelocity) {
			row.target = velocity;
			row.high = drives[i].forceLimit;
			row.low = -row.high;
		} else {
			row.error = drivePosition.getValue(i) - position;
			row.setSpring(drives[i].stiffness, drives[i].damping);
		}

		rows.push_back(row);
	}

	Quat target = pose.rotations[0] * driveOrientation;
	if (target.dotProduct(pose.rotations[1]) < 0)
		target = negated(target);
	const bool areAll[] = { true, true, true };
	if (orientationDrive.isOn && motions[kTwist] != kLocked && motions[kSwing1] != kLocked && motions[kSwing2] != kLocked) {
		addOrientation(pose, target, &orientationDrive, areAll, rows);
		return;
	}

	const Vec axis = turned(target, Vec(1, 0, 0));
	const Vec *axes = pose.axes[1];
	const Drive &twist = drives[kTwistDrive], &swing = drives[kSwingDrive];
	if (motions[kTwist] != kLocked && twist.isOn) {
		PhysicsRow row = makeRow(true, axes[0], 0);
		if (twist.isVelocity) {
			row.target = driveAngularVelocity.x();
			row.high = twist.forceLimit;
			row.low = -row.high;
		} else {
			// The turn which is left after the shortest one from the axis to its goal
			const Vec cross = Vec::crossProduct(axis, axes[0]);
			const float w = sqrtf(MAX(2 * (Vec::dotProduct(axis, axes[0]) + 1), 0.0f));
			const Quat swung = (w > 0 ? Quat(cross.x() / w, cross.y() / w, cross.z() / w, w / 2) : Quat()) * target;
			const Quat left = conjugated(pose.rotations[1]) * swung;
			row.error = left.w() < 0 ? 2 * left.x() : -2 * left.x();
			row.setSpring(twist.stiffness, twist.damping);
		}

		rows.push_back(row);
	}

	for (int i = 1; i < 3; i++) {
		if (motions[kTwist + i] == kLocked || !swing.isOn)
			continue;

		if (swing.isVelocity) {
			PhysicsRow row = makeRow(true, pose.axes[0][i], 0);
			row.target = driveAngularVelocity.getValue(i);
			row.high = swing.forceLimit;
			row.low = -row.high;
			rows.push_back(row);
		} else {
			rows.push_back(makeRow(true, axes[i], i == 1 ? Vec::dotProduct(axes[2], axis) : -Vec::dotProduct(axes[1], axis)));
			rows.back().setSpring(swing.stiffness, swing.damping);
		}
	}
}

// Turns the second body to the target
void PhysicsFreeJoint::addOrientation(const Pose &pose, const Quat &target, const Drive *drive, const bool *isUsed, Common::Array<PhysicsRow> &rows) const {
	const Quat start = conjugated(target), &end = pose.rotations[1];
	const Vec error = getVector(start * end);

	// How each part of the error changes with the turn
	const Vec changes[] = { getVector(start * Quat(1, 0, 0, 0) * end), getVector(start * Quat(0, 1, 0, 0) * end), getVector(start * Quat(0, 0, 1, 0) * end) };
	for (int i = 0; i < 3; i++) {
		if (!isUsed[i])
			continue;

		rows.push_back(makeRow(true, Vec(changes[0].getValue(i), changes[1].getValue(i), changes[2].getValue(i)), 2 * error.getValue(i)));
		if (drive)
			rows.back().setSpring(drive->stiffness, drive->damping);
	}
}

void PhysicsFreeJoint::addLockedTurns(const Pose &pose, Common::Array<PhysicsRow> &rows) const {
	const bool areLocked[] = { motions[kTwist] == kLocked, motions[kSwing1] == kLocked, motions[kSwing2] == kLocked };
	if (areLocked[0] + areLocked[1] + areLocked[2] != 1 || areLocked[0]) {
		addOrientation(pose, pose.rotations[1].dotProduct(pose.rotations[0]) < 0 ? negated(pose.rotations[0]) : pose.rotations[0], nullptr, areLocked, rows);
		return;
	}

	// The axis has to stay at a right angle to the one of the other body
	const Vec &other = pose.axes[0][areLocked[1] ? 2 : 1];
	rows.push_back(makeRow(true, Vec::crossProduct(pose.axes[1][0], other), Vec::dotProduct(pose.axes[1][0], other)));
}

void PhysicsFreeJoint::addLimit(bool isAngular, const Vec &direction, float error, const Limit &limit, Common::Array<PhysicsRow> &rows) const {
	PhysicsRow row = makeRow(isAngular, direction, error);
	row.low = 0;
	if (limit.stiffness != 0)
		row.setSpring(limit.stiffness, limit.damping);
	row.restitution = limit.restitution;
	rows.push_back(row);
}

void PhysicsFreeJoint::addTurnLimits(const Pose &pose, Common::Array<PhysicsRow> &rows) const {
	const Vec *axes = pose.axes[0];
	const Vec &axis = pose.axes[1][0];

	// First a turn of the axis, then one around it
	Quat swing = pose.turn, twist(0, 0, 0, 1);
	const float length = sqrtf(swing.x() * swing.x() + swing.w() * swing.w());
	if (length > 0) {
		twist = Quat(swing.x() / length, 0, 0, swing.w() / length);
		swing = Quat(0, (swing.w() * swing.y() - swing.z() * swing.x()) / length, (swing.z() * swing.w() + swing.x() * swing.y()) / length, length);
	}

	const float swings[] = { swing.y(), swing.z() };

	for (int i = 0; i < 2; i++) {
		const Motion other = motions[kSwing2 - i];
		if (motions[kSwing1 + i] != kLimited || other == kLimited)
			continue;

		Vec direction = axes[i + 1];
		const Limit &limit = swingLimits[i];
		float end = tanf(limit.value / 4), slack = kQuarterSlack, angle = swings[i] / (1 + swing.w());
		if (other == kFree) {
			end = tanf(limit.value / 2);
			slack = kHalfSlack;
			direction = Vec::crossProduct(axes[2 - i], axis);

			float parts[3];
			for (int j = 0; j < 3; j++)
				parts[j] = Vec::dotProduct(axis, axes[j]);

			angle = parts[2 - i] / (sqrtf(parts[0] * parts[0] + parts[i + 1] * parts[i + 1]) + 1);
			if (i == 0)
				angle = -angle;
			else
				direction = -direction;
		}

		if (slack - end > angle)
			addLimit(true, -direction, -end - angle, limit, rows);
		if (end - slack < angle)
			addLimit(true, direction, angle - end, limit, rows);
	}

	const float square = swings[0] * swings[0] + swings[1] * swings[1];
	if (motions[kSwing1] == kLimited && motions[kSwing2] == kLimited && square != 0) {
		// The limits are the axes of an ellipse
		const float part = swings[0] * swings[0] / square, otherPart = swings[1] * swings[1] / square;
		const Limit &a = swingLimits[0], &b = swingLimits[1];
		const auto mix = [part, otherPart](float first, float second) {
			const float sum = otherPart * first + part * second;
			return sum != 0 ? first * second / sum : 0;
		};

		const float end = mix(tanf(a.value / 4), tanf(b.value / 4)), angle = sqrtf(square) / (1 + swing.w());
		if (angle > end - kQuarterSlack) {
			Limit limit;
			limit.stiffness = mix(a.stiffness, b.stiffness);
			limit.damping = mix(a.damping, b.damping);
			limit.restitution = mix(a.restitution, b.restitution);
			addLimit(true, getNormalized(axes[1] * swings[0] + axes[2] * swings[1]), angle - end, limit, rows);
		}
	}

	if (motions[kTwist] == kLimited) {
		const float low = tanf(twistLimits[0].value / 4), high = tanf(twistLimits[1].value / 4), angle = twist.x() / (1 + twist.w());
		if (low + kQuarterSlack > angle)
			addLimit(true, -axis, low - angle, twistLimits[0], rows);
		if (high - kQuarterSlack < angle)
			addLimit(true, axis, angle - high, twistLimits[1], rows);
	}
}

void PhysicsFreeJoint::addLinearLimits(const Pose &pose, Common::Array<PhysicsRow> &rows) const {
	Vec offset;
	int lockedCount = 0;
	for (int i = 0; i < 3; i++) {
		if (motions[i] == kLimited)
			offset += pose.axes[0][i] * pose.offset.getValue(i);
		if (motions[i] == kLocked)
			lockedCount++;
	}

	const float distance = offset.length();
	if (distance > 0 && distance - linearLimit.value > -kLinearSlack)
		addLimit(false, offset * (1 / distance), distance - linearLimit.value, linearLimit, rows);

	if (lockedCount == 3 && Vec::dotProduct(pose.worldOffset, pose.worldOffset) > std::numeric_limits<float>::epsilon()) {
		// Along the way back, and across it
		const Vec direction = getNormalized(pose.worldOffset);
		const Vec across = getNormalized(fabsf(direction.z()) > (float)M_SQRT1_2 ? Vec(0, -direction.z(), direction.y()) : Vec(-direction.y(), direction.x(), 0));
		const Vec directions[] = { direction, across, Vec::crossProduct(direction, across) };
		for (int i = 0; i < 3; i++)
			rows.push_back(makeRow(false, directions[i], Vec::dotProduct(directions[i], pose.worldOffset)));
		return;
	}

	for (int i = 0; i < 3; i++)
		if (motions[i] == kLocked)
			rows.push_back(makeRow(false, pose.axes[0][i], pose.offset.getValue(i)));
}

} // End of namespace Director
