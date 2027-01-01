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

#include "common/macresman.h"
#include "common/ustr.h"

#include "director/director.h"
#include "director/util.h"
#include "director/flash/player.h"
#include "director/flash/script.h"

namespace Director {

namespace Flash {

// XML, and what movies load from files next to them

struct XMLNodeObject : public Object {
	enum Type {
		kElement = 1,
		kText = 3
	};

	XMLNodeObject() : Object(kXML) {}

	int type = kElement;
	Value name, value;		// Null or a string
	XMLNodeObject *parent = nullptr;
	Common::Array<XMLNodeObject *> children;
	ArrayObject *list = nullptr;	// The children for the movie, or null as long as it does not ask
	Object *attributes = nullptr;	// The last one is the first in the text
	bool isDocument = false;
};

void reachNode(const Object &object, Common::Array<Object *> &found) {
	const XMLNodeObject &node = static_cast<const XMLNodeObject &>(object);
	found.push_back(node.parent);
	found.push_back(node.list);
	found.push_back(node.attributes);
	for (XMLNodeObject *child : node.children)
		found.push_back(child);
}

static Value null() { return Value(static_cast<Object *>(nullptr)); }

static XMLNodeObject *toNode(const Value &value) {
	return value.object && value.object->kind == Object::kXML ? static_cast<XMLNodeObject *>(value.object) : nullptr;
}

static XMLNodeObject *createNode(Script &script, int type, const Common::String &text) {
	XMLNodeObject *node = script.add(new XMLNodeObject());
	node->prototype = script.getPrototype("XMLNode");
	node->type = type;
	node->name = type == XMLNodeObject::kElement ? Value(text) : null();
	node->value = type == XMLNodeObject::kElement ? null() : Value(text);
	return node;
}

static Object *getAttributes(Script &script, XMLNodeObject &node) {
	if (!node.attributes)
		node.attributes = script.createObject();
	return node.attributes;
}

static void updateList(XMLNodeObject &node) {
	if (!node.list)
		return;
	node.list->items.clear();
	for (XMLNodeObject *child : node.children)
		node.list->items.push_back(Value(child));
}

static uint getPlace(const XMLNodeObject &node) {
	uint i = 0;
	while (i < node.parent->children.size() && node.parent->children[i] != &node)
		i++;
	return i;
}

static void removeNode(XMLNodeObject &node) {
	if (!node.parent)
		return;
	node.parent->children.remove_at(getPlace(node));
	updateList(*node.parent);
	node.parent = nullptr;
}

// Before another child, or null for the end
static void insertNode(XMLNodeObject &parent, XMLNodeObject &node, const XMLNodeObject *next) {
	if (node.parent == &parent)
		return;
	for (const XMLNodeObject *it = &parent; it; it = it->parent)
		if (it == &node)
			return;

	removeNode(node);
	node.parent = &parent;
	parent.children.insert_at(next ? getPlace(*next) : parent.children.size(), &node);
	updateList(parent);
}

// Texts

static const struct {
	const char *name;
	char character;
} kEntities[] = {
	{ "lt", '<' }, { "gt", '>' }, { "amp", '&' }, { "quot", '"' }, { "apos", '\'' }
};

static Common::String escapeXML(const Common::String &text) {
	Common::String result;
	for (char c : text) {
		const char *name = nullptr;
		for (auto &entity : kEntities)
			if (entity.character == c)
				name = entity.name;

		result += name ? Common::String::format("&%s;", name) : Common::String(c);
	}

	return result;
}

static Common::String unescapeXML(const Common::String &text, int version) {
	Common::String result;
	for (uint i = 0; i < text.size(); i++) {
		const size_t end = text[i] == '&' ? text.find(';', i) : Common::String::npos;
		if (end == Common::String::npos) {
			result += text[i];
			continue;
		}

		const Common::String name = text.substr(i + 1, end - i - 1);
		Common::String character;
		if (name == "nbsp") {
			character = version < 6 ? "\xa0" : "\xc2\xa0";
		} else if (name.hasPrefix("#")) {
			const bool isHex = name.size() > 2 && name[1] == 'x';
			char *rest = nullptr;
			const char *digits = name.c_str() + (isHex ? 2 : 1);
			const uint32 code = strtoul(digits, &rest, isHex ? 16 : 10);
			if (rest != digits && !*rest && code)
				character = version < 6 ? Common::String((char)code) : Common::U32String(code).encode();
		}

		for (auto &entity : kEntities)
			if (name == entity.name)
				character = Common::String(entity.character);

		if (character.empty()) {
			result += text[i];
		} else {
			result += character;
			i = end;
		}
	}

	return result;
}

static void writeNode(Script &script, const XMLNodeObject &node, Common::String &text, int depth = 0) {
	enum { kMaxNodeDepth = 1000 };
	if (depth > kMaxNodeDepth)
		return;

	if (node.type != XMLNodeObject::kElement) {
		text += node.value.type == Value::kString ? escapeXML(node.value.string) : Common::String();
		return;
	}

	const bool hasName = node.name.type == Value::kString;
	if (hasName)
		text += "<" + node.name.string;

	for (uint i = node.attributes ? node.attributes->properties.size() : 0; i; i--) {
		const Property &property = node.attributes->properties[i - 1];
		if (!property.isDeleted && !(property.flags & Property::kHidden)) {
			const Common::String name = property.name;
			text += " " + name + "=\"" + escapeXML(script.toString(property.value)) + "\"";
		}
	}

	if (node.children.empty()) {
		text += hasName ? " />" : "";
		return;
	}

	text += hasName ? ">" : "";
	for (const XMLNodeObject *child : node.children)
		writeNode(script, *child, text, depth + 1);
	if (hasName)
		text += "</" + node.name.string + ">";
}

// The numbers are those of the property status
enum XMLStatus {
	kXMLFine = 0,
	kXMLOpenData = -2,
	kXMLOpenDeclaration = -3,
	kXMLOpenDocType = -4,
	kXMLOpenComment = -5,
	kXMLBadElement = -6,
	kXMLOpenAttribute = -8,
	kXMLNoEndTag = -9,
	kXMLNoStartTag = -10
};

static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

class XMLReader {
public:
	XMLReader(Script &script, XMLNodeObject &document, const Common::String &text) : _script(script), _document(document), _text(text), _node(&document) {}

	XMLStatus read() {
		const bool isWhiteIgnored = _script.toBoolean(_script.get(&_document, "ignoreWhite"));
		XMLStatus status = kXMLFine;
		while (_pos < _text.size() && !status) {
			if (isWhiteIgnored) {
				uint next = _pos;
				while (isSpace(at(next)))
					next++;
				if (next >= _text.size() || _text[next] == '<')
					_pos = next;
				if (_pos >= _text.size())
					break;
			}

			if (_text[_pos] != '<') {
				const Common::String text = takeUntil("<");
				insertNode(*_node, *createNode(_script, XMLNodeObject::kText, unescapeXML(text, _script._version)), nullptr);
			} else {
				status = readTag();
			}
		}

		return !status && _node != &_document ? kXMLNoEndTag : status;
	}

private:
	char at(uint pos) const { return pos < _text.size() ? _text[pos] : '\0'; }
	bool isAt(const char *word) const { return _text.substr(_pos, strlen(word)) == word; }

	// The end is not taken
	Common::String takeUntil(const char *end) {
		const size_t found = _text.find(end, _pos);
		const uint start = _pos;
		_pos = found == Common::String::npos ? _text.size() : found;
		return _text.substr(start, _pos - start);
	}

	XMLStatus readTag() {
		if (isAt("<?xml")) {
			const Common::String declaration = takeUntil("?>");
			if (_pos >= _text.size())
				return kXMLOpenDeclaration;

			_pos += 2;
			const Value old = _script.get(&_document, "xmlDecl");
			_document.set("xmlDecl", Value((old.isUndefined() ? Common::String() : _script.toString(old)) + declaration + "?>"));
			return kXMLFine;
		}

		if (isAt("<!DOCTYPE")) {
			const uint start = _pos;
			int depth = 0;
			while (_pos < _text.size()) {
				const char c = _text[_pos++];
				depth += c == '<' ? 1 : c == '>' ? -1 : 0;
				if (!depth) {
					_document.set("docTypeDecl", Value(_text.substr(start, _pos - start)));
					return kXMLFine;
				}
			}

			return kXMLOpenDocType;
		}

		if (isAt("<![CDATA[")) {
			_pos += 9;
			const Common::String data = takeUntil("]]>");
			if (_pos >= _text.size())
				return kXMLOpenData;

			_pos += 3;
			insertNode(*_node, *createNode(_script, XMLNodeObject::kText, data), nullptr);
			return kXMLFine;
		}

		if (isAt("<!--")) {
			_pos += 4;
			takeUntil("-->");
			if (_pos >= _text.size())
				return kXMLOpenComment;

			_pos += 3;
			return kXMLFine;
		}

		_pos++;

		return readElement();
	}

	XMLStatus readElement() {
		const uint start = _pos;

		while (!isSpace(at(_pos)) && at(_pos) != '>' && !isAt("/>")) {
			if (_pos >= _text.size())
				return kXMLBadElement;

			_pos++;
		}

		if (_pos == start)
			return kXMLBadElement;

		const Common::String name = unescapeXML(_text.substr(start, _pos - start), _script._version);
		Common::StringArray attributes;
		bool isEmpty = false;
		for (;;) {
			while (isSpace(at(_pos)))
				_pos++;
			if (_pos >= _text.size())
				return kXMLBadElement;

			isEmpty = isAt("/>");
			if (isEmpty || _text[_pos] == '>') {
				_pos += isEmpty ? 2 : 1;
				break;
			}

			const XMLStatus status = readAttribute(attributes);
			if (status)
				return status;
		}

		if (name[0] == '/') {
			const Common::String closed = name.substr(1);
			if (_node->name.type == Value::kString && _node->name.string == closed) {
				_node = _node->parent;
				return kXMLFine;
			}

			// Perhaps only the end before it is missing
			return _node->parent && _node->parent->name.type == Value::kString && _node->parent->name.string == closed ? kXMLNoEndTag : kXMLNoStartTag;
		}

		XMLNodeObject *element = createNode(_script, XMLNodeObject::kElement, name);
		for (uint i = attributes.size(); i; i -= 2)
			_script.set(getAttributes(_script, *element), attributes[i - 2], Value(attributes[i - 1]));
		insertNode(*_node, *element, nullptr);

		// The document knows them too
		const Property *id = element->attributes ? element->attributes->find("id", _script.isExact()) : nullptr;
		if (id && !id->value.string.empty()) {
			const Common::String idName = id->value.string;
			_script.set(&_document, idName, Value(element));
		}

		if (!isEmpty)
			_node = element;

		return kXMLFine;
	}

	XMLStatus readAttribute(Common::StringArray &attributes) {
		const uint start = _pos;

		while (!isSpace(at(_pos)) && at(_pos) != '=' && at(_pos) != '>') {
			if (_pos >= _text.size())
				return kXMLBadElement;

			_pos++;
		}

		const Common::String name = _text.substr(start, _pos - start);
		while (isSpace(at(_pos)))
			_pos++;
		if (name.empty() || at(_pos) != '=')
			return kXMLBadElement;

		_pos++;
		while (isSpace(at(_pos)))
			_pos++;
		const char quote = at(_pos);
		if (quote != '"' && quote != '\'')
			return kXMLBadElement;

		const uint valueStart = ++_pos;

		while (at(_pos) != quote) {
			if (at(_pos) == '<')
				return kXMLBadElement;
			if (_pos >= _text.size() || (_script._version < 7 && (_text[_pos] == '\r' || _text[_pos] == '\n')))
				return kXMLOpenAttribute;

			_pos++;
		}

		attributes.push_back(unescapeXML(name, _script._version));
		attributes.push_back(unescapeXML(_text.substr(valueStart, _pos - valueStart), _script._version));
		_pos++;

		return kXMLFine;
	}

	Script &_script;
	XMLNodeObject &_document, *_node;
	const Common::String _text;
	uint _pos = 0;
};

static void parseXML(Script &script, XMLNodeObject &document, const Common::String &text) {
	while (!document.children.empty())
		removeNode(*document.children.back());
	document.name = document.value = null();
	document.attributes = nullptr;
	document.set("xmlDecl", Value());
	document.set("docTypeDecl", Value());
	const int status = XMLReader(script, document, text).read();
	document.set("status", Value(status));
}

Object *createXML(Script &script, const Common::String &text) {
	XMLNodeObject *document = script.add(new XMLNodeObject());
	document->prototype = script.getPrototype("XML");
	document->name = document->value = null();
	document->isDocument = true;
	if (!text.empty())
		parseXML(script, *document, text);
	return document;
}

Common::String getXMLText(Script &script, Object &object) {
	const XMLNodeObject &node = static_cast<XMLNodeObject &>(object);
	Common::String text;
	if (node.isDocument) {
		static const char *const heads[] = { "xmlDecl", "docTypeDecl" };
		for (const char *head : heads) {
			const Value value = script.get(&object, head);
			text += value.isUndefined() ? Common::String() : script.toString(value);
		}
	}

	writeNode(script, node, text);

	return text;
}

// The methods of nodes

static Value makeNode(Script &script, const Value &self, const Values &args) {
	return args.get(0).isUndefined() || args.get(1).isUndefined() ? Value() : Value(createNode(script, script.toInt(args[0]), script.toString(args[1])));
}

static Value makeXML(Script &script, const Value &self, const Values &args) {
	return Value(createXML(script, args.get(0).isUndefined() ? Common::String() : script.toString(args[0])));
}

static XMLNodeObject *cloneNode(Script &script, const XMLNodeObject &source, bool isDeep, int depth = 0) {
	enum { kMaxCloneDepth = 1000 };
	XMLNodeObject *node = createNode(script, source.type, Common::String());
	node->name = source.name;
	node->value = source.value;

	for (uint i = 0; source.attributes && i < source.attributes->properties.size(); i++)
		if (!source.attributes->properties[i].isDeleted)
			script.set(getAttributes(script, *node), source.attributes->properties[i].name, source.attributes->properties[i].value);
	for (uint i = 0; isDeep && i < source.children.size() && depth < kMaxCloneDepth; i++)
		insertNode(*node, *cloneNode(script, *source.children[i], true, depth + 1), nullptr);

	return node;
}

static Value nodeClone(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node ? Value(cloneNode(script, *node, script.toBoolean(args.get(0)))) : Value();
}

static Value nodeRemove(Script &script, const Value &self, const Values &args) {
	if (XMLNodeObject *node = toNode(self))
		removeNode(*node);
	return Value();
}

static Value nodeInsertBefore(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *node = toNode(self), *child = toNode(args.get(0));
	const XMLNodeObject *next = toNode(args.get(1));
	if (node && child && args.size() > 1 && args[1].type != Value::kNull && (!next || next->parent == node))
		insertNode(*node, *child, next);
	return Value();
}

static Value nodeAppend(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *node = toNode(self), *child = toNode(args.get(0));
	if (node && child)
		insertNode(*node, *child, nullptr);
	return Value();
}

static Value nodeHasChildren(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node ? Value(!node->children.empty()) : Value();
}

static Value nodeToString(Script &script, const Value &self, const Values &args) {
	return toNode(self) ? Value(getXMLText(script, *self.object)) : Value();
}

static bool findNamespace(Script &script, const XMLNodeObject *node, const Common::String &prefix, Common::String &address) {
	const Common::String name = prefix.empty() ? Common::String("xmlns") : "xmlns:" + prefix;
	for (; node; node = node->parent) {
		if (const Property *property = node->attributes ? node->attributes->find(name, true) : nullptr) {
			address = script.toString(property->value);
			return true;
		}
	}

	return false;
}

static Value nodeGetNamespace(Script &script, const Value &self, const Values &args) {
	Common::String address;
	const bool isFound = !args.get(0).isUndefined() && findNamespace(script, toNode(self), script.toString(args[0]), address);
	return isFound && !address.empty() ? Value(address) : null();
}

static Value nodeGetPrefix(Script &script, const Value &self, const Values &args) {
	const Common::String address = script.toString(args.get(0));
	for (const XMLNodeObject *node = args.get(0).isUndefined() ? nullptr : toNode(self); node; node = node->parent) {
		for (uint i = node->attributes ? node->attributes->properties.size() : 0; i; i--) {
			const Property &property = node->attributes->properties[i - 1];
			if (!property.isDeleted && property.name.hasPrefix("xmlns") && script.toString(property.value) == address)
				return Value(property.name.hasPrefix("xmlns:") ? property.name.substr(6) : Common::String());
		}
	}

	return null();
}

static Value xmlCreateElement(Script &script, const Value &self, const Values &args) {
	return args.get(0).isUndefined() ? Value() : Value(createNode(script, XMLNodeObject::kElement, script.toString(args[0])));
}

static Value xmlCreateText(Script &script, const Value &self, const Values &args) {
	return args.get(0).isUndefined() ? Value() : Value(createNode(script, XMLNodeObject::kText, script.toString(args[0])));
}

static Value xmlParse(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *document = toNode(self);
	if (document && document->isDocument && !args.get(0).isUndefined())
		parseXML(script, *document, script.toString(args[0]));
	return Value();
}

// The properties of nodes

static Value nodeName(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *node = toNode(self);
	if (node && !args.get(0).isUndefined())
		node->name = Value(script.toString(args[0]));
	return node ? node->name : Value();
}

static Value nodeValue(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *node = toNode(self);
	if (node && !args.get(0).isUndefined())
		node->value = Value(script.toString(args[0]));
	return node ? node->value : Value();
}

static Value nodeType(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node ? Value(node->type) : Value();
}

static Value nodeAttributes(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *node = toNode(self);
	if (node && args.get(0).type == Value::kObject && args[0].object) {
		const Object *source = args[0].object;
		node->attributes = nullptr;
		for (uint i = 0; i < source->properties.size(); i++)
			if (!source->properties[i].isDeleted && !(source->properties[i].flags & Property::kHidden))
				script.set(getAttributes(script, *node), source->properties[i].name, source->properties[i].value);
	}

	return node ? Value(getAttributes(script, *node)) : Value();
}

static Value nodeChildren(Script &script, const Value &self, const Values &args) {
	XMLNodeObject *node = toNode(self);
	if (!node)
		return Value();

	if (!node->list) {
		node->list = script.createArray();
		updateList(*node);
	}

	return Value(node->list);
}

static Value nodeFirst(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node ? Value(node->children.empty() ? nullptr : node->children.front()) : Value();
}

static Value nodeLast(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node ? Value(node->children.empty() ? nullptr : node->children.back()) : Value();
}

static Value nodeParent(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node ? Value(node->parent) : Value();
}

static Value nodeNext(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	const uint i = node && node->parent ? getPlace(*node) + 1 : 0;
	return node ? Value(i && i < node->parent->children.size() ? node->parent->children[i] : nullptr) : Value();
}

static Value nodePrevious(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	const uint i = node && node->parent ? getPlace(*node) : 0;
	return node ? Value(i ? node->parent->children[i - 1] : nullptr) : Value();
}

static Common::String getPrefix(const XMLNodeObject &node) {
	const size_t colon = node.name.string.find(':');
	return colon == Common::String::npos ? Common::String() : node.name.string.substr(0, colon);
}

static Value nodePrefix(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node && node->name.type == Value::kString ? Value(getPrefix(*node)) : null();
}

static Value nodeLocalName(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	return node && node->name.type == Value::kString ? Value(node->name.string.substr(node->name.string.find(':') + 1)) : null();
}

static Value nodeNamespace(Script &script, const Value &self, const Values &args) {
	const XMLNodeObject *node = toNode(self);
	if (!node || node->name.type != Value::kString)
		return null();
	Common::String address;
	findNamespace(script, node, getPrefix(*node), address);
	return Value(address);
}

// Files. They come with the next step, like in the original

static void decodeVariables(Script &script, Object *object, const Common::String &text) {
	uint pos = 0;
	while (pos < text.size()) {
		const size_t end = MIN<size_t>(text.find('&', pos), text.size());
		const Common::String part = text.substr(pos, end - pos);
		const size_t equal = part.find('=');
		const Common::String name = unescapeText(part.substr(0, equal));
		if (!name.empty())
			script.set(object, name, Value(equal == Common::String::npos ? Common::String() : unescapeText(part.substr(equal + 1))));
		pos = end + 1;
	}
}

void Script::startLoading(const Value &target, const Common::String &url) {
	// The variables of a clip whose movie comes first stay, but not in Director 8.5
	if (target.object && target.object->kind == Object::kClip && g_director->getVersion() >= 900) {
		const Common::SharedPtr<Clip> clip = static_cast<ClipObject *>(target.object)->clip;
		if (_player.isWaitingFor(clip)) {
			_player.startLoading(clip, 0, url, true);
			return;
		}
	}

	Load load;
	load.target = target;
	load.url = url;
	_loads.push_back(load);
}

Common::SeekableReadStream *openFile(const Common::String &url) {
	Common::String path = url.substr(0, url.find('?'));
	if (path.hasPrefixIgnoreCase("file://"))
		path = path.substr(path.hasPrefix("file:///") ? 8 : 7);
	if (path.empty() || path.contains("://"))
		return nullptr;
	const Common::Path found = findPath(path);
	return found.empty() ? nullptr : Common::MacResManager::openFileOrDataFork(found);
}

static bool readFile(const Common::String &url, Common::String &text) {
	Common::ScopedPtr<Common::SeekableReadStream> stream(openFile(url));
	if (!stream)
		return false;

	text = stream->readString(0, stream->size());
	if (text.hasPrefix("\xef\xbb\xbf"))
		text = text.substr(3);

	return true;
}

void Script::finishLoading() {
	const Common::Array<Load> loads = _loads;
	_loads.clear();
	Common::Array<Common::SharedPtr<Clip> > clips;

	for (auto &load : loads) {
		Object *object = load.target.object;
		Common::String text;
		const bool isLoaded = readFile(load.url, text);
		if (!isLoaded)
			warning("Flash::Script::finishLoading(): %s is not there", load.url.c_str());
		_depth++;	// Nobody removes the object

		if (object->kind == Object::kClip) {
			const Common::SharedPtr<Clip> clip = static_cast<ClipObject *>(object)->clip;
			if (isLoaded) {
				decodeVariables(*this, object, text);
				if (Common::find(clips.begin(), clips.end(), clip) == clips.end())
					clips.push_back(clip);
			}
		} else {
			if (isLoaded) {
				object->set("_bytesLoaded", Value(text.size()));
				object->set("_bytesTotal", Value(text.size()));
			}

			Values args;
			args.push_back(isLoaded ? Value(text) : Value());
			callMethod(load.target, "onData", args);
		}

		_depth--;
	}

	// Once in a step, and not if a movie will say it or comes instead
	for (auto &clip : clips) {
		if (_player.isWaitingFor(clip) || _player.hasQueued(clip, kEventData))
			continue;
		if (_version >= 6)
			callHandler(clip, "onData");
		_player.sendEvent(clip, kEventData);
	}
}

static Value fileLoad(Script &script, const Value &self, const Values &args) {
	if (!self.object || args.get(0).isUndefined())
		return false;
	self.object->set("loaded", false);
	script.startLoading(self, script.toString(args[0]));
	return true;
}

static Value fileSend(Script &script, const Value &self, const Values &args) {
	warning("STUB: Flash::fileSend(): Nothing is sent to %s", script.toString(args.get(0)).c_str());
	return true;
}

// The answer is that it did not work
static Value fileSendAndLoad(Script &script, const Value &self, const Values &args) {
	fileSend(script, self, args);
	if (args.get(1).type != Value::kObject || !args[1].object)
		return false;
	args[1].object->set("loaded", false);
	script.startLoading(args[1], "http://");
	return true;
}

static Value fileOnData(Script &script, const Value &self, const Values &args) {
	const bool isLoaded = !args.get(0).isUndefined();
	if (self.object && isLoaded) {
		self.object->set("loaded", true);
		if (XMLNodeObject *document = toNode(self))
			parseXML(script, *document, script.toString(args[0]));
		else
			decodeVariables(script, self.object, script.toString(args[0]));
	}

	Values result;
	result.push_back(isLoaded);

	return script.callMethod(self, "onLoad", result);
}

static Value fileBytesLoaded(Script &script, const Value &self, const Values &args) { return script.get(self, "_bytesLoaded"); }
static Value fileBytesTotal(Script &script, const Value &self, const Values &args) { return script.get(self, "_bytesTotal"); }

static Value makeNothing(Script &script, const Value &self, const Values &args) { return Value(); }

static Value variablesDecode(Script &script, const Value &self, const Values &args) {
	if (self.object)
		decodeVariables(script, self.object, script.toString(args.get(0)));
	return Value();
}

static Value variablesToString(Script &script, const Value &self, const Values &args) {
	Common::StringArray names;
	script.listNames(self.object, names);
	Common::String text;
	for (auto &name : names)
		text += (text.empty() ? "" : "&") + escapeText(name) + "=" + escapeText(script.toString(script.get(self, name)));
	return Value(text);
}

void addXMLClasses(Script &script) {
	static const NativeMethod nodeMethods[] = {
		{ "cloneNode", nodeClone },
		{ "removeNode", nodeRemove },
		{ "insertBefore", nodeInsertBefore },
		{ "appendChild", nodeAppend },
		{ "hasChildNodes", nodeHasChildren },
		{ "toString", nodeToString },
		{ "getNamespaceForPrefix", nodeGetNamespace },
		{ "getPrefixForNamespace", nodeGetPrefix },
		{ nullptr, nullptr }
	};

	static const NativeMethod nodeProperties[] = {
		{ "nodeName", nodeName },
		{ "nodeValue", nodeValue },
		{ "nodeType", nodeType },
		{ "attributes", nodeAttributes },
		{ "childNodes", nodeChildren },
		{ "firstChild", nodeFirst },
		{ "lastChild", nodeLast },
		{ "parentNode", nodeParent },
		{ "nextSibling", nodeNext },
		{ "previousSibling", nodePrevious },
		{ "prefix", nodePrefix },
		{ "localName", nodeLocalName },
		{ "namespaceURI", nodeNamespace },
		{ nullptr, nullptr }
	};

	static const NativeMethod xmlMethods[] = {
		{ "createElement", xmlCreateElement },
		{ "createTextNode", xmlCreateText },
		{ "parseXML", xmlParse },
		{ nullptr, nullptr }
	};

	static const NativeMethod variableMethods[] = {
		{ "decode", variablesDecode },
		{ "toString", variablesToString },
		{ nullptr, nullptr }
	};

	static const NativeMethod fileMethods[] = {
		{ "load", fileLoad },
		{ "send", fileSend },
		{ "sendAndLoad", fileSendAndLoad },
		{ "onData", fileOnData },
		{ "getBytesLoaded", fileBytesLoaded },
		{ "getBytesTotal", fileBytesTotal },
		{ "addRequestHeader", makeNothing },
		{ nullptr, nullptr }
	};

	addClass(script, "XMLNode", makeNode, nodeMethods);
	Object *node = script.getPrototype("XMLNode");
	for (const NativeMethod *it = nodeProperties; it->name; it++) {
		Property &property = node->make(it->name, false);
		property.getter = property.setter = script.createFunction(it->native);
		property.flags = Property::kHidden;
	}

	addClass(script, "XML", makeXML, xmlMethods);
	addClass(script, "LoadVars", makeNothing, variableMethods);
	Object *xml = script.getPrototype("XML"), *variables = script.getPrototype("LoadVars");
	xml->prototype = node;
	static const char *const unknown[] = { "xmlDecl", "docTypeDecl", "loaded" };
	for (const char *name : unknown)
		xml->set(name, Value());

	xml->set("status", Value(0));
	xml->set("ignoreWhite", false);
	Object *const both[] = { xml, variables };
	for (Object *prototype : both) {
		prototype->set("contentType", Value("application/x-www-form-urlencoded"));
		for (const NativeMethod *it = fileMethods; it->name; it++)
			prototype->set(it->name, Value(script.createFunction(it->native)));
	}
}

} // End of namespace Flash

} // End of namespace Director
