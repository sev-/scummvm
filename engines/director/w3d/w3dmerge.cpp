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

#include "common/hash-str.h"
#include "common/hashmap.h"

#include "director/w3d/w3d.h"

namespace Director {

// Gives new names to the items of one kind which are added to a world. References
// to them are changed in the same way.
class W3DWorld::NameMap {
public:
	NameMap(const char *suffix) : _suffix(suffix) {}

	// The name of the default item stays, as the items refer to the one which is there
	template<typename T>
	void reserve(const List<T> &items, const char *defaultName) {
		for (auto &it : items)
			reserve(it->name);
		_names[defaultName] = defaultName;
	}
	void reserve(const Common::String &name) { _reserved[name] = true; }
	void set(const Common::String &from, const Common::String &to) {
		_names[from] = to;
		_reserved[to] = true;
	}

	void apply(Common::String &name) {
		if (_suffix.empty() || name.empty())
			return;

		if (_names.contains(name)) {
			name = _names[name];
			return;
		}

		// Director changes the case of all names
		name.toLowercase();
		if (!_reserved.contains(name))
			return;

		const size_t pos = name.find(_suffix);
		const Common::String base = pos == Common::String::npos ? name : name.substr(0, pos);
		Common::String result;
		do {	// The number goes on for the next name
			result = Common::String::format("%s%s%d", base.c_str(), _suffix.c_str(), ++_number);
		} while (_reserved.contains(result));

		set(name, result);
		name = result;
	}

private:
	typedef Common::HashMap<Common::String, Common::String, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> NameList;
	Common::String _suffix;	// Empty if the names are kept
	NameList _names;
	Common::HashMap<Common::String, bool, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _reserved;
	int _number = 0;
};

struct W3DWorld::NameMaps {
	NameMap materials, textures, shaders, lights, resources, motions, nodes;

	NameMaps(const W3DWorld &world, const char *suffix) : materials(suffix), textures(suffix), shaders(suffix),
			lights(suffix), resources(suffix), motions(suffix), nodes(suffix) {
		for (auto &it : world._materials)
			materials.reserve(it.name);
		textures.reserve(world._textures, "DefaultTexture");
		shaders.reserve(world._shaders, "DefaultShader");
		lights.reserve(world._lights, "");
		resources.reserve(world._modelResources, "DefaultModel");
		motions.reserve(world._motions, "DefaultMotion");
		nodes.reserve(world._nodes, "World");
	}
};

// Items with the same name are replaced. Lingo objects of the old one go on with the new one.
template<typename T>
static void addItem(W3DWorld::List<T> &items, const Common::SharedPtr<T> &item) {
	const int index = W3DWorld::find(items, item->name);
	if (index >= 0)
		*items[index] = *item;
	else
		items.push_back(item);
}

// The same for items which are shared with other worlds
template<typename T>
static void addSharedItem(W3DWorld::List<T> &items, const Common::SharedPtr<T> &item) {
	const int index = W3DWorld::find(items, item->name);
	if (index >= 0)
		items[index] = item;
	else
		items.push_back(item);
}

void W3DWorld::merge(W3DWorld &other, NameMaps &names) {
	for (auto &it : other._materials) {
		names.materials.apply(it.name);
		uint i = 0;
		while (i < _materials.size() && !_materials[i].name.equalsIgnoreCase(it.name))
			i++;
		if (i < _materials.size())
			_materials[i] = it;
		else
			_materials.push_back(it);
	}

	for (auto &it : other._textures) {
		names.textures.apply(it->name);
		addSharedItem(_textures, it);
	}

	for (auto &it : other._shaders) {
		names.shaders.apply(it->name);
		names.materials.apply(it->material);
		for (auto &layer : it->layers)
			names.textures.apply(layer.texture);
		addItem(_shaders, it);
	}

	for (auto &it : other._lights) {
		names.lights.apply(it->name);
		addItem(_lights, it);
	}

	for (auto &it : other._modelResources) {
		names.resources.apply(it->name);
		for (auto &style : it->styles)
			for (auto &shader : style.shaders)
				names.shaders.apply(shader);

		addItem(_modelResources, it);
	}

	for (auto &it : other._motions) {
		names.motions.apply(it->name);

		// Director replaces the tracks, but not the duration
		const int index = find(_motions, it->name);
		if (index >= 0)
			it->duration = _motions[index]->getDuration();
		addSharedItem(_motions, it);
	}

	for (auto &it : other._nodes) {
		if (it->name.equalsIgnoreCase("World"))
			continue;

		names.nodes.apply(it->name);
		names.nodes.apply(it->parent);
		(it->type == kW3DNodeLight ? names.lights : names.resources).apply(it->resource);
		names.shaders.apply(it->shader);

		for (auto &shader : it->shaders)
			names.shaders.apply(shader);
		for (W3DMotionPlayer *player : { &it->keyframePlayer, &it->bonesPlayer })
			for (auto &motion : player->playList)
				names.motions.apply(motion.name);

		it->order += _nodeOrder;
		addItem(_nodes, it);
	}

	_nodeOrder += other._nodeOrder;

	// Items which were here before can use the ones which were replaced
	for (auto &node : _nodes) {
		const int index = find(_modelResources, node->resource);
		if (node->type == kW3DNodeModel && index >= 0 && node->bonesPlayer.skeleton.get() != _modelResources[index]->skeleton.get())
			updateSkeleton(*node);

		for (W3DMotionPlayer *player : { &node->keyframePlayer, &node->bonesPlayer }) {
			for (auto &it : player->playList) {
				const int motion = find(_motions, it.name);
				if (motion >= 0)
					it.motion = _motions[motion];
			}
		}
	}
}

bool W3DWorld::merge(const byte *data, uint32 size, bool hasUniqueNames) {
	W3DWorld other;
	if (!other.load(data, size))
		return false;
	other.fillShaders();
	NameMaps names(*this, hasUniqueNames ? "-copy" : "");
	merge(other, names);
	return true;
}

// Adds a copy, if it is not there yet
template<typename T>
static void copyItem(const W3DWorld::List<T> &from, W3DWorld::List<T> &to, const Common::String &name) {
	const int index = W3DWorld::find(from, name);
	if (index >= 0 && W3DWorld::find(to, name) < 0)
		to.push_back(Common::SharedPtr<T>(new T(*from[index])));
}

void W3DWorld::copyShader(const W3DWorld &source, const Common::String &name) {
	const int index = find(source._shaders, name);
	if (index < 0 || name.equalsIgnoreCase("DefaultShader") || find(_shaders, name) >= 0)
		return;

	const W3DShader &shader = *source._shaders[index];
	copyItem(source._shaders, _shaders, name);
	const W3DMaterial *material = source.getMaterial(shader);
	if (material && !getMaterial(shader))
		_materials.push_back(*material);

	for (auto &layer : shader.layers) {
		const int texture = find(source._textures, layer.texture);
		if (texture >= 0 && !layer.texture.equalsIgnoreCase("DefaultTexture") && find(_textures, layer.texture) < 0)
			_textures.push_back(source._textures[texture]->clone());
	}
}

void W3DWorld::copyNode(const W3DWorld &source, const W3DNode &node) {
	if (find(_nodes, node.name) >= 0)	// Nodes of damaged files can be their own parents
		return;

	Common::SharedPtr<W3DNode> copy(new W3DNode(node));
	copy->keyframePlayer = node.keyframePlayer.clone();
	copy->bonesPlayer = node.bonesPlayer.clone();
	copy->collision.hasPrevious = false;
	copy->visibility &= 3;	// So #front_nodepth becomes #none, the others #front and #back
	copy->order = _nodeOrder++;
	copy->overlays.clear();
	copy->backdrops.clear();
	copy->nextView.reset();
	_nodes.push_back(copy);

	for (const W3DMotionPlayer *player : { &node.keyframePlayer, &node.bonesPlayer })
		for (auto &it : player->playList)
			copyItem(source._motions, _motions, it.name);
	if (node.type == kW3DNodeLight)
		copyItem(source._lights, _lights, node.resource);
	if (node.type == kW3DNodeModel)
		copyItem(source._modelResources, _modelResources, node.resource);

	// Models with the same resource also have their shaders there
	for (auto &other : source._nodes)
		if (other->type == kW3DNodeModel && node.type == kW3DNodeModel && other->resource.equalsIgnoreCase(node.resource))
			for (auto &name : other->shaders)
				copyShader(source, name);

	for (auto &child : source.getChildren(node))
		copyNode(source, *child);
}

// Brings copied items into the order of the originals, their numbers follow it
template<typename T>
static void sortItems(W3DWorld::List<T> &items, const W3DWorld::List<T> &originals) {
	W3DWorld::List<T> result;
	for (auto &it : originals) {
		const int index = W3DWorld::find(items, it->name);
		if (index >= 0)
			result.push_back(items[index]);
	}
	items = result;
}

// Gives the root of a copied branch its new name. The world itself becomes a usual group
static void renameRoot(W3DWorld::List<W3DNode> &nodes, const Common::String &oldName, const Common::String &name) {
	for (auto &it : nodes) {
		if (it->parent.equalsIgnoreCase(oldName))
			it->parent = name;
	}
	W3DNode &root = *nodes[W3DWorld::find(nodes, oldName)];
	root.name = name;
	root.parent = "World";
}

Common::SharedPtr<W3DNode> W3DWorld::cloneNode(const W3DNode &node, const Common::String &name, bool isDeep) {
	const Common::String oldName = node.name, parent = node.parent;
	W3DWorld other;
	other.copyNode(*this, node);
	other._motions.clear();

	if (!isDeep) {
		other._materials.clear();
		other._textures.clear();
		other._shaders.clear();
		other._modelResources.clear();
	}

	for (auto &it : other._modelResources)
		it->styles.clear();	// The models have got their shaders
	sortItems(other._textures, _textures);
	sortItems(other._shaders, _shaders);
	sortItems(other._modelResources, _modelResources);
	sortItems(other._nodes, _nodes);

	const int defaultView = find(other._nodes, "DefaultView");
	if (defaultView > 0)	// Director has it before those of the file
		other._nodes.insert_at(0, other._nodes.remove_at(defaultView));
	other._nodeOrder = 0;

	for (auto &it : other._nodes) {
		it->order = other._nodeOrder++;
		it->pointAtFront = W3DNode().pointAtFront;
		it->pointAtUp = W3DNode().pointAtUp;
	}

	renameRoot(other._nodes, oldName, name);

	NameMaps names(*this, "-copy");
	names.nodes.set(name, name);
	names.motions = NameMap("");
	if (!isDeep)
		names.shaders = names.resources = NameMap("");
	merge(other, names);
	const Common::SharedPtr<W3DNode> result = _nodes[find(_nodes, name)];
	setParent(*result, parent);

	return result;
}

Common::SharedPtr<W3DNode> W3DWorld::cloneModel(const W3DWorld &source, const W3DNode &model, const Common::String &name) {
	W3DWorld other;
	other.copyNode(source, model);
	renameRoot(other._nodes, model.name, name);
	NameMaps names(*this, "-clone");
	names.nodes.set(name, name);
	merge(other, names);
	return _nodes[find(_nodes, name)];
}

Common::SharedPtr<W3DMotion> W3DWorld::cloneMotion(const W3DMotion &motion, const Common::String &name) {
	Common::SharedPtr<W3DMotion> copy(new W3DMotion(motion));
	copy->name = name;
	_motions.push_back(copy);
	return copy;
}

} // End of namespace Director
