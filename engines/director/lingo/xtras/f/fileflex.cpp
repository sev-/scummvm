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


#include "common/algorithm.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xtras/f/fileflex.h"
#include "director/lingo/xtras/f/fileio.h"

/**************************************************
 *
 * USED IN:
 * Shipped with Director 5
 * getaheadmath
 * Emergency Room: Disaster Strikes
 * World of Natural Hazards
 *
 **************************************************/

/*
-- xtra FileFlex
new object me
forget object me
getv object me --> any
setv object me, any object
-- FFXtra --
*FileFlex * -- FileFlex entry call

The first argument of FileFlex is the number of a command, all others are strings as well, and so is the result:
1 -- open a session                            21 -- number of the current record
2 -- close the session                         24 field[, "D", key] -- text of a memo
3 name[, folder] -- use a table --> its ID     26 field[, "D", key] -- value of a field
4 ID -- close a table                          28 "G"[, fields, key] -- values of all fields, as globals
5 ID -- select a table                         29 -- list of the fields
6 -- close all tables                          30 "G", record -- write a record from globals
7 name[, folder] -- use an index --> its ID    30 "X", record, values -- write a record
9 tag -- select the order                      35 expression -- go to the next record for which it is true
10 record -- go to a record                    38 text, key -- encrypt
11, 12 -- first and last record                39 text, key -- decrypt
13 text -- find a key                          49, 50 text -- upper and lower case
14 number -- skip records                      91 -- close the relation
19 -- number of records                        98 text, width, character, "L"|"R" -- pad lines
 */

namespace Director {

const char *FileFlexXtra::xlibName = "FileFlex";
const XlibFileDesc FileFlexXtra::fileNames[] = {
	{ "fileflex",					nullptr },
	{ "FileFlex Engine",			nullptr },
	{ "FileFlex MU Demo",			nullptr },
	{ "FileFlex 3 PPC",				nullptr },
	{ "FileFlex 3 PPC Single-user",	nullptr },
	{ nullptr,						nullptr },
};

static MethodProto xlibMethods[] = {
	{ "new",				FileFlexXtra::m_new,		 0, 0,	500 },
	{ "forget",				FileFlexXtra::m_forget,		 0, 0,	500 },
	{ "getv",				FileFlexXtra::m_getv,		 0, 0,	500 },
	{ "setv",				FileFlexXtra::m_setv,		 1, 1,	500 },

	{ nullptr, nullptr, 0, 0, 0 }
};

static BuiltinProto xlibBuiltins[] = {
	{ "FileFlex", FileFlexXtra::m_FileFlex, -1, 0, 500, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

namespace {

enum Result {
	kOk = 0,
	kAtStart = 1,
	kAfter = 2,
	kAtEnd = 3,
	kNoRecordNumber = -1,
	kUnknownField = -4,
	kNoRecord = -5,
	kBadArgument = -7,
	kCannotOpen = -120,
	kNoTable = -240,
	kCannotSkip = -300,
	kUnknownTag = -320,
	kNoTag = -345,
	kBadExpression = -530,
	kNoMemo = -610,
	kCannotWrite = -720,
	kNoKey = -960,
	kNoText = -961,
	kBadFolder = -962,
	kNoContainer = -963
};

const uint kPageSize = 512;	// of an index
const uint32 kNoPage = 0xFFFFFFFF;
const uint kMaxTables = 256;
const uint kNameLength = 10;	// Longer names of tags, and of fields to write, are cut

struct Field {
	Common::String name;
	char type;
	uint offset;
	uint length;
	uint decimals;
};

struct Key {
	Common::String key;
	uint32 record;
};

struct Index {
	Common::String path;
	Common::Array<byte> data;
};

struct Tag {
	Common::String name;
	Common::String expression;
	Common::String filter;
	uint index;
	uint32 offset;	// of its header in the index
	uint length;
	bool descending;
	bool unique;
	bool loaded;
	Common::Array<Key> keys;	// in the order in which the records are visited
};

struct Value {
	char type;	// of a field, L for a condition
	Common::String text;
	double number;
	bool truth;

	Value() : type('C'), number(0), truth(false) {}
};

// For none as well, and for zeros, which the constructor of a text does not take
Common::String repeatChar(char c, int count) {
	if (count <= 0)
		return Common::String();
	Common::Array<char> text(count, c);
	return Common::String(text.data(), text.size());
}

bool keyIsLess(const Key &a, const Key &b) {
	const int order = memcmp(a.key.c_str(), b.key.c_str(), MIN(a.key.size(), b.key.size()));
	return order ? order < 0 : a.record < b.record;
}

// Numbers have keys with the order of their bytes
Common::String encodeNumber(double number) {
	byte bytes[8];
	WRITE_BE_FLOAT64(bytes, number);

	if (number < 0) {
		for (uint i = 0; i < ARRAYSIZE(bytes); i++)
			bytes[i] = ~bytes[i];
	} else {
		bytes[0] |= 0x80;
	}

	return Common::String((const char *)bytes, sizeof(bytes));
}

Common::String formatNumber(double number, uint length, uint decimals) {
	const Common::String text = Common::String::format("%*.*f", (int)length, (int)decimals, number);
	return text.size() > length ? repeatChar('*', length) : text;
}

// Only the letters of ASCII, as in an index
Common::String changeCase(Common::String text, bool upper) {
	for (uint i = 0; i < text.size(); i++) {
		const char c = text[i];
		if (upper ? c >= 'a' && c <= 'z' : c >= 'A' && c <= 'Z')
			text.setChar(c ^ 0x20, i);
	}
	return text;
}

int encrypt(Common::String &text, const Common::String &key, bool decrypt) {
	if (key.empty())
		return kNoKey;
	if (text.empty())
		return kNoText;

	Common::Array<char> result;
	for (uint i = 0; i < text.size(); i++) {
		const int c = (signed char)text[i];
		const int k = (signed char)key[i % key.size()];

		// A zero would end the text
		if (decrypt)
			result.push_back((char)(c == k ? 0xFF : c - k));
		else
			result.push_back((char)(c + k + ((uint16)(c + k) > 0xFF ? 1 : 0)));
	}

	text = Common::String(result.data(), result.size());

	return kOk;
}

class Table {
public:
	Table() : _headerSize(0), _recordSize(0), _count(0), _record(0), _tag(-1) {}

	bool open(const Common::String &path);
	bool openIndex(const Common::String &path);
	bool selectTag(const Common::String &name);
	void selectNoTag() { _tag = -1; }

	int go(int record);
	int goFirst();
	int goLast();
	int skip(int number);
	int seek(const Common::String &text);
	int seekNext(const Common::String &text);
	int query(const Common::String &condition);
	int write();
	int append();

	int getCount() const { return _count; }
	int getRecordNumber() const { return _record; }
	bool isDeleted() const { return getRecord()[0] == '*'; }
	const Common::Array<Field> &getFields() const { return _fields; }
	const Field *findField(const Common::String &name) const;
	Common::String getText(const Field &field) const;
	Common::String getTrimmed(const Field &field) const;
	Common::String getMemo(const Field &field) const;
	void setText(const Field &field, const Common::String &text);

private:
	const byte *getRecord() const;
	int goEnd();
	Tag *getTag(bool first);
	bool readKeys(const Common::Array<byte> &data, uint32 page, uint length, char pad, Common::Array<Key> &keys) const;
	void makeKeys(Tag &tag);
	bool getKey(const Tag &tag, Common::String &key) const;
	uint findKey(const Tag &tag, const Common::String &text) const;
	uint findRecord(const Tag &tag) const;
	char getKeyType(const Tag &tag);
	Common::String makeSeekKey(const Tag &tag, const Common::String &text);

	Common::String _path;
	Common::Array<byte> _data;
	Common::Array<byte> _memos;
	Common::Array<byte> _blank;	// the record behind the last one
	Common::Array<Field> _fields;
	Common::Array<Index> _indexes;
	Common::Array<Tag> _tags;
	uint _headerSize;
	uint _recordSize;
	int _count;
	int _record;	// from 1 on, behind the last one at the end, -1 for none
	int _tag;
};

// shortcut: only the operators and functions of the titles are known, add more of them with a title which uses them
class Expression {
public:
	Expression(const Table &table, const Common::String &text) : _table(table), _text(text), _pos(0) {}

	bool evaluate(Value &value) {
		_pos = 0;
		if (parse(0, value)) {
			skipBlanks();
			if (_pos == _text.size())
				return true;
		}

		debugC(3, kDebugXObj, "FileFlex: cannot evaluate '%s' from position %d on", _text.c_str(), _pos);
		return false;
	}

private:
	enum Operator { kNone, kOr, kAnd, kNotEqual, kGreaterEqual, kLessEqual, kEqual, kGreater, kLess, kPlus };

	void skipBlanks() {
		while (_pos < _text.size() && _text[_pos] == ' ')
			_pos++;
	}

	bool accept(const char *token) {
		skipBlanks();
		if (!Common::String(_text.c_str() + _pos).hasPrefixIgnoreCase(token))
			return false;
		_pos += strlen(token);
		return true;
	}

	Operator parseOperator(int minPriority, int &priority);
	static bool apply(Operator op, Value &left, const Value &right);
	bool parse(int minPriority, Value &value);
	bool parseOperand(Value &value);
	bool parseFunction(const Common::String &name, Value &value);

	const Table &_table;
	const Common::String _text;
	uint _pos;
};

Expression::Operator Expression::parseOperator(int minPriority, int &priority) {
	static const struct {
		const char *token;
		Operator op;
		int priority;
	} operators[] = {
		{ ".OR.",	kOr,			1 },
		{ ".AND.",	kAnd,			2 },
		{ "<>",		kNotEqual,		4 },
		{ "#",		kNotEqual,		4 },
		{ ">=",		kGreaterEqual,	4 },
		{ "=>",		kGreaterEqual,	4 },
		{ "<=",		kLessEqual,		4 },
		{ "=<",		kLessEqual,		4 },
		{ "=",		kEqual,			4 },
		{ ">",		kGreater,		4 },
		{ "<",		kLess,			4 },
		{ "+",		kPlus,			5 }
	};

	for (uint i = 0; i < ARRAYSIZE(operators); i++) {
		const uint start = _pos;
		if (!accept(operators[i].token))
			continue;

		priority = operators[i].priority;
		if (priority > minPriority)
			return operators[i].op;

		_pos = start;
		break;
	}

	return kNone;
}

bool Expression::apply(Operator op, Value &left, const Value &right) {
	if (left.type != right.type)
		return false;

	if (op == kPlus) {
		left.text += right.text;
		left.number += right.number;
		return left.type == 'C' || left.type == 'N';
	}

	int order = 0;
	if (op == kOr || op == kAnd) {
		if (left.type != 'L')
			return false;
	} else if (left.type == 'N') {
		order = left.number < right.number ? -1 : left.number > right.number;
	} else if (left.type == 'L') {
		order = left.truth - right.truth;
	} else {
		// The shorter text is equal to the start of the longer one, but less than it
		order = memcmp(left.text.c_str(), right.text.c_str(), MIN(left.text.size(), right.text.size()));
		if (!order && op != kEqual && op != kNotEqual)
			order = (int)left.text.size() - (int)right.text.size();
	}

	switch (op) {
	case kOr:
		left.truth = left.truth || right.truth;
		break;

	case kAnd:
		left.truth = left.truth && right.truth;
		break;

	case kNotEqual:
		left.truth = order != 0;
		break;

	case kGreaterEqual:
		left.truth = order >= 0;
		break;

	case kLessEqual:
		left.truth = order <= 0;
		break;

	case kEqual:
		left.truth = order == 0;
		break;

	case kGreater:
		left.truth = order > 0;
		break;

	default:
		left.truth = order < 0;
		break;
	}

	left.type = 'L';

	return true;
}

bool Expression::parse(int minPriority, Value &value) {
	if (accept(".NOT.")) {
		if (!parse(3, value) || value.type != 'L')
			return false;

		value.truth = !value.truth;
	} else if (!parseOperand(value)) {
		return false;
	}

	int priority = 0;
	while (const Operator op = parseOperator(minPriority, priority)) {
		Value right;
		if (!parse(priority, right) || !apply(op, value, right))
			return false;
	}

	return true;
}

bool Expression::parseOperand(Value &value) {
	skipBlanks();
	const uint start = _pos;
	const char c = _pos < _text.size() ? _text[_pos] : 0;
	if (c == '(') {
		_pos++;
		return parse(0, value) && accept(")");
	}

	if (c == '\'' || c == '"') {
		const size_t end = _text.findFirstOf(c, _pos + 1);
		if (end == Common::String::npos)
			return false;

		value.text = _text.substr(_pos + 1, end - _pos - 1);
		_pos = end + 1;
		return true;
	}

	if (Common::isDigit(c) || c == '-' || c == '.') {
		_pos++;
		while (_pos < _text.size() && (Common::isDigit(_text[_pos]) || _text[_pos] == '.'))
			_pos++;
		value.type = 'N';
		value.number = atof(_text.substr(start, _pos - start).c_str());
		return true;
	}

	while (_pos < _text.size() && (Common::isAlnum(_text[_pos]) || _text[_pos] == '_'))
		_pos++;
	const Common::String name = _text.substr(start, _pos - start);
	if (accept("("))
		return parseFunction(name, value) && accept(")");

	const Field *field = _table.findField(name);
	if (!field)
		return false;

	value.type = field->type;
	value.text = _table.getText(*field);
	value.number = field->type == 'N' ? atof(value.text.c_str()) : 0;
	value.truth = field->type == 'L' && !value.text.empty() && strchr("TtYy", value.text[0]);

	return true;
}

bool Expression::parseFunction(const Common::String &name, Value &value) {
	if (!parse(0, value))
		return false;

	if (name.equalsIgnoreCase("UPPER") && value.type == 'C') {
		value.text = changeCase(value.text, true);
	} else if (name.equalsIgnoreCase("LEFT") && value.type == 'C') {
		Value length;
		if (!accept(",") || !parse(0, length) || length.type != 'N')
			return false;

		value.text = value.text.substr(0, MAX(0, (int)length.number));
	} else if (name.equalsIgnoreCase("STR") && value.type == 'N') {
		Value length, decimals;
		length.number = 10;
		if (accept(",") && !parse(0, length))
			return false;
		if (accept(",") && !parse(0, decimals))
			return false;

		value.text = formatNumber(value.number, CLIP<int>((int)length.number, 0, 250), CLIP<int>((int)decimals.number, 0, 15));
		value.number = 0;
		value.type = 'C';
	} else if ((name.equalsIgnoreCase("DTOC") || name.equalsIgnoreCase("DTOS")) && value.type == 'D') {
		value.type = 'C';	// The format of dates is CCYYMMDD, as in the table
	} else {
		warning("STUB: FileFlex: %s() in the expression '%s'", name.c_str(), _text.c_str());
		return false;
	}

	return true;
}

Common::String replaceExtension(const Common::String &path, const char *extension) {
	const size_t dot = path.findLastOf('.');
	return path.substr(0, dot) + extension;
}

bool hasExtension(const Common::String &path) {
	return path.substr(FileIOXtra::getFolderOf(path).size()).contains('.');
}

bool Table::open(const Common::String &path) {
	_path = hasExtension(path) ? path : path + ".dbf";
	if (!FileIOXtra::readFile(_path, _data) || _data.size() < 32)
		return false;

	_count = READ_LE_UINT32(&_data[4]);
	_headerSize = READ_LE_UINT16(&_data[8]);
	_recordSize = READ_LE_UINT16(&_data[10]);
	if (_headerSize > _data.size() || !_recordSize || _count < 0 || (uint)_count > (_data.size() - _headerSize) / _recordSize)
		return false;

	_blank.resize(_recordSize);
	Common::fill(_blank.begin(), _blank.end(), ' ');

	uint offset = 1;	// behind the mark of deleted records
	for (uint pos = 32; pos + 32 <= _headerSize && _data[pos] != '\r'; pos += 32) {
		Field field;
		field.name = Common::String((const char *)&_data[pos], Common::strnlen((const char *)&_data[pos], 11));
		field.type = _data[pos + 11];
		field.offset = offset;
		field.length = _data[pos + 16];
		field.decimals = _data[pos + 17];

		if (field.type == 'C') {	// Long texts have the high byte there
			field.length |= field.decimals << 8;
			field.decimals = 0;
		}

		offset += field.length;
		if (offset > _recordSize || !field.type)
			return false;

		_fields.push_back(field);
	}

	FileIOXtra::readFile(replaceExtension(_path, ".fpt"), _memos);
	if (_data[28] & 1)
		openIndex(replaceExtension(_path, ".cdx"));
	goFirst();
	return true;
}

bool Table::openIndex(const Common::String &path) {
	Index index;
	index.path = hasExtension(path) ? path : path + ".cdx";
	for (const Index &other : _indexes) {
		if (other.path.equalsIgnoreCase(index.path))
			return true;
	}

	if (!FileIOXtra::readFile(index.path, index.data) || index.data.size() < 2 * kPageSize)
		return false;

	Common::Array<Key> tags;
	if (!readKeys(index.data, READ_LE_UINT32(&index.data[0]), READ_LE_UINT16(&index.data[12]), ' ', tags))
		return false;

	for (const Key &entry : tags) {
		if (entry.record > index.data.size() || index.data.size() - entry.record < 2 * kPageSize)
			return false;

		const byte *header = &index.data[entry.record];
		const char *expression = (const char *)header + kPageSize;
		Tag tag;
		tag.name = entry.key;
		tag.name.trim();
		tag.index = _indexes.size();
		tag.offset = entry.record;
		tag.length = READ_LE_UINT16(header + 12);
		tag.unique = header[14] & 1;
		tag.descending = READ_LE_UINT16(header + 502) != 0;
		tag.expression = Common::String(expression, Common::strnlen(expression, kPageSize));

		const uint next = tag.expression.size() + 1;
		if ((header[14] & 8) && next < kPageSize)
			tag.filter = Common::String(expression + next, Common::strnlen(expression + next, kPageSize - next));

		tag.loaded = false;
		_tags.push_back(tag);
	}

	_indexes.push_back(index);

	return true;
}

// The leaves of the tree are a list with all keys in their order, packed from both ends of a page
bool Table::readKeys(const Common::Array<byte> &data, uint32 page, uint length, char pad, Common::Array<Key> &keys) const {
	uint pages = data.size() / kPageSize;	// A damaged index must not run for ever
	while (true) {
		if (page > data.size() - kPageSize || !pages-- || length > 240)
			return false;
		if (READ_LE_UINT16(&data[page]) & 2)
			break;

		page = READ_BE_UINT32(&data[page + 12 + length + 4]);
	}

	pages = data.size() / kPageSize;
	Common::String key;
	while (page != kNoPage) {
		if (page > data.size() - kPageSize || !pages--)
			return false;

		const byte *leaf = &data[page];
		const uint count = READ_LE_UINT16(leaf + 2);
		const uint32 recordMask = READ_LE_UINT32(leaf + 14);
		const byte recordBits = leaf[20], sameBits = leaf[21], size = leaf[23];
		uint end = kPageSize;
		if (size > 8 || recordBits + sameBits >= 64 || 24 + count * size > kPageSize)
			return false;

		for (uint i = 0; i < count; i++) {
			uint64 bits = 0;
			for (uint j = size; j-- > 0;)
				bits = (bits << 8) | leaf[24 + i * size + j];
			const uint same = (bits >> recordBits) & leaf[18];
			const uint padding = (bits >> (recordBits + sameBits)) & leaf[19];
			if (same > key.size() || same + padding > length || length - same - padding > end)
				return false;

			const uint stored = length - same - padding;
			end -= stored;
			key = key.substr(0, same) + Common::String((const char *)leaf + end, stored);
			Key entry;
			entry.key = key + repeatChar(pad, padding);
			entry.record = (uint32)bits & recordMask;
			keys.push_back(entry);
		}

		page = READ_LE_UINT32(leaf + 8);
	}

	return true;
}

bool Table::getKey(const Tag &tag, Common::String &key) const {
	Value value;
	if (!Expression(*this, tag.expression).evaluate(value))
		return false;

	if (value.type == 'N')
		key = encodeNumber(value.number);
	else if (value.type == 'C')
		key = value.text;
	else
		return false;

	return true;
}

void Table::makeKeys(Tag &tag) {
	const int record = _record;
	for (_record = 1; _record <= _count; _record++) {
		Value value;
		Key key;
		key.record = _record;
		if (!tag.filter.empty() && Expression(*this, tag.filter).evaluate(value) && !value.truth)
			continue;

		if (!getKey(tag, key.key)) {
			warning("STUB: FileFlex: Order of the records by '%s'", tag.expression.c_str());
			break;
		}

		tag.keys.push_back(key);
	}

	_record = record;
	Common::sort(tag.keys.begin(), tag.keys.end(), keyIsLess);

	if (tag.unique) {
		Common::Array<Key> keys;
		for (const Key &key : tag.keys) {
			if (keys.empty() || keys.back().key != key.key)
				keys.push_back(key);
		}

		tag.keys = keys;
	}
}

char Table::getKeyType(const Tag &tag) {
	Value value;
	return Expression(*this, tag.expression).evaluate(value) ? value.type : 'C';
}

Tag *Table::getTag(bool first) {
	if (_tag < 0 && (!first || _tags.empty()))
		return nullptr;

	Tag &tag = _tags[MAX(_tag, 0)];
	if (tag.loaded)
		return &tag;

	tag.loaded = true;

	// The keys of an index can have another text than the table: World of Natural Hazards encrypted only the latter
	const Common::Array<byte> &data = _indexes[tag.index].data;
	const uint32 root = READ_LE_UINT32(&data[tag.offset]);
	if (root && !readKeys(data, root, tag.length, getKeyType(tag) == 'C' ? ' ' : 0, tag.keys))
		warning("FileFlex: The index '%s' is damaged", _indexes[tag.index].path.c_str());
	else if (!root)
		makeKeys(tag);
	if (tag.descending)
		Common::reverse(tag.keys.begin(), tag.keys.end());

	return &tag;
}

bool Table::selectTag(const Common::String &name) {
	for (uint i = 0; i < _tags.size(); i++) {
		if (_tags[i].name.equalsIgnoreCase(name.substr(0, kNameLength))) {
			_tag = i;
			return true;
		}
	}
	return false;
}

const byte *Table::getRecord() const {
	return _record >= 1 && _record <= _count ? &_data[_headerSize + (_record - 1) * _recordSize] : _blank.data();
}

const Field *Table::findField(const Common::String &name) const {
	Common::String trimmed = name;
	while (trimmed.hasSuffix(" "))
		trimmed.deleteLastChar();
	for (const Field &field : _fields) {
		if (field.name.equalsIgnoreCase(trimmed))
			return &field;
	}

	return nullptr;
}

Common::String Table::getText(const Field &field) const {
	return Common::String((const char *)getRecord() + field.offset, field.length);
}

Common::String Table::getTrimmed(const Field &field) const {
	Common::String text = getText(field);
	if (field.type == 'C') {
		while (text.hasSuffix(" "))
			text.deleteLastChar();
	} else if (field.type == 'N') {
		while (text.hasPrefix(" "))
			text.deleteChar(0);
	}

	return text;
}

Common::String Table::getMemo(const Field &field) const {
	const Common::String number = getText(field);
	const uint32 block = field.length == 4 ? READ_LE_UINT32(number.c_str()) : atoi(number.c_str());
	if (_memos.size() < 8 || (field.length == 4 && number == "    "))
		return Common::String();

	const uint64 pos = (uint64)block * READ_BE_UINT16(&_memos[6]);
	if (!pos || pos + 8 > _memos.size())
		return Common::String();

	const uint32 size = MIN<uint64>(READ_BE_UINT32(&_memos[pos + 4]), _memos.size() - pos - 8);
	return Common::String((const char *)_memos.data() + pos + 8, size);
}

void Table::setText(const Field &field, const Common::String &text) {
	if (_record < 1 || _record > _count)
		return;

	byte *to = &_data[_headerSize + (_record - 1) * _recordSize + field.offset];
	Common::String value = text;
	if (field.type == 'N')
		value = formatNumber(atof(text.c_str()), field.length, field.decimals);
	else if (field.type == 'L')
		value = !text.empty() && strchr("TtYy", text[0]) ? "T" : "F";

	memset(to, ' ', field.length);
	memcpy(to, value.c_str(), MIN<uint>(value.size(), field.length));
}

int Table::goEnd() {
	_record = _count + 1;
	return kAtEnd;
}

int Table::go(int record) {
	if (record < 1 || record > _count) {
		_record = -1;
		return kNoRecord;
	}
	_record = record;
	return kOk;
}

int Table::goFirst() {
	if (const Tag *tag = getTag(false))
		return tag->keys.empty() ? goEnd() : go(tag->keys[0].record);
	return _count ? go(1) : goEnd();
}

int Table::goLast() {
	if (const Tag *tag = getTag(false))
		return tag->keys.empty() ? goEnd() : go(tag->keys.back().record);
	return _count ? go(_count) : goEnd();
}

uint Table::findKey(const Tag &tag, const Common::String &text) const {
	uint i = 0;
	for (; i < tag.keys.size(); i++) {
		const int order = memcmp(tag.keys[i].key.c_str(), text.c_str(), MIN(tag.keys[i].key.size(), text.size()));
		if (tag.descending ? order <= 0 : order >= 0)
			break;
	}
	return i;
}

uint Table::findRecord(const Tag &tag) const {
	uint i = 0;
	while (i < tag.keys.size() && (int)tag.keys[i].record != _record)
		i++;
	return i;
}

int Table::skip(int number) {
	const Tag *tag = getTag(false);
	if (!tag) {
		if (_record < 1)
			return kNoRecord;

		const int record = _record + number;
		if (record > _count)
			return goEnd();
		if (record >= 1)
			return go(record);

		goFirst();

		return kAtStart;
	}

	int pos = _record > _count ? tag->keys.size() : findRecord(*tag);
	if (_record <= _count && pos == (int)tag->keys.size()) {
		// The index does not have this record: go on from its place there
		Common::String key;
		if (!getKey(*tag, key))
			return kNoRecord;

		pos = findKey(*tag, key);
		if (number > 0)
			number--;
	}

	pos += number;
	if (pos >= (int)tag->keys.size())
		return goEnd();
	if (pos >= 0)
		return go(tag->keys[pos].record);

	goFirst();

	return kAtStart;
}

Common::String Table::makeSeekKey(const Tag &tag, const Common::String &text) {
	return getKeyType(tag) == 'N' ? encodeNumber(atof(text.c_str())) : text;
}

int Table::seek(const Common::String &text) {
	const Tag *tag = getTag(true);
	if (!tag)
		return kNoTag;

	const Common::String key = makeSeekKey(*tag, text);
	const uint pos = findKey(*tag, key);
	if (pos == tag->keys.size())
		return goEnd();

	const int result = go(tag->keys[pos].record);
	return result ? result : memcmp(tag->keys[pos].key.c_str(), key.c_str(), MIN(tag->keys[pos].key.size(), key.size())) ? kAfter : kOk;
}

int Table::seekNext(const Common::String &text) {
	const Tag *tag = getTag(true);
	if (!tag)
		return kNoTag;

	const Common::String key = makeSeekKey(*tag, text);
	const uint pos = findRecord(*tag);
	if (pos == tag->keys.size() || memcmp(tag->keys[pos].key.c_str(), key.c_str(), MIN(tag->keys[pos].key.size(), key.size())))
		return seek(text);

	if (pos + 1 < tag->keys.size()) {
		const Key &next = tag->keys[pos + 1];
		if (!memcmp(next.key.c_str(), key.c_str(), MIN(next.key.size(), key.size())))
			return go(next.record);
	}

	goLast();

	return kAtEnd;
}

int Table::query(const Common::String &condition) {
	if (_record < 1)
		return kNoRecord;

	Expression expression(*this, condition);
	while (true) {
		Value value;
		if (!expression.evaluate(value) || (value.type != 'L' && value.type != 'N'))
			return kBadExpression;
		if (value.truth || value.number)
			return kOk;

		const int result = skip(1);
		if (result)
			return result;
	}
}

int Table::append() {
	_data.resize(_headerSize + _count * _recordSize);
	_data.push_back(_blank);
	_data.push_back(0x1A);	// the end of the table
	_count++;
	WRITE_LE_UINT32(&_data[4], _count);
	return go(_count);
}

int Table::write() {
	// shortcut: no trees are written, an index without a root gets its keys from the table. Write them when the saved
	// files must be good for other programs, or when a table gets too large for that
	bool ok = true;
	for (Tag &tag : _tags) {
		tag.loaded = false;
		tag.keys.clear();
	}

	for (uint i = 0; i < _indexes.size(); i++) {
		bool changed = false;
		for (const Tag &tag : _tags) {
			byte *root = &_indexes[i].data[tag.index == i ? tag.offset : 0];
			if (tag.index == i && READ_LE_UINT32(root)) {
				WRITE_LE_UINT32(root, 0);
				changed = true;
			}
		}

		if (changed)
			ok = FileIOXtra::writeFile(_indexes[i].path, _indexes[i].data) && ok;
	}

	return FileIOXtra::writeFile(_path, _data) && ok ? kOk : kCannotWrite;
}

} // End of anonymous namespace

struct FileFlexSession {
	Common::Array<Table *> tables;	// by their ID, from 1 on
	uint current;
	int indexes;
	bool seeking;	// Skipping goes to the next record with the text of the last search
	Common::String seekText;

	FileFlexSession() : tables(kMaxTables + 1), current(0), indexes(0), seeking(false) {}
	~FileFlexSession() { closeAll(); }

	void closeAll() {
		for (Table *&table : tables) {
			delete table;
			table = nullptr;
		}
		current = 0;
		indexes = 0;
	}

	Common::String call(const Common::Array<Common::String> &args);

private:
	int callCommand(int command, const Common::Array<Common::String> &args, Common::String &text, bool &isText);
	int use(const Common::Array<Common::String> &args);
	int useIndex(const Common::Array<Common::String> &args);
	int skip(int number);
	int getField(bool memo, const Common::Array<Common::String> &args, Common::String &text);
	int getRecord(const Common::Array<Common::String> &args, Common::String &text, bool &isText);
	int writeRecord(const Common::Array<Common::String> &args);
};

static FileFlexSession *s_session = nullptr;

// The texts of the tables have the encoding of the movie, and encrypted ones any bytes
static Common::String toLingo(const Common::String &bytes) {
	return bytes.decode(g_director->getPlatformEncoding()).encode(Common::kUtf8);
}

static Common::String fromLingo(const Common::String &text) {
	return text.decode(Common::kUtf8).encode(g_director->getPlatformEncoding());
}

static bool isNumber(const Common::String &text) {
	for (uint i = 0; i < text.size(); i++) {
		if (!Common::isDigit(text[i]) && text[i] != '.' && text[i] != '-')
			return false;
	}
	return true;
}

static bool hasLetter(const Common::String &text, char letter) {
	return text.contains(letter) || text.contains((char)(letter + 'a' - 'A'));
}

static bool isInList(const Common::String &list, const Common::String &name) {
	return ("," + list + ",").contains("," + name + ",");
}

static Common::String padLines(const Common::String &text, int width, char character, bool right) {
	Common::String result;
	size_t start = 0;
	while (true) {
		const size_t end = text.findFirstOf('\r', start);
		const Common::String line = text.substr(start, end == Common::String::npos ? end : end - start);
		const Common::String padding = repeatChar(character, MIN<int>(width - (int)line.size(), 0x7FFF));
		result += right ? padding + line : line + padding;
		if (end == Common::String::npos)
			return result;

		result += '\r';
		start = end + 1;
	}
}

int FileFlexSession::use(const Common::Array<Common::String> &args) {
	if (args.size() > 2 && args[2].size() <= 2)
		return kBadFolder;

	uint id = 1;
	while (id <= kMaxTables && tables[id])
		id++;
	Table *table = id <= kMaxTables ? new Table() : nullptr;
	if (!table || !table->open(toLingo(args.size() > 2 ? args[2] + args[1] : args[1]))) {
		delete table;
		return kCannotOpen;
	}

	tables[id] = table;
	current = id;

	return id;
}

int FileFlexSession::useIndex(const Common::Array<Common::String> &args) {
	if (args.size() > 2 && args[2].size() <= 2)
		return kBadFolder;
	if (!tables[current]->openIndex(toLingo(args.size() > 2 ? args[2] + args[1] : args[1])))
		return kCannotOpen;
	return ++indexes;
}

int FileFlexSession::skip(int number) {
	if (!number)
		return kNoRecord;

	Table *table = tables[current];
	if (!seeking)
		return table->skip(number);
	if (number < 0)
		return kCannotSkip;

	for (int i = 0; i < number; i++) {
		if (const int result = table->seekNext(seekText))
			return result;
	}

	return kOk;
}

int FileFlexSession::getField(bool memo, const Common::Array<Common::String> &args, Common::String &text) {
	const Table *table = tables[current];
	if (!table->getRecordNumber())
		return memo ? kNoRecord : kBadArgument;

	const Field *field = table->findField(args[1]);
	if (!field)
		return kUnknownField;
	if (memo && field->type != 'M')
		return kNoMemo;

	text = memo ? table->getMemo(*field) : table->getTrimmed(*field);
	if (args.size() <= 2)
		return kOk;

	return args.size() > 3 && hasLetter(args[2].substr(0, 1), 'D') ? encrypt(text, args[3], true) : kBadArgument;
}

int FileFlexSession::getRecord(const Common::Array<Common::String> &args, Common::String &text, bool &isText) {
	const Table *table = tables[current];
	if (!table->getRecordNumber())
		return kNoRecord;

	const bool globals = hasLetter(args[1], 'G');
	const bool decrypt = hasLetter(args[1], 'D');
	if (decrypt && (!globals || args.size() < 4))
		return globals ? kBadArgument : kNoContainer;
	if (!globals)
		text = Common::String::format("%d\r%s\r", table->getRecordNumber(), table->isDeleted() ? "Y" : "N");

	for (const Field &field : table->getFields()) {
		const bool memo = field.type == 'M';
		if (!globals) {
			text += field.name + "," + field.type + (memo ? Common::String() : "," + table->getTrimmed(field)) + "\r";
			continue;
		}

		Common::String value = memo ? table->getMemo(field) : table->getTrimmed(field);
		if (decrypt && isInList(args[2], field.name)) {
			if (const int result = encrypt(value, args[3], true))
				return result;
		}

		g_lingo->_globalvars[field.name] = toLingo(value);
	}

	isText = !globals;

	return kOk;
}

int FileFlexSession::writeRecord(const Common::Array<Common::String> &args) {
	Table *table = tables[current];
	const bool globals = hasLetter(args[1], 'G');
	if (!isNumber(args[2]) || (!globals && args.size() < 4))
		return kBadArgument;
	if (table->getRecordNumber() <= 0 && table->getCount())
		return kNoRecord;
	if (hasLetter(args[1], 'E'))
		warning("STUB: FileFlex: Encryption in writeRec");

	const int record = atoi(args[2].c_str());
	if (record > table->getCount() + 1)
		return kBadArgument;
	if (const int result = record > table->getCount() ? table->append() : table->go(record))
		return result;

	if (globals) {
		for (const Field &field : table->getFields()) {
			Datum value = g_lingo->_globalvars.getValOrDefault(field.name);
			const Common::String text = value.type == VOID ? Common::String() : fromLingo(value.asString());
			if (field.type != 'M')
				table->setText(field, text);
			else if (text != table->getMemo(field))
				warning("STUB: FileFlex: Writing the memo %s", field.name.c_str());
		}
	} else {
		// A field in each line: its name, a comma and the value
		size_t start = 0;
		while (start < args[3].size()) {
			const size_t end = MIN<size_t>(args[3].findFirstOf("\r\n", start), args[3].size());
			const size_t comma = args[3].findFirstOf(',', start);
			if (comma == Common::String::npos)
				break;

			const Field *field = table->findField(args[3].substr(start, MIN<size_t>(comma - start, kNameLength)));
			if (!field)
				return kUnknownField;

			if (field->type == 'M')
				warning("STUB: FileFlex: Writing the memo %s", field->name.c_str());
			else if (comma < end)
				table->setText(*field, args[3].substr(comma + 1, end - comma - 1));

			start = end + 1;
		}
	}

	return table->write();
}

int FileFlexSession::callCommand(int command, const Common::Array<Common::String> &args, Common::String &text, bool &isText) {
	static const struct {
		int command;
		uint args;		// with the command itself
		bool number;	// The first argument is one
		bool table;		// A table must be in use
	} commands[] = {
		{ 1,	1, false, false },
		{ 2,	1, false, false },
		{ 3,	2, false, false },
		{ 4,	2, true,  false },
		{ 5,	2, true,  false },
		{ 6,	1, false, false },
		{ 7,	2, false, true },
		{ 9,	2, false, true },
		{ 10,	2, true,  true },
		{ 11,	1, false, true },
		{ 12,	1, false, true },
		{ 13,	2, false, true },
		{ 14,	2, true,  true },
		{ 19,	1, false, true },
		{ 21,	1, false, true },
		{ 24,	2, false, true },
		{ 26,	2, false, true },
		{ 28,	2, false, true },
		{ 29,	1, false, true },
		{ 30,	3, false, true },
		{ 35,	2, false, true },
		{ 38,	3, false, false },
		{ 39,	3, false, false },
		{ 49,	2, false, false },
		{ 50,	2, false, false },
		{ 91,	1, false, false },
		{ 98,	5, false, false }
	};

	uint i = 0;
	while (i < ARRAYSIZE(commands) && commands[i].command != command)
		i++;
	if (i == ARRAYSIZE(commands)) {
		warning("STUB: FileFlex: Command %s", args.empty() ? "without a number" : args[0].c_str());
		return kBadArgument;
	}

	if (args.size() < commands[i].args || (commands[i].number && !isNumber(args[1])))
		return kBadArgument;
	if (commands[i].table && !tables[current])
		return kNoTable;

	Table *table = tables[current];
	const int number = commands[i].number ? atoi(args[1].c_str()) : 0;
	switch (command) {
	case 1:
		return kOk;

	case 2:
	case 6:
		closeAll();
		seeking = seeking && command == 6;
		return kOk;

	case 3:
		return use(args);

	case 4:
	case 5:
		if (number < 1 || number > (int)kMaxTables || !tables[number])
			return kNoTable;

		if (command == 5) {
			current = number;
		} else {
			delete tables[number];
			tables[number] = nullptr;
		}

		return kOk;

	case 7:
		return useIndex(args);

	case 9:
		if (args[1].empty()) {
			table->selectNoTag();
			seeking = false;
			return kOk;
		}

		return table->selectTag(args[1]) ? kOk : kUnknownTag;

	case 10:
		return table->go(number);

	case 11:
		return table->goFirst();

	case 12:
		return table->goLast();

	case 13: {
		const int result = table->seek(args[1]);
		seekText = args[1];
		seeking = seeking || result >= 0;
		return result;
	}

	case 14:
		return skip(number);

	case 19:
		return table->getCount();

	case 21:
		return table->getRecordNumber() ? table->getRecordNumber() : kNoRecordNumber;

	case 24:
	case 26:
		isText = true;
		return getField(command == 24, args, text);

	case 28:
		return getRecord(args, text, isText);

	case 29:
		text = Common::String::format("%d\r", table->getFields().size());
		for (const Field &field : table->getFields())
			text += Common::String::format("%s,%c,%d,%d\r", field.name.c_str(), field.type, field.length, field.decimals);
		g_lingo->_globalvars["gDBErrorFlag"] = Common::String("0");
		isText = true;
		return kOk;

	case 30:
		return writeRecord(args);

	case 35:
		return Common::find_if(args[1].begin(), args[1].end(), [](char c) { return c != ' '; }) == args[1].end() ? (int)kOk : table->query(args[1]);

	case 38:
	case 39:
		text = args[1];
		isText = true;
		return encrypt(text, args[2], command == 39);

	case 49:
	case 50:
		// shortcut: the tables in the globals gDBWorldUpper and gDBWorldLower are not used, no title sets them
		text = changeCase(args[1], command == 49);
		isText = true;
		return kOk;

	case 91:
		return kNoTable;	// Relations are not done, so none is open

	default:
		if (!isNumber(args[2]) || args[3].empty() || (!hasLetter(args[4].substr(0, 1), 'L') && !hasLetter(args[4].substr(0, 1), 'R')))
			return kBadArgument;

		text = padLines(args[1], atoi(args[2].c_str()), args[3][0], hasLetter(args[4].substr(0, 1), 'R'));
		isText = true;
		return kOk;
	}
}

Common::String FileFlexSession::call(const Common::Array<Common::String> &args) {
	Common::String text;
	bool isText = false;
	const int result = callCommand(args.empty() ? -1 : atoi(args[0].c_str()), args, text, isText);
	if (isText && result >= 0)
		return toLingo(text);

	text = Common::String::format("%d", result);
	g_lingo->_globalvars["gDBErrorFlag"] = text;
	return text;
}

FileFlexXtraObject::FileFlexXtraObject(ObjectType ObjectType) :Object<FileFlexXtraObject>("FileFlex") {
	_objType = ObjectType;
}

bool FileFlexXtraObject::hasProp(const Common::String &propName) {
	return (propName == "name");
}

Datum FileFlexXtraObject::getProp(const Common::String &propName) {
	if (propName == "name")
		return Datum(FileFlexXtra::xlibName);
	warning("FileFlexXtra::getProp: unknown property '%s'", propName.c_str());
	return Datum();
}

void FileFlexXtra::open(ObjectType type, const Common::Path &path) {
	FileFlexXtraObject::initMethods(xlibMethods);
	FileFlexXtraObject *xobj = new FileFlexXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}

	g_lingo->exposeXObject(xlibName, xobj);
	g_lingo->initBuiltIns(xlibBuiltins);
	if (!s_session)
		s_session = new FileFlexSession();
}

void FileFlexXtra::close(ObjectType type) {
	FileFlexXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();
	delete s_session;
	s_session = nullptr;
}

void FileFlexXtra::m_new(int nargs) {
	g_lingo->printSTUBWithArglist("FileFlexXtra::m_new", nargs);
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

XOBJSTUB(FileFlexXtra::m_forget, 0)
XOBJSTUB(FileFlexXtra::m_getv, 0)
XOBJSTUB(FileFlexXtra::m_setv, 0)

void FileFlexXtra::m_FileFlex(int nargs) {
	Common::Array<Common::String> args(nargs);
	for (int i = nargs - 1; i >= 0; i--)
		args[i] = fromLingo(g_lingo->pop().asString());
	const Common::String result = s_session->call(args);
	debugC(3, kDebugXObj, "FileFlex(%s%s%s) -> '%s'", args.empty() ? "" : args[0].c_str(), args.size() > 1 ? ", " : "", args.size() > 1 ? toLingo(args[1]).c_str() : "", result.c_str());
	g_lingo->push(result);
}

} // End of namespace Director
