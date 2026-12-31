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

#include "common/ptr.h"
#include "common/ustr.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-bytearray.h"
#include "director/lingo/lingo-code.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xtras/n/netlingo.h"
#include "director/lingo/xtras/x/xmlparser.h"

/**************************************************
 *
 * USED IN:
 * Shipped with Director 7-12
 *
 **************************************************/

/*
-- xtra XmlParser
new object me
-- XmlParser Xtra --
parseString object me, string data -- parses the buffer
parseURL object me, string url, * -- parses the specified url
parseByteArray object me, * -- parses the byte array
doneParsing object me -- returns true if it's done parsing a URL
ignoreWhitespace object me, int ignore -- toggles whether to ignore whitespace
getError object me -- returns the error string (if any) generated when parsing
makeList object me -- make a lingo list based on the XML document
makePropList object me -- make a lingo property list based on the XML document

- parseString returns VOID or the text of the error, as does parseByteArray (since D11.5), which takes all bytes. parseURL(url, [#handler], [object]) returns at once. The handler is
  called at the end, in the object if there is one, else in a movie script.
- doneParsing is TRUE at the end and after an error. ignoreWhitespace(TRUE) is the default, texts of spaces only are left out.
- getError: VOID, or a text with the line and the column. The texts are in xmlErrors below.
- makeList: ["ROOT OF XML DOCUMENT": ["!ATTRIBUTES": [:], "name": ["!ATTRIBUTES": ["name": "value"], ...]]]. Texts are
  "!CHARDATA": "text", instructions "!PROCINST": ["NAME": "name", "TEXT": "text"]. [:] after an error.
- makeSubList: the same list for a node. The Xtra does not list this handler.
- makePropList, since D10: [#name: "name", #attributes: [#name: "value"], #child: [...]]. Texts are [#chardata: "text"],
  instructions [#procinst: [#name: "name", #text: "text"]].
- The parser is the root of the document, its nodes are objects too. All their properties are read only:
  type		#element, #text or #procInst
  name		of elements and instructions, else VOID
  text		of texts and instructions, else VOID
  child[n], child[a..b], child.count	nodes
  attributeName[n], attributeName[a..b], attributeName.count
  attributeValue[n], attributeValue["name"] (VOID if there is none), attributeValue[a..b], attributeValue.count
Not implemented: external entities and DTD files, addresses of servers. parseMore exists in no version.
 */

namespace Director {

const char *XmlParserXtra::xlibName = "XmlParser";
const XlibFileDesc XmlParserXtra::fileNames[] = {
	{ "xmlparser",   nullptr },
	{ nullptr,        nullptr },
};

static MethodProto xlibMethods[] = {
	{ "new",				XmlParserXtra::m_new,				0, 0,	700 },
	{ "parseString",		XmlParserXtra::m_parseString,		1, 1,	700 },
	{ "parseURL",			XmlParserXtra::m_parseURL,			-1, 0,	700 },
	{ "parseByteArray",		XmlParserXtra::m_parseByteArray,	1, 1,	1150 },
	{ "doneParsing",		XmlParserXtra::m_doneParsing,		0, 0,	700 },
	{ "ignoreWhitespace",	XmlParserXtra::m_ignoreWhitespace,	1, 1,	700 },
	{ "getError",			XmlParserXtra::m_getError,			0, 0,	700 },
	{ "makeList",			XmlParserXtra::m_makeList,			0, 0,	700 },
	{ "makePropList",		XmlParserXtra::m_makePropList,		0, 0,	1000 },
	{ "makeSubList",		XmlParserXtra::m_makeSubList,		0, 0,	700 },
	{ "getProp",			XmlParserXtra::m_getProp,			-1, 0,	700 },
	{ "getPropRef",			XmlParserXtra::m_getProp,			-1, 0,	700 },
	{ "count",				XmlParserXtra::m_count,				-1, 0,	700 },
	{ nullptr, nullptr, 0, 0, 0 }
};

static BuiltinProto xlibBuiltins[] = {

	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

enum XmlError {
	kXmlNone = 0,
	kXmlNoMemory = 1,
	kXmlSyntax = 2,
	kXmlNoElement = 3,
	kXmlInvalidToken = 4,
	kXmlUnclosedToken = 5,
	kXmlPartialChar = 6,
	kXmlTagMismatch = 7,
	kXmlDuplicateAttribute = 8,
	kXmlJunkAfterDocument = 9,
	kXmlUndefinedEntity = 11,
	kXmlRecursiveEntity = 12,
	kXmlBadCharRef = 14,
	kXmlExternalEntityInAttribute = 16,
	kXmlMisplacedDeclaration = 17,
	kXmlUnknownEncoding = 18,
	kXmlIncorrectEncoding = 19,
	kXmlUnclosedCData = 20
};

// Movies can load any document. The original has no limits, but it crashes with too many levels.
static const int kXmlMaxDepth = 1000;
static const uint kXmlMaxEntityText = 1024 * 1024;

// The texts since kXmlRecursiveEntity do not fit to the errors, titles see them like that
static const char *const xmlErrors[] = {
	"",
	"out of memory",
	"syntax error",
	"no element found",
	"not well-formed",
	"unclosed token",
	"unclosed token",
	"mismatched tag",
	"duplicate attribute",
	"junk after document element",
	"illegal parameter entity reference",
	"undefined entity",
	"reference to invalid character number",
	"reference to binary entity",
	"reference to external entity in attribute",
	"xml processing instruction not at start of external entity",
	"unknown encoding",
	"encoding specified in XML declaration is incorrect",
	"unclosed CDATA section",
	"error in processing external entity reference",
	""
};

static bool isXmlSpace(byte c) {
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool isNameStart(byte c) {
	return Common::isAlpha(c) || c == '_' || c == ':' || c >= 0xC0;
}

static bool isNameChar(byte c) {
	return isNameStart(c) || Common::isDigit(c) || c == '-' || c == '.' || c >= 0x80;
}

bool XmlNode::isWhitespace() const {
	for (uint i = 0; i < text.size(); i++)
		if (!isXmlSpace(text[i]))
			return false;
	return true;
}

// Reads a document without checking it against a DTD
class XmlReader {
public:
	XmlReader(const Common::String &data, bool ignoreWhitespace, bool isText, bool isComplete) : _data(data), _ignoreWhitespace(ignoreWhitespace), _isText(isText), _isComplete(isComplete) {}

	XmlNodePtr read();

	Common::String _error;

private:
	struct Entity {
		Common::String name;
		Common::String value;
		bool isExternal = false;
		bool isOpen = false;
	};
	struct Default {
		Common::String element, name, value;
	};
	typedef const byte *Pos;

	bool fail(int error, Pos pos);
	bool failOutside(Pos p, int error);
	bool at(Pos p, const char *text) const { return _end - p >= (int)strlen(text) && !memcmp(p, text, strlen(text)); }
	Pos find(Pos p, const char *text) const;
	Pos skipSpace(Pos p) const;
	Pos skipName(Pos p) const;
	Pos skipLiteral(Pos p) const;
	Common::String decode(Pos start, Pos end) const;
	Entity *findEntity(const Common::String &name);

	bool checkChars(Pos start, Pos end);
	bool readDeclaration(Pos &p);
	bool readProcInst(Pos &p, XmlNode &parent);
	bool readDocType(Pos &p, XmlNode &parent);
	bool readMarkupDeclaration(Pos &p);
	bool readStartTag(Pos &p, XmlNode &element, bool &isEmpty);
	bool readCharRef(Pos p, Pos end, Common::String &result);
	bool readValue(Pos start, Pos end, Common::String &result);
	bool readContent(Pos p, XmlNodePtr parent, bool inEntity, bool isEmpty = false);
	void addText(XmlNode &parent, const Common::String &text) const;
	Pos getTextEnd(Pos start) const;

	Common::String _data;	// UTF-8
	XmlNodePtr _root;
	Pos _end = nullptr;	// Of the document or an entity
	Pos _entityRef = nullptr;	// Errors inside of an entity are reported here
	Pos _tagStart = nullptr;	// The same for an entity in an attribute, at first the start of the document
	int _depth = 0;	// Of elements and entities
	uint _entityText = 0;	// The length of all replaced entities
	bool _ignoreWhitespace;
	bool _isText;	// Of Lingo, no bytes
	bool _isComplete;	// Else more may follow, and the end is no error
	bool _isUnfinished = false;
	bool _hasExternalSubset = false;
	Common::Array<Entity> _entities;
	Common::Array<Default> _defaults;
};

bool XmlReader::fail(int error, Pos pos) {
	if (!_isComplete && !_entityRef && (error == kXmlNoElement || error == kXmlUnclosedToken || error == kXmlPartialChar || error == kXmlUnclosedCData)) {
		_isUnfinished = true;
		return false;
	}

	if (_entityRef)
		pos = _entityRef;
	const Pos start = (Pos)_data.c_str();
	if (pos < start || pos > start + _data.size())
		pos = start;

	int line = 1, column = 0;
	for (Pos p = start; p < pos; p++) {
		if (*p == '\n' || *p == '\r') {
			if (*p == '\r' && p + 1 < pos && p[1] == '\n')
				p++;
			line++;
			column = 0;
			continue;
		}

		// Only the first byte of a character counts
		if (*p >= 0xC0)
			p += *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : 1;
		column++;
	}

	_error = Common::String::format("%s at line %d, column %d", xmlErrors[error], line, column);

	return false;
}

XmlReader::Pos XmlReader::find(Pos p, const char *text) const {
	while (p < _end && !at(p, text))
		p++;
	return p;
}

XmlReader::Pos XmlReader::skipSpace(Pos p) const {
	while (p < _end && isXmlSpace(*p))
		p++;
	return p;
}

XmlReader::Pos XmlReader::skipName(Pos p) const {
	if (p < _end && isNameStart(*p))
		while (p < _end && isNameChar(*p))
			p++;
	return p;
}

// Goes after the closing quote. Returns the same position if there is no literal.
XmlReader::Pos XmlReader::skipLiteral(Pos p) const {
	if (p >= _end || (*p != '"' && *p != '\''))
		return p;
	Pos q = p + 1;
	while (q < _end && *q != *p)
		q++;
	return q < _end ? q + 1 : p;
}

static Common::String encodeChar(uint32 c) {
	const Common::U32String text(c);
	if (c >= 0x80 && g_director->getVersion() < 1100 && text.encode(g_director->getPlatformEncoding()).decode(g_director->getPlatformEncoding()) != text)
		return "?";
	return text.encode(Common::kUtf8);
}

// Lines end with RETURN
Common::String XmlReader::decode(Pos start, Pos end) const {
	Common::String result;
	for (Pos p = start; p < end; p++) {
		uint32 c = *p;
		if (c == '\r' || c == '\n') {
			if (c == '\r' && p + 1 < end && p[1] == '\n')
				p++;
			result += '\r';
			continue;
		}

		if (c >= 0xC0) {
			const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
			c &= 0x3F >> more;
			for (int i = 0; i < more && p + 1 < end; i++)
				c = c << 6 | (*++p & 0x3F);
		}

		if (c < 0x80)
			result += (char)c;
		else
			result += encodeChar(c);
	}

	return result;
}

XmlReader::Entity *XmlReader::findEntity(const Common::String &name) {
	for (auto &it : _entities)
		if (it.name == name)
			return &it;
	return nullptr;
}

bool XmlReader::checkChars(Pos start, Pos end) {
	for (Pos p = start; p < end; p++) {
		if (*p < ' ' && !isXmlSpace(*p))
			return fail(kXmlInvalidToken, p);
		if (*p < 0x80)
			continue;
		if (*p < 0xC0 || *p >= 0xF8)
			return fail(kXmlInvalidToken, p);

		const int more = *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : 1;
		if (_end - p <= more)
			return fail(kXmlPartialChar, p);

		p += more;
	}

	return true;
}

static Common::CodePage findEncoding(const Common::String &name) {
	static const struct {
		const char *name;
		Common::CodePage page;
	} encodings[] = {
		{ "UTF-8", Common::kUtf8 },
		{ "ISO-8859-1", Common::kISO8859_1 },
		{ "US-ASCII", Common::kASCII },
		{ "Shift_JIS", Common::kWindows932 },
		// Since D11.5 all which Windows has
		{ "ASCII", Common::kASCII },
		{ "ANSI_X3.4-1968", Common::kASCII },
		{ "ISO8859-1", Common::kISO8859_1 },
		{ "latin1", Common::kISO8859_1 },
		{ "ISO-8859-2", Common::kISO8859_2 },
		{ "ISO-8859-5", Common::kISO8859_5 },
		{ "windows-1250", Common::kWindows1250 },
		{ "windows-1251", Common::kWindows1251 },
		{ "windows-1252", Common::kWindows1252 },
		{ "windows-1253", Common::kWindows1253 },
		{ "windows-1254", Common::kWindows1254 },
		{ "windows-1255", Common::kWindows1255 },
		{ "windows-1256", Common::kWindows1256 },
		{ "windows-1257", Common::kWindows1257 },
		{ "macintosh", Common::kMacRoman },
		{ "ibm850", Common::kDos850 },
		{ "ibm852", Common::kDos852 },
		{ "cp866", Common::kDos866 },
		{ "big5", Common::kWindows950 },
		{ "gb2312", Common::kWindows936 }
	};

	for (uint i = 0; i < (g_director->getVersion() >= 1150 ? ARRAYSIZE(encodings) : 4); i++)
		if (name.equalsIgnoreCase(encodings[i].name))
			return encodings[i].page;
	if (g_director->getVersion() >= 1150)
		warning("STUB: XmlParser: the encoding %s is reported as unknown", name.c_str());

	return Common::kCodePageInvalid;
}

// <?xml version='1.0' encoding='...'?>
bool XmlReader::readDeclaration(Pos &p) {
	const Pos close = find(p, "?>");
	if (close >= _end)
		return fail(kXmlUnclosedToken, p);

	Common::CodePage page = Common::kUtf8;
	Pos q = p + 5;
	while ((q = skipSpace(q)) < close) {
		const Pos nameEnd = skipName(q);
		const Common::String name = decode(q, nameEnd);
		Pos value = skipSpace(nameEnd);
		if (name.empty() || value >= close || *value != '=')
			return fail(kXmlSyntax, q);

		value = skipSpace(value + 1);
		q = skipLiteral(value);
		if (q == value || q > close)
			return fail(kXmlSyntax, value);

		// Texts are Unicode by then and the encoding does not matter
		if (name != "encoding" || (_isText && g_director->getVersion() >= 1150))
			continue;

		const Common::String encoding = decode(value + 1, q - 1);
		if (encoding.empty())
			return fail(kXmlSyntax, value + 1);
		if (encoding.hasPrefixIgnoreCase("UTF-16"))
			return fail(kXmlIncorrectEncoding, value + 1);

		page = findEncoding(encoding);
		if (page == Common::kCodePageInvalid)
			return fail(kXmlUnknownEncoding, value + 1);
	}

	p = close + 2;

	const uint offset = p - (Pos)_data.c_str();
	if (page == Common::kASCII) {
		for (uint i = offset; i < _data.size(); i++) {
			if (!(_data[i] & 0x80))
				continue;
			if (g_director->getVersion() < 1150)
				return fail(kXmlInvalidToken, (Pos)_data.c_str() + i);

			_data.setChar(_data[i] & 0x7F, i);
		}
	} else if (page != Common::kUtf8) {
		_data = _data.decode(page).encode(Common::kUtf8);
	}

	p = (Pos)_data.c_str() + offset;
	_end = (Pos)_data.c_str() + _data.size();

	return true;
}

bool XmlReader::readProcInst(Pos &p, XmlNode &parent) {
	const Pos name = p + 2;
	const Pos nameEnd = skipName(name);
	if (nameEnd == name)
		return name < _end ? fail(kXmlInvalidToken, name) : fail(kXmlUnclosedToken, p);

	const Pos close = find(nameEnd, "?>");
	if (close >= _end)
		return fail(kXmlUnclosedToken, p);
	if (nameEnd != close && !isXmlSpace(*nameEnd))
		return fail(kXmlInvalidToken, nameEnd);
	if (!checkChars(nameEnd, close))
		return false;

	XmlNodePtr node(new XmlNode);
	node->type = kXmlProcInst;
	node->name = decode(name, nameEnd);
	if (node->name.equalsIgnoreCase("xml"))
		return fail(kXmlMisplacedDeclaration, p);

	node->text = decode(MIN(skipSpace(nameEnd), close), close);
	parent.children.push_back(node);
	p = close + 2;

	return true;
}

// <!ENTITY name 'value'> and <!ATTLIST element name type 'default'>, others mean nothing here
bool XmlReader::readMarkupDeclaration(Pos &p) {
	Pos close = p;
	while (close < _end && *close != '>') {
		const Pos literalEnd = skipLiteral(close);
		close = literalEnd == close ? close + 1 : literalEnd;
	}

	if (close >= _end)
		return fail(kXmlUnclosedToken, p);

	const bool isEntity = at(p, "<!ENTITY");
	if (isEntity || at(p, "<!ATTLIST")) {
		Pos q = skipSpace(p + (isEntity ? 8 : 9));
		const bool isParameter = isEntity && *q == '%';
		if (isParameter)
			q = skipSpace(q + 1);

		const Pos nameEnd = skipName(q);
		if (nameEnd == q)
			return fail(kXmlSyntax, q);

		const Common::String name = decode(q, nameEnd);
		q = skipSpace(nameEnd);

		if (isEntity) {
			Entity entity;
			entity.name = name;
			const Pos valueEnd = skipLiteral(q);
			entity.isExternal = valueEnd == q;

			if (!entity.isExternal) {
				// References to characters are replaced at once, those to entities later
				for (Pos r = q + 1; r < valueEnd - 1; r++) {
					const Pos semicolon = at(r, "&#") ? find(r, ";") : r;
					if (semicolon == r) {
						entity.value += (char)*r;
						continue;
					}

					Common::String c;
					if (!readCharRef(r, semicolon, c))
						return false;

					entity.value += c;
					r = semicolon;
				}
			}

			// The first declaration counts
			if (!isParameter && !findEntity(name))
				_entities.push_back(entity);
		} else {
			while (q < close) {
				Default attribute;
				attribute.element = name;

				const Pos attrEnd = skipName(q);
				if (attrEnd == q)
					return fail(kXmlSyntax, q);

				attribute.name = decode(q, attrEnd);

				// The type is a word, or a list in brackets, or both
				q = skipSpace(attrEnd);
				q = skipSpace(skipName(q));
				if (*q == '(')
					q = skipSpace(MIN(find(q, ")") + 1, close));

				bool hasValue = true;
				if (*q == '#') {
					const Pos word = q + 1;
					q = skipName(word);
					hasValue = decode(word, q) == "FIXED";
					q = skipSpace(q);
				}

				if (hasValue) {
					const Pos valueEnd = skipLiteral(q);
					if (valueEnd == q || valueEnd > close)
						return fail(kXmlSyntax, q);
					if (!readValue(q + 1, valueEnd - 1, attribute.value))
						return false;

					_defaults.push_back(attribute);
					q = skipSpace(valueEnd);
				}
			}
		}
	}

	p = close + 1;

	return true;
}

bool XmlReader::readDocType(Pos &p, XmlNode &parent) {
	const Pos start = p;
	p = skipSpace(p + 9);
	const Pos nameEnd = skipName(p);
	if (nameEnd == p)
		return p < _end ? fail(kXmlSyntax, p) : fail(kXmlNoElement, p);

	p = skipSpace(nameEnd);

	if (at(p, "SYSTEM") || at(p, "PUBLIC")) {
		_hasExternalSubset = true;
		p = skipSpace(p + 6);
		while (skipLiteral(p) != p)
			p = skipSpace(skipLiteral(p));
	}

	if (at(p, "[")) {
		p = skipSpace(p + 1);

		while (p < _end && *p != ']') {
			if (at(p, "<!--")) {
				const Pos close = find(p + 4, "-->");
				if (close >= _end)
					return fail(kXmlUnclosedToken, p);

				p = close + 3;
			} else if (at(p, "<?")) {
				if (!readProcInst(p, parent))
					return false;
			} else if (at(p, "<!")) {
				if (!readMarkupDeclaration(p))
					return false;
			} else if (*p == '%') {
				// Its declarations are not known, like those of an external subset
				_hasExternalSubset = true;
				p = MIN(find(p, ";") + 1, _end);
			} else {
				return fail(kXmlSyntax, p);
			}

			p = skipSpace(p);
		}

		p = skipSpace(MIN(p + 1, _end));
	}

	if (p >= _end)
		return fail(kXmlUnclosedToken, start);
	if (*p != '>')
		return fail(kXmlSyntax, p);

	p++;

	return true;
}

// From the ampersand to the semicolon
bool XmlReader::readCharRef(Pos p, Pos end, Common::String &result) {
	const bool isHex = p[2] == 'x';
	uint32 c = 0;
	for (Pos q = p + (isHex ? 3 : 2); q < end; q++) {
		if (!(isHex ? Common::isXDigit(*q) : Common::isDigit(*q)))
			return fail(kXmlInvalidToken, q);
		if (c <= 0x10FFFF)
			c = c * (isHex ? 16 : 10) + (Common::isDigit(*q) ? *q - '0' : (*q | 0x20) - 'a' + 10);
	}

	if (c > 0x10FFFF || (c < ' ' && (c == 0 || !isXmlSpace(c))) || (c >= 0xD800 && c < 0xE000) || c == 0xFFFE || c == 0xFFFF)
		return fail(kXmlBadCharRef, p);

	result = c < 0x80 ? Common::String((char)c) : encodeChar(c);

	return true;
}

static const char *getPredefinedEntity(const Common::String &name) {
	return name == "lt" ? "<" : name == "gt" ? ">" : name == "amp" ? "&" : name == "quot" ? "\"" : name == "apos" ? "'" : nullptr;
}

// The value of an attribute, whitespace becomes spaces
bool XmlReader::readValue(Pos start, Pos end, Common::String &result) {
	for (Pos p = start; p < end;) {
		if (*p != '&') {
			Pos q = p;
			while (q < end && *q != '&')
				q++;

			Common::String text = decode(p, q);
			for (uint i = 0; i < text.size(); i++)
				if (isXmlSpace(text[i]))
					text.setChar(' ', i);

			result += text;
			p = q;
			continue;
		}

		Pos semicolon = p;
		while (semicolon < end && *semicolon != ';')
			semicolon++;
		if (semicolon == end)
			return fail(kXmlInvalidToken, end);

		if (p[1] == '#') {
			Common::String c;
			if (!readCharRef(p, semicolon, c))
				return false;

			result += c;
			p = semicolon + 1;
			continue;
		}

		const Common::String name = decode(p + 1, semicolon);
		if (const char *text = getPredefinedEntity(name)) {
			result += text;
		} else if (Entity *entity = findEntity(name)) {
			if (entity->isOpen)
				return fail(kXmlRecursiveEntity, p);
			if (entity->isExternal)
				return fail(kXmlExternalEntityInAttribute, p);

			const Common::String value = entity->value;
			if (value.contains('<'))
				return fail(kXmlInvalidToken, _tagStart);

			const Pos outerRef = _entityRef;
			if (!_entityRef)
				_entityRef = _tagStart;
			_entityText += value.size() + 1;
			if (++_depth > kXmlMaxDepth || _entityText > kXmlMaxEntityText)
				return fail(kXmlNoMemory, p);

			entity->isOpen = true;
			if (!readValue((Pos)value.c_str(), (Pos)value.c_str() + value.size(), result))
				return false;

			_depth--;
			findEntity(name)->isOpen = false;
			_entityRef = outerRef;
		} else if (!_hasExternalSubset) {
			return fail(kXmlUndefinedEntity, p);
		}

		p = semicolon + 1;
	}

	return true;
}

bool XmlReader::readStartTag(Pos &p, XmlNode &element, bool &isEmpty) {
	const Pos start = p;
	_tagStart = p;
	const Pos nameEnd = skipName(p + 1);
	element.name = decode(p + 1, nameEnd);

	// First the form of the whole tag, then its contents
	Common::Array<Pos> ranges;
	Pos q = nameEnd;
	for (;;) {
		const Pos next = skipSpace(q);
		if (next >= _end)
			return fail(kXmlUnclosedToken, start);

		if (*next == '>' || *next == '/') {
			isEmpty = *next == '/';
			if (isEmpty && next + 1 >= _end)
				return fail(kXmlUnclosedToken, start);
			if (isEmpty && next[1] != '>')
				return fail(kXmlInvalidToken, next + 1);

			p = next + (isEmpty ? 2 : 1);
			break;
		}

		const Pos attrEnd = skipName(next);
		if (next == q || attrEnd == next)
			return fail(kXmlInvalidToken, next);

		Pos value = skipSpace(attrEnd);
		if (value < _end && *value != '=')
			return fail(kXmlInvalidToken, value);

		value = skipSpace(value + 1);
		if (value >= _end)
			return fail(kXmlUnclosedToken, start);
		if (*value != '"' && *value != '\'')
			return fail(kXmlInvalidToken, value);

		q = value + 1;

		while (q < _end && *q != *value) {
			if (*q == '<')
				return fail(kXmlInvalidToken, q);

			q++;
		}

		if (q >= _end)
			return fail(kXmlUnclosedToken, start);
		if (!checkChars(value + 1, q))
			return false;

		ranges.push_back(next);
		ranges.push_back(attrEnd);
		ranges.push_back(value + 1);
		ranges.push_back(q);
		q++;
	}

	for (uint i = 0; i < ranges.size(); i += 4) {
		const Common::String name = decode(ranges[i], ranges[i + 1]);
		if (Common::find(element.attributeNames.begin(), element.attributeNames.end(), name) != element.attributeNames.end())
			return fail(kXmlDuplicateAttribute, ranges[i]);

		Common::String value;
		if (!readValue(ranges[i + 2], ranges[i + 3], value))
			return false;

		element.attributeNames.push_back(name);
		element.attributeValues.push_back(value);
	}

	for (auto &it : _defaults) {
		if (it.element == element.name && Common::find(element.attributeNames.begin(), element.attributeNames.end(), it.name) == element.attributeNames.end()) {
			element.attributeNames.push_back(it.name);
			element.attributeValues.push_back(it.value);
			_entityText += it.value.size();
			if (_entityText > kXmlMaxEntityText)
				return fail(kXmlNoMemory, _tagStart);
		}
	}

	return true;
}

void XmlReader::addText(XmlNode &parent, const Common::String &text) const {
	if (text.empty())
		return;

	if (parent.children.empty() || parent.children.back()->type != kXmlText) {
		XmlNodePtr node(new XmlNode);
		node->type = kXmlText;
		parent.children.push_back(node);
	}

	parent.children.back()->text += text;
}

// The content of the parent up to its end tag, or all of an entity
// The end of the last text of an unfinished file, without the beginnings of a character, a line end or "]]>"
XmlReader::Pos XmlReader::getTextEnd(Pos start) const {
	Pos p = start;
	while (p < _end) {
		const int size = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC0 ? 2 : 1;
		if (_end - p < size)
			return p;

		p += size;
	}

	if (p > start && p[-1] == '\r')
		return p - 1;
	for (int i = 0; i < 2 && p > start && p[-1] == ']'; i++)
		p--;

	return p;
}

bool XmlReader::readContent(Pos p, XmlNodePtr parent, bool inEntity, bool isEmpty) {
	Common::Array<XmlNodePtr> open;
	if (!isEmpty)
		open.push_back(parent);

	while (!open.empty()) {
		XmlNode &current = *open.back();
		bool isClosed = false;
		if (p >= _end) {
			if (inEntity && open.size() == 1)
				return true;

			return fail(kXmlNoElement, p);
		}

		if (*p == '&') {
			const Pos name = p + 1;
			const bool isCharRef = at(name, "#");
			Pos semicolon = isCharRef ? name + 1 : name;
			while (semicolon < _end && isNameChar(*semicolon))
				semicolon++;
			if (semicolon >= _end)
				return fail(kXmlUnclosedToken, p);
			if (*semicolon != ';' || semicolon == name)
				return fail(kXmlInvalidToken, semicolon);

			if (isCharRef) {
				Common::String c;
				if (!readCharRef(p, semicolon, c))
					return false;

				addText(current, c);
			} else {
				const Common::String entityName = decode(name, semicolon);
				Entity *entity = findEntity(entityName);
				if (const char *text = getPredefinedEntity(entityName)) {
					addText(current, text);
				} else if (!entity) {
					if (!_hasExternalSubset)
						return fail(kXmlUndefinedEntity, p);
				} else if (entity->isOpen) {
					return fail(kXmlRecursiveEntity, p);
				} else if (entity->isExternal) {
					warning("STUB: XmlReader::readContent(): external entity '%s'", entityName.c_str());
				} else {
					const Common::String value = entity->value;
					const Pos outerEnd = _end;
					const Pos outerRef = _entityRef;
					if (!_entityRef)
						_entityRef = p;

					_entityText += value.size() + 1;
					if (++_depth > kXmlMaxDepth || _entityText > kXmlMaxEntityText)
						return fail(kXmlNoMemory, p);

					entity->isOpen = true;
					_end = (Pos)value.c_str() + value.size();
					if (!readContent((Pos)value.c_str(), open.back(), true))
						return false;

					_depth--;
					findEntity(entityName)->isOpen = false;
					_end = outerEnd;
					_entityRef = outerRef;
				}
			}

			p = semicolon + 1;
		} else if (*p != '<') {
			const Pos start = p;

			while (p < _end && *p != '<' && *p != '&') {
				if (at(p, "]]>"))
					return fail(kXmlInvalidToken, p + 2);

				p++;
			}

			const bool isUnfinished = p >= _end && !_isComplete && !inEntity;
			if (isUnfinished)
				p = getTextEnd(start);
			if (!checkChars(start, p))
				return false;

			// Characters may reach into the markup, see checkChars()
			for (Pos q = start; q < p; q++) {
				if (*q >= 0xC0) {
					q += *q >= 0xF0 ? 3 : *q >= 0xE0 ? 2 : 1;
					p = MAX(p, q + 1);
				}
			}

			addText(current, decode(start, p));

			if (isUnfinished)
				return fail(kXmlNoElement, p);
		} else if (at(p, "</")) {
			const Pos name = p + 2;
			const Pos nameEnd = skipName(name);
			const Pos close = skipSpace(nameEnd);
			if (close >= _end)
				return fail(kXmlUnclosedToken, p);
			if (nameEnd == name || *close != '>')
				return fail(kXmlInvalidToken, close);
			if ((inEntity && open.size() == 1) || decode(name, nameEnd) != current.name)
				return fail(kXmlTagMismatch, name);

			p = close + 1;
			isClosed = true;
		} else if (at(p, "<!--")) {
			const Pos close = find(p + 4, "--");
			if (_end - close < 3)
				return fail(kXmlUnclosedToken, p);
			if (close[2] != '>')
				return fail(kXmlInvalidToken, close + 2);

			p = close + 3;
		} else if (at(p, "<![CDATA[")) {
			const Pos close = find(p + 9, "]]>");
			const bool isUnfinished = close >= _end;
			if (isUnfinished && (_isComplete || inEntity))
				return fail(kXmlUnclosedCData, _end);

			const Pos textEnd = isUnfinished ? getTextEnd(p + 9) : close;
			if (!checkChars(p + 9, textEnd))
				return false;

			addText(current, decode(p + 9, textEnd));
			if (isUnfinished)
				return fail(kXmlUnclosedCData, _end);

			p = close + 3;
		} else if (at(p, "<?")) {
			if (!readProcInst(p, current))
				return false;
		} else if (p + 1 >= _end) {
			return fail(kXmlUnclosedToken, p);
		} else if (!isNameStart(p[1])) {
			return fail(kXmlInvalidToken, p + 1);
		} else {
			XmlNodePtr element(new XmlNode);
			bool isEmptyTag;
			if (!readStartTag(p, *element, isEmptyTag))
				return false;

			current.children.push_back(element);

			if (!isEmptyTag) {
				if (++_depth > kXmlMaxDepth)
					return fail(kXmlNoMemory, p);

				open.push_back(element);
			}
		}

		if (isClosed) {
			if (_ignoreWhitespace) {
				for (int i = (int)current.children.size() - 1; i >= 0; i--)
					if (current.children[i]->type == kXmlText && current.children[i]->isWhitespace())
						current.children.remove_at(i);
			}

			open.pop_back();
			_depth--;
		}
	}

	// The rest of the document
	for (;;) {
		p = skipSpace(p);
		if (p >= _end)
			return true;

		if (at(p, "<!--")) {
			const Pos close = find(p + 4, "-->");
			if (close >= _end)
				return fail(kXmlUnclosedToken, p);

			p = close + 3;
		} else if (at(p, "<?")) {
			if (!readProcInst(p, *_root))
				return false;
		} else {
			return failOutside(p, kXmlJunkAfterDocument);
		}
	}
}

// In front of the root element and after it the parser looks for the parts of a DTD
bool XmlReader::failOutside(Pos p, int error) {
	const Pos start = p++;
	const char *next = " \t\r\n";	// May follow the token
	if (*start >= 0xC0 && _end - start <= (*start >= 0xF0 ? 3 : *start >= 0xE0 ? 2 : 1))
		return fail(kXmlUnclosedToken, start);

	switch (*start) {
	case ',':
	case '[':
	case '(':
	case '|':
	case '>':
		return fail(error, start);

	case '"':
	case '\'':
		p = skipLiteral(start);
		if (p == start)
			return fail(kXmlUnclosedToken, start);

		next = " \t\r\n>%[";
		break;

	case ']':
		if (p < _end && (*p != ']' || p + 1 < _end))
			return fail(error, start);

		return fail(kXmlUnclosedToken, start);

	case ')':
		next = " \t\r\n>,|)*+?";
		break;

	case '#':
	case '%':
		if (p < _end && *start == '%' && (isXmlSpace(*p) || *p == '%'))
			return fail(error, start);
		if (p < _end && !isNameStart(*p))
			return fail(kXmlInvalidToken, p);

		p = skipName(p);
		next = *start == '%' ? ";" : " \t\r\n>%|)";
		break;

	case '<':
		if (p < _end && isNameStart(*p))
			return fail(error, start);
		if (p < _end && *p != '!')
			return fail(kXmlInvalidToken, p);
		if (p + 1 >= _end)
			return fail(kXmlUnclosedToken, start);

		p++;
		if (*p == '[')
			return fail(error, start);

		if (*p == '-') {	// No comment
			p++;
			next = "";
		} else if (!Common::isAlpha(*p) && *p != '_') {
			return fail(kXmlInvalidToken, p);
		} else {
			while (p < _end && (Common::isAlpha(*p) || *p == '_'))
				p++;
			next = " \t\r\n%";
		}
		break;

	default:
		if (!isNameChar(*start))
			return fail(kXmlInvalidToken, start);
		while (p < _end && isNameChar(*p))
			p++;
		next = isNameStart(*start) ? " \t\r\n>,|)[%*+?" : " \t\r\n>,|)[%";
		break;
	}

	if (p >= _end)
		return fail(kXmlUnclosedToken, start);

	return *p && strchr(next, *p) ? fail(error, start) : fail(kXmlInvalidToken, p);
}

XmlNodePtr XmlReader::read() {
	// UTF-16, with a byte order mark or without
	const uint16 first = !_isText && _data.size() >= 2 ? (byte)_data[0] << 8 | (byte)_data[1] : 0;
	if (first == 0xFFFE || first == 0xFEFF || first == 0x3C00 || first == 0x003C) {
		const bool isLittle = first == 0xFFFE || first == 0x3C00;
		Common::U32String text;
		for (uint i = first >= 0xFE00 ? 2 : 0; i + 1 < _data.size(); i += 2)
			text += (byte)_data[i + !isLittle] | (uint32)(byte)_data[i + isLittle] << 8;
		_data = text.encode(Common::kUtf8);
	}

	_end = (Pos)_data.c_str() + _data.size();
	Pos p = (Pos)_data.c_str();
	if (at(p, "\xEF\xBB\xBF")) {
		if (g_director->getVersion() < 1100) {
			fail(kXmlInvalidToken, p);
			return XmlNodePtr();
		}

		p += 3;
	}

	_root = XmlNodePtr(new XmlNode);
	_root->name = "ROOT OF XML DOCUMENT";
	if (at(p, "<?xml") && p + 5 < _end && isXmlSpace(p[5]) && !readDeclaration(p))
		return XmlNodePtr();

	_tagStart = (Pos)_data.c_str();

	for (;;) {
		p = skipSpace(p);
		if (p >= _end) {
			fail(kXmlNoElement, p);
			break;
		}

		if (at(p, "<!--")) {
			const Pos close = find(p + 4, "-->");
			if (close >= _end) {
				fail(kXmlUnclosedToken, p);
				break;
			}

			p = close + 3;
		} else if (at(p, "<?")) {
			if (!readProcInst(p, *_root))
				break;
		} else if (at(p, "<!DOCTYPE")) {
			if (!readDocType(p, *_root))
				break;
		} else if (*p == '<' && p + 1 < _end && isNameStart(p[1])) {
			XmlNodePtr element(new XmlNode);
			bool isEmpty;
			if (!readStartTag(p, *element, isEmpty))
				break;

			_root->children.push_back(element);
			if (!readContent(p, element, false, isEmpty))
				break;

			return _root;
		} else {
			failOutside(p, kXmlSyntax);
			break;
		}
	}

	return _isUnfinished ? _root : XmlNodePtr();
}

XmlParserXtraObject::XmlParserXtraObject(ObjectType ObjectType) :Object<XmlParserXtraObject>("XmlParser") {
	_objType = ObjectType;
}

XmlParserXtraObject::XmlParserXtraObject(const XmlParserXtraObject &obj) : Object<XmlParserXtraObject>(obj) {
}

bool XmlParserXtraObject::hasProp(const Common::String &propName) {
	return _node && (propName.equalsIgnoreCase("type") || propName.equalsIgnoreCase("name") || propName.equalsIgnoreCase("text"));
}

Datum XmlParserXtraObject::getProp(const Common::String &propName) {
	static const char *const types[] = { "element", "text", "procInst" };
	if (!_node)
		return Datum();
	if (propName.equalsIgnoreCase("type"))
		return newSymbol(types[_node->type]);
	if (propName.equalsIgnoreCase("name"))
		return _node->type == kXmlText ? Datum() : Datum(_node->name);

	return _node->type == kXmlElement ? Datum() : Datum(_node->text);
}

void XmlParserXtraObject::parse(const Common::String &data, bool isText, bool isComplete) {
	XmlReader reader(data, _ignoreWhitespace, isText, isComplete);
	_node = reader.read();
	_error = reader._error;
}

// The document of an URL comes later than the call
void XmlParserXtraObject::idle() {
	if (!_loading)
		return;

	_loading = false;
	_done = true;
	const bool ignoreWhitespace = _ignoreWhitespace;
	_ignoreWhitespace = true;

	parse(_loaded, false, false);	// Files are never seen as complete
	_ignoreWhitespace = ignoreWhitespace;
	_loaded.clear();

	const Datum handler = _handler, arg = _handlerArg;
	_handler = _handlerArg = Datum();
	if (handler.type == VOID)
		return;

	// The handler does not see an error yet
	const Common::String error = _error;
	_error.clear();

	if (g_lingo->getHandler(handler.asString()).type != VOIDSYM || (arg.type == OBJECT && arg.u.obj->getMethod(handler.asString()).type != VOIDSYM)) {
		if (arg.type != VOID)
			g_lingo->push(arg);
		g_lingo->executeHandler(handler.asString(), arg.type != VOID ? 1 : 0);
	} else {
		_error = "Error in calling handler when done parsing";
	}

	if (!error.empty())
		_error = error;
}

void XmlParserXtra::open(ObjectType type, const Common::Path &path) {
    XmlParserXtraObject::initMethods(xlibMethods);
    XmlParserXtraObject *xobj = new XmlParserXtraObject(type);
    if (type == kXtraObj) {
        g_lingo->_openXtras.push_back(xlibName);
        g_lingo->_openXtraObjects.push_back(xobj);
    }
    g_lingo->exposeXObject(xlibName, xobj);
    g_lingo->initBuiltIns(xlibBuiltins);
}

void XmlParserXtra::close(ObjectType type) {
    XmlParserXtraObject::cleanupMethods();
    g_lingo->_globalvars[xlibName] = Datum();

}

static XmlParserXtraObject *getMe() {
	return static_cast<XmlParserXtraObject *>(g_lingo->_state->me.u.obj);
}

void XmlParserXtra::m_new(int nargs) {
	g_lingo->push(g_lingo->_state->me);
}

// Only the parser has the handlers, its nodes have just properties
static XmlParserXtraObject *getParser(int nargs) {
	XmlParserXtraObject *me = getMe();
	if (!me->_isNode)
		return me;
	g_lingo->dropStack(nargs);
	g_lingo->lingoError("Handler not found in object");
	return nullptr;
}

void XmlParserXtra::m_parseByteArray(int nargs) {
	XmlParserXtraObject *me = getParser(nargs);
	if (!me)
		return;

	const Datum arg = g_lingo->pop();
	me->_loading = false;
	const ByteArrayObject *bytes = LingoByteArray::toByteArray(arg);
	if (!bytes) {
		me->_node.reset();
		g_lingo->lingoError("Wrong type");
		return;
	}

	me->parse(bytes->_data.empty() ? Common::String() : Common::String((const char *)bytes->_data.data(), bytes->_data.size()), false);
	me->_done = true;
	g_lingo->push(Datum());
}

void XmlParserXtra::m_parseString(int nargs) {
	XmlParserXtraObject *me = getParser(nargs);
	if (!me)
		return;

	const Datum text = g_lingo->pop();
	if (text.type != STRING) {
		g_lingo->lingoError("String expected");
		return;
	}

	me->_loading = false;

	// The parser sees the bytes as they are in memory
	if (g_director->getVersion() >= 1100)
		me->parse(*text.u.s, true);
	else
		me->parse(text.u.s->decode(Common::kUtf8).encode(g_director->getPlatformEncoding()), true);

	me->_done = true;
	g_lingo->push(Datum());
}

void XmlParserXtra::m_parseURL(int nargs) {
	XmlParserXtraObject *me = getParser(nargs);
	if (!me)
		return;

	if (nargs < 1) {
		g_lingo->lingoError("Wrong number of parameters");
		return;
	}

	if (nargs > 3)
		g_lingo->dropStack(nargs - 3);
	const Datum arg = nargs >= 3 ? g_lingo->pop() : Datum();
	const Datum handler = nargs >= 2 ? g_lingo->pop() : Datum();
	const Datum url = g_lingo->pop();
	if (url.type != STRING) {
		g_lingo->lingoError("String expected");
		return;
	}

	me->_node.reset();
	Common::SeekableReadStream *stream = NetLingoXtra::openURL(*url.u.s);
	if (!stream) {
		me->_loading = false;
		me->_done = true;
		me->_error = "Failed to open URL";

		if (g_director->getVersion() >= 1100) {
			g_lingo->lingoError("File not found");
			return;
		}

		g_lingo->push(-2147483646);
		return;
	}

	Common::Array<char> data(stream->size());
	const uint32 size = data.empty() ? 0 : stream->read(data.data(), data.size());
	me->_loaded = size ? Common::String(data.data(), size) : Common::String();

	delete stream;
	me->_handler = handler;
	me->_handlerArg = arg;
	me->_error.clear();
	me->_done = false;
	me->_loading = true;
	g_lingo->callIdle(me);
	g_lingo->push(Datum());
}

void XmlParserXtra::m_doneParsing(int nargs) {
	if (XmlParserXtraObject *me = getParser(nargs))
		g_lingo->push(me->_done ? 1 : 0);
}

void XmlParserXtra::m_ignoreWhitespace(int nargs) {
	XmlParserXtraObject *me = getParser(nargs);
	if (!me)
		return;
	me->_ignoreWhitespace = g_lingo->pop().asInt();
	g_lingo->push(Datum());
}

void XmlParserXtra::m_getError(int nargs) {
	if (XmlParserXtraObject *me = getParser(nargs))
		g_lingo->push(me->_error.empty() ? Datum() : Datum(me->_error));
}

static void addProp(Datum &list, const char *name, const Datum &value) {
	list.u.parr->arr.push_back(PCell(Common::String(name), value));
}

static void addToList(Datum &list, const XmlNode &node, bool ignoreWhitespace) {
	switch (node.type) {
	case kXmlText:
		if (!ignoreWhitespace || !node.isWhitespace())
			addProp(list, "!CHARDATA", node.text);
		break;

	case kXmlProcInst: {
		Datum instruction = newPropList();
		addProp(instruction, "NAME", node.name);
		addProp(instruction, "TEXT", node.text);
		addProp(list, "!PROCINST", instruction);
		break;
	}

	case kXmlElement: {
		Datum attributes = newPropList();
		for (uint i = 0; i < node.attributeNames.size(); i++)
			addProp(attributes, node.attributeNames[i].c_str(), node.attributeValues[i]);

		Datum element = newPropList();
		addProp(element, "!ATTRIBUTES", attributes);
		for (auto &it : node.children)
			addToList(element, *it, ignoreWhitespace);
		addProp(list, node.name.c_str(), element);
		break;
	}
	}
}

void XmlParserXtra::m_makeList(int nargs) {
	XmlParserXtraObject *me = getParser(nargs);
	if (!me)
		return;
	Datum list = newPropList();
	if (me->_node)
		addToList(list, *me->_node, me->_ignoreWhitespace);
	g_lingo->push(list);
}

void XmlParserXtra::m_makeSubList(int nargs) {
	XmlParserXtraObject *me = getMe();
	if (!me->_isNode) {
		g_lingo->lingoError("Handler not found in object");
		return;
	}

	Datum list = newPropList();
	if (me->_node)
		addToList(list, *me->_node, me->_ignoreWhitespace);
	g_lingo->push(list);
}

static Datum makeElementList(const XmlNode &node, bool ignoreWhitespace) {
	Datum attributes = newPropList();
	for (uint i = 0; i < node.attributeNames.size(); i++)
		addSymbolProp(attributes, node.attributeNames[i].c_str(), node.attributeValues[i]);
	Datum children = newList();
	Datum element = newPropList();
	addSymbolProp(element, "name", node.name);
	addSymbolProp(element, "attributes", attributes);
	addSymbolProp(element, "child", children);

	for (auto &it : node.children) {
		if (it->type == kXmlElement) {
			children.u.farr->arr.push_back(makeElementList(*it, ignoreWhitespace));
		} else if (it->type == kXmlProcInst) {
			Datum instruction = newPropList();
			addSymbolProp(instruction, "name", it->name);
			addSymbolProp(instruction, "text", it->text);
			addSymbolProp(element, "procinst", instruction);
		} else if (!ignoreWhitespace || !it->isWhitespace()) {
			addSymbolProp(element, "chardata", it->text);
		}
	}

	return element;
}

void XmlParserXtra::m_makePropList(int nargs) {
	XmlParserXtraObject *me = getParser(nargs);
	if (!me)
		return;

	if (me->_node) {
		for (auto &it : me->_node->children) {
			if (it->type == kXmlElement) {
				g_lingo->push(makeElementList(*it, me->_ignoreWhitespace));
				return;
			}
		}
	}

	g_lingo->push(newPropList());
}

enum XmlListProp {
	kXmlNoList,
	kXmlChild,
	kXmlAttributeName,
	kXmlAttributeValue
};

static XmlListProp getListProp(const Datum &name) {
	const Common::String prop = name.type == SYMBOL ? *name.u.s : Common::String();
	return prop.equalsIgnoreCase("child") ? kXmlChild : prop.equalsIgnoreCase("attributeName") ? kXmlAttributeName :
		prop.equalsIgnoreCase("attributeValue") ? kXmlAttributeValue : kXmlNoList;
}

static Datum getListItem(const XmlNode &node, XmlListProp prop, uint index) {
	if (prop == kXmlAttributeName)
		return node.attributeNames[index];
	if (prop == kXmlAttributeValue)
		return node.attributeValues[index];

	XmlParserXtraObject *child = new XmlParserXtraObject(*getMe());
	child->_node = node.children[index];
	child->_isNode = true;
	return child;
}

// child, attributeName and attributeValue with an index or a range
void XmlParserXtra::m_getProp(int nargs) {
	if (nargs < 2 || nargs > 3) {
		g_lingo->dropStack(nargs);
		g_lingo->lingoError("Wrong number of parameters");
		return;
	}

	const XmlNodePtr node = getMe()->_node;
	const Datum last = nargs == 3 ? g_lingo->pop() : Datum();
	const Datum first = g_lingo->pop();
	const XmlListProp prop = getListProp(g_lingo->pop());

	if (node && prop != kXmlNoList) {
		if (node->type != kXmlElement) {
			g_lingo->push(Datum());
			return;
		}

		if (prop == kXmlAttributeValue && first.type == STRING && nargs == 2) {
			for (uint i = 0; i < node->attributeNames.size(); i++) {
				if (node->attributeNames[i] == *first.u.s) {
					g_lingo->push(node->attributeValues[i]);
					return;
				}
			}

			g_lingo->push(Datum());
			return;
		}

		const int size = prop == kXmlChild ? node->children.size() : node->attributeNames.size();
		const int from = first.asInt();
		const int to = nargs == 3 ? last.asInt() : from;
		if (first.type == INT && (nargs == 2 || last.type == INT) && from >= 1 && from <= size && to >= 1 && to <= size) {
			if (nargs == 2) {
				g_lingo->push(getListItem(*node, prop, from - 1));
				return;
			}

			Datum list = newList();
			for (int i = from; i <= to; i++)
				list.u.farr->arr.push_back(getListItem(*node, prop, i - 1));
			g_lingo->push(list);
			return;
		}
	}

	g_lingo->lingoError("Handler not found in object");
}

void XmlParserXtra::m_count(int nargs) {
	const XmlNodePtr node = getMe()->_node;
	const XmlListProp prop = nargs == 1 ? getListProp(g_lingo->pop()) : kXmlNoList;
	if (nargs != 1)
		g_lingo->dropStack(nargs);
	if (!node || prop == kXmlNoList) {
		g_lingo->lingoError("Handler not found in object");
		return;
	}

	g_lingo->push(node->type != kXmlElement ? 0 : prop == kXmlChild ? (int)node->children.size() : (int)node->attributeNames.size());
}

} // End of namespace Director
