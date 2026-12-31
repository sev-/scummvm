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
#include "common/archive.h"
#include "common/array.h"
#include "common/compression/deflate.h"
#include "common/compression/wise.h"
#include "common/crc.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/hashmap.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/substream.h"

namespace Common {

/**
 * Behind the setup program there are a header, the setup script, libraries of the setup
 * program and the files. All but the header are packed with deflate and followed by the
 * CRC-32 of the unpacked data.
 *
 * The header and the commands of the script are different in every version, but the
 * script always has the same information about a file. So this looks for the first packed
 * data, for the files in the script, and for the position where their data starts.
 */
class WiseArchive : public Archive {
public:
	WiseArchive(SeekableReadStream *stream) : _stream(stream), _start(0) {}

	bool load();

	bool hasFile(const Path &path) const override { return _files.contains(path); }
	int listMembers(ArchiveMemberList &list) const override;
	const ArchiveMemberPtr getMember(const Path &path) const override;
	SeekableReadStream *createReadStreamForMember(const Path &path) const override;

private:
	struct FileEntry {
		uint32 start, end, size;
		String name;

		uint32 packedSize() const { return end - start; }
	};

	static const uint kCRCSize = 4;

	static bool unpackNext(const Array<byte> &data, uint32 &pos, Array<byte> &unpacked);
	bool readScript(const Array<byte> &script);
	bool isStart(uint32 start) const;
	SeekableReadStream *readFile(uint32 start, const FileEntry &file) const;

	ScopedPtr<SeekableReadStream> _stream;
	uint32 _start;
	Array<FileEntry> _entries;

	typedef HashMap<Path, uint, Path::IgnoreCase_Hash, Path::IgnoreCase_EqualTo> FileMap;
	FileMap _files;
};

/** Unpack data of an unknown size. On success the position is behind its checksum. */
bool WiseArchive::unpackNext(const Array<byte> &data, uint32 &pos, Array<byte> &unpacked) {
	unpacked.clear();
	if (pos >= data.size())
		return false;

	ScopedPtr<SeekableReadStream> stream(wrapDeflateReadStream(new MemoryReadStream(&data[pos], data.size() - pos)));
	while (!stream->eos() && !stream->err()) {
		byte buffer[4096];
		const uint32 count = stream->read(buffer, sizeof(buffer));
		unpacked.push_back(Array<byte>(buffer, count));
	}

	if (stream->err() || unpacked.empty())
		return false;

	// The size of the packed data is not known either, but it is followed by the checksum
	const uint32 crc = CRC32().crcFast(unpacked.data(), unpacked.size());
	const uint32 end = MIN<uint32>(data.size() - pos, unpacked.size() + unpacked.size() / 1000 + 512);
	for (uint32 i = unpacked.size() / 1032; i + kCRCSize <= end; i++) {
		if (READ_LE_UINT32(&data[pos + i]) == crc) {
			pos += i + kCRCSize;
			return true;
		}
	}

	return false;
}

static bool isVariable(const byte *text) {
	return !strncmp((const char *)text, "%MAINDIR%", 9) || !strncmp((const char *)text, "%INST%", 6);
}

/** Find the files in the script. It returns if this is a script. */
bool WiseArchive::readScript(const Array<byte> &script) {
	// Command 0, flags, start, end, date, time and size. Newer versions have 20 unknown bytes
	// and the checksum before the name
	const uint kShortEntrySize = 19, kLongEntrySize = 43;

	bool isScript = false;
	for (uint i = 0; i + kShortEntrySize < script.size(); i++) {
		isScript = isScript || isVariable(&script[i]);
		if (script[i] != 0)
			continue;

		FileEntry file;
		file.start = READ_LE_UINT32(&script[i + 3]);
		file.end = READ_LE_UINT32(&script[i + 7]);
		file.size = READ_LE_UINT32(&script[i + 15]);
		if (file.end > _stream->size() || file.start >= file.end || file.packedSize() <= kCRCSize || !file.size || file.size / 1032 > file.packedSize())
			continue;

		uint name = i + kShortEntrySize;
		if (script[name] != '%')
			name = i + kLongEntrySize;
		if (name >= script.size() || script[name] != '%')
			continue;

		uint end = name;
		while (end < script.size() && script[end] >= 32)
			end++;
		if (end == script.size() || script[end] != 0)
			continue;

		file.name = String((const char *)&script[name], end - name);
		if (!file.name.contains('\\'))
			continue;

		_entries.push_back(file);
		isScript = isScript || isVariable(&script[name]);

		// There can be zeros within the entry, too
		i = end - 1;
	}

	return isScript;
}

/** Try the smallest files, some entries can be something else. */
bool WiseArchive::isStart(uint32 start) const {
	Array<FileEntry> files(_entries);
	sort(files.begin(), files.end(), [](const FileEntry &a, const FileEntry &b) { return a.packedSize() < b.packedSize(); });
	files.resize(MIN<uint>(files.size(), 5));

	uint count = 0;
	for (const FileEntry &file : files) {
		ScopedPtr<SeekableReadStream> data(readFile(start, file));
		if (data)
			count++;
	}

	return count > 0 && count * 2 >= files.size();
}

bool WiseArchive::load() {
	// The setup program is small, and the files start soon after it
	const uint32 kMinProgramSize = 256, kMaxProgramSize = 64 * 1024, kMaxStart = 4 * 1024 * 1024;
	const uint kMinScriptSize = 500, kMaxParts = 16;

	if (_stream->size() > 0x7fffffff || _stream->readUint16BE() != MKTAG16('M', 'Z'))
		return false;
	Array<byte> data(MIN<int64>(_stream->size(), kMaxStart));
	_stream->seek(0);
	if (_stream->read(data.data(), data.size()) != data.size())
		return false;

	uint32 pos = 0;
	Array<byte> part;
	for (uint32 i = kMinProgramSize; i < kMaxProgramSize && i < data.size() && !pos; i++) {
		// A block with own Huffman codes, but not more than possible
		if ((data[i] & 6) != 4 || (data[i] >> 3) > 29)
			continue;

		uint32 end = i;
		if (unpackNext(data, end, part) && part.size() >= kMinScriptSize)
			pos = end;
	}

	if (!pos)
		return false;

	// Newer versions have a picture before the script
	bool isScript = readScript(part);
	for (uint i = 0; i < kMaxParts && !_start; i++) {
		if (!_entries.empty() && isStart(pos))
			_start = pos;
		else if (!unpackNext(data, pos, part))
			break;
		else if (!isScript)
			isScript = readScript(part);
	}

	if (!isScript)
		return false;

	if (!_start) {
		warning("WiseArchive: The installer has no files itself, they are next to it");
		return true;
	}

	for (uint i = 0; i < _entries.size(); i++) {
		String name = _entries[i].name;
		if (name.hasPrefixIgnoreCase("%MAINDIR%\\"))
			name = name.substr(10);

		// No percent signs, dumped folders would get encoded names
		String plainName;
		for (const char c : name) {
			if (c != '%')
				plainName += c;
		}

		// There can be several files with the same path, for different systems
		const Path original(plainName.decode(kWindows1252).encode(kUtf8), '\\');
		Path path = original;
		for (int j = 2; _files.contains(path); j++)
			path = original.append(String::format("-%d", j));
		_files[path] = i;
	}

	debug(1, "Wise archive with %u files at %u", _files.size(), _start);

	return true;
}

int WiseArchive::listMembers(ArchiveMemberList &list) const {
	for (const auto &file : _files)
		list.push_back(getMember(file._key));
	return _files.size();
}

const ArchiveMemberPtr WiseArchive::getMember(const Path &path) const {
	return ArchiveMemberPtr(new GenericArchiveMember(path, *this));
}

SeekableReadStream *WiseArchive::readFile(uint32 start, const FileEntry &file) const {
	const int64 crcPos = (int64)start + file.end - kCRCSize;
	if (crcPos + kCRCSize > _stream->size())
		return nullptr;

	ScopedPtr<SeekableReadStream> packed(wrapDeflateReadStream(new SeekableSubReadStream(_stream.get(), start + file.start, crcPos)));
	byte *data = (byte *)malloc(file.size);
	if (!data)
		return nullptr;

	ScopedPtr<SeekableReadStream> result(new MemoryReadStream(data, file.size, DisposeAfterUse::YES));
	const uint32 size = packed->read(data, file.size);
	_stream->seek(crcPos);
	if (size != file.size || CRC32().crcFast(data, size) != _stream->readUint32LE())
		return nullptr;

	return result.release();
}

SeekableReadStream *WiseArchive::createReadStreamForMember(const Path &path) const {
	const FileMap::const_iterator it = _files.find(path);
	if (it == _files.end())
		return nullptr;

	SeekableReadStream *file = readFile(_start, _entries[it->_value]);
	if (!file)
		warning("WiseArchive: The file %s is damaged", path.toString().c_str());
	return file;
}

Archive *createWiseArchive(SeekableReadStream *stream) {
	ScopedPtr<WiseArchive> archive(new WiseArchive(stream));
	return archive->load() ? archive.release() : nullptr;
}

} // End of namespace Common
