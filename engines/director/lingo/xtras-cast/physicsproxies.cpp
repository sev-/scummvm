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
 * The proxy templates of the Xtra Physics, D11.5+: shapes which are made once for some bodies
 *
 *************************************/

#include "director/director.h"
#include "director/lingo/xtras-cast/physicsvalues.h"
#include "director/lingo/xtras-cast/physicsworld.h"
#include "director/lingo/xtras-cast/shockwave3dobject.h"
#include "director/lingo/xtras-cast/shockwave3dxtra.h"
#include "director/w3d/w3ddecomposition.h"

namespace Director {

using namespace PhysicsValues;
using namespace PhysicsXtra;

typedef Common::SharedPtr<PhysicsTemplate> PhysicsTemplatePtr;

namespace {

class DynamicsProxyObject : public ValueObject<DynamicsProxyObject> {
public:
	DynamicsProxyObject(const PhysicsTemplatePtr &shape) : ValueObject("Proxy"), _template(shape) {}

	Common::String asString() override { return "Proxy"; }

	const PhysicsTemplatePtr _template;
};

} // End of anonymous namespace

static const DynamicsProxyObject *toProxy(const Datum &value) {
	return value.type == OBJECT ? dynamic_cast<DynamicsProxyObject *>(value.u.obj) : nullptr;
}

// createProxyTemplate(model resource, #convex, #concave or #convexDecomposed [, options of the last one])
void PhysicsXtra::m_createProxyTemplate(int nargs) {
	static const char *const types[] = { "convex", "concave", "convexDecomposed", nullptr };
	static const char *const options[] = { "depth", "concavity", "mergeVolume", nullptr };
	enum { kConvex, kConcave, kDecomposed };

	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() < 2 || args.size() > 3) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != OBJECT) {
		reportError("Wrong type");
		return;
	}

	if (args[1].type != SYMBOL) {
		reportError("Symbol expected");
		return;
	}

	const int type = findName(types, args[1].asString());
	const Shockwave3DObject *object = dynamic_cast<Shockwave3DObject *>(args[0].u.obj);
	const W3DModelResource *resource = object && object->isModelResource() ? static_cast<const W3DModelResource *>(object->getItem().get()) : nullptr;

	// The simple types only work for the models of files
	if (type < 0 || !resource || !(resource->type == kW3DResourceFile || (type == kDecomposed && resource->type == kW3DResourceMesh))) {
		reportError("Error");
		return;
	}

	float values[] = { 3, 10, 10 };
	if (type == kDecomposed && args.size() > 2 && args[2].type == PARRAY) {
		for (auto &it : args[2].u.parr->arr) {
			const int option = findName(options, it.p.asString());
			if (option < 0) {
				reportError("Invalid parameter");
				return;
			}

			values[option] = it.v.asFloat();
		}
	}

	const PhysicsTemplatePtr result(new PhysicsTemplate());
	result->isConcave = type == kConcave;

	for (auto &mesh : resource->meshes) {
		Common::Array<Math::Vector3d> triangles;
		for (auto &face : mesh.faces)
			for (uint vertex : face.vertices)
				triangles.push_back(mesh.positions[vertex]);

		if (type == kDecomposed)
			result->decompose(triangles, (int)values[0], values[1], values[2]);
		else if (type == kConcave && !result->parts.empty())
			result->parts[0].push_back(triangles);
		else if (!triangles.empty())
			result->parts.push_back(triangles);
	}

	if (result->parts.empty())
		reportError("Error");
	else
		g_lingo->push(Datum(new DynamicsProxyObject(result)));
}

// addProxyTemplate(3D member, template, name) keeps it as a model resource
void PhysicsXtra::m_addProxyTemplate(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 3) {
		reportError("Three parameters expected");
		return;
	}

	Shockwave3DXtraCastMember *member = getWorldMember(args[0]);
	if (!member) {
		g_lingo->pushVoid();
		return;
	}

	const DynamicsProxyObject *proxy = toProxy(args[1]);
	if (!proxy) {
		reportError("Wrong type");
	} else if (args[2].type != STRING) {
		reportError("String expected");
	} else if (W3DWorld::find(member->_world->_modelResources, args[2].asString()) >= 0) {
		reportError("Error");
	} else {
		const Common::SharedPtr<W3DModelResource> resource(new W3DModelResource());
		resource->name = args[2].asString();
		resource->name.toLowercase();
		resource->type = kW3DResourcePhysics;
		resource->physics = proxy->_template;

		for (auto &part : proxy->_template->parts)
			for (auto &point : part)
				resource->boundingRadius = MAX(resource->boundingRadius, point.length());

		member->_world->_modelResources.push_back(resource);
		g_lingo->push(Datum(1));
	}
}

// loadProxyTemplate(name, 3D member)
void PhysicsXtra::m_loadProxyTemplate(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	if (args.size() != 2) {
		reportError("Two parameters expected");
		return;
	}

	if (args[0].type != STRING) {
		reportError("String expected");
		return;
	}

	const Shockwave3DXtraCastMember *member = getWorldMember(args[1]);
	const int index = member ? W3DWorld::find(member->_world->_modelResources, args[0].asString()) : -1;
	const PhysicsTemplatePtr shape = index >= 0 ? member->_world->_modelResources[index]->physics : PhysicsTemplatePtr();
	if (!shape)
		warning("STUB: Physics: loadProxyTemplate(): '%s' is unknown, templates in the file of a 3D member are not read", args[0].asString().c_str());
	g_lingo->push(shape ? Datum(new DynamicsProxyObject(shape)) : Datum());
}

// createRigidBodyFromProxy(name, model, #static or #dynamic, template [, #flipNormals])
void PhysicsXtra::m_createRigidBodyFromProxy(int nargs) {
	const Common::Array<Datum> args = LingoValues::popArgs(nargs);
	const DynamicsWorldPtr world = getWorld();
	if (args.size() < 4) {
		reportError("Wrong number of parameters");
		return;
	}

	if (args[0].type != STRING || args[1].type != STRING) {
		reportError("String expected");
		return;
	}

	const bool isStatic = args[2].asString().equalsIgnoreCase("static");
	if (args[2].type != SYMBOL || (!isStatic && !args[2].asString().equalsIgnoreCase("dynamic"))) {
		reportError("Symbol expected");
		return;
	}

	const DynamicsProxyObject *proxy = toProxy(args[3]);
	if (!proxy) {	// Director crashes
		reportError("Wrong type");
		return;
	}

	const bool isFlipped = args.size() == 5;
	if (isFlipped && args[4].type != SYMBOL) {
		reportError("Symbol expected");
		return;
	}

	if (isFlipped && !args[4].asString().equalsIgnoreCase("flipNormals")) {
		reportError("Value out of range");
		return;
	}

	const int node = world ? W3DWorld::find(world->models->_nodes, args[1].asString()) : -1;
	if (node < 0 || world->models->_nodes[node]->type != kW3DNodeModel || world->findBody(args[0].asString()) || (proxy->_template->isConcave && !isStatic)) {
		reportError("Error");
		return;
	}

	const DynamicsBodyPtr body(new DynamicsBody());
	const Math::Vector3d scale = body->startAt(*world->models, world->models->_nodes[node]);
	proxy->_template->setBody(*body, scale, isFlipped);
	g_lingo->push(addBody(world, body, args[0].asString(), isStatic));
}

} // End of namespace Director
