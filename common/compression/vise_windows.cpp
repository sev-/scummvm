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

#include "common/archive.h"
#include "common/array.h"
#include "common/compression/deflate.h"
#include "common/compression/vise.h"
#include "common/crc.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/hashmap.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/stream.h"

namespace Common {

/**
 * Installer VISE for Windows. The archive is part of the setup program, whose
 * version decides about the layout of the entries: there is no number for it.
 */
class WindowsVISEArchive : public MemcachingCaseInsensitiveArchive {
public:
	WindowsVISEArchive(SeekableReadStream *stream) : _stream(stream), _start(0) {}

	bool load();

	bool hasFile(const Path &path) const override { return _files.contains(path); }
	int listMembers(ArchiveMemberList &list) const override;
	const ArchiveMemberPtr getMember(const Path &path) const override;
	SharedArchiveContents readContentsForPath(const Path &translatedPath) const override;

private:
	// In the order of their release
	enum Layout {
		kLayoutWithPaths,
		kLayoutWithVariables,
		kLayoutWithLongFlags,
		kLayoutCount
	};

	enum EntryType {
		kEntryFolder = 1,
		kEntryFile = 2,
		kEntrySite = 15,
		kEntryLast = 38
	};

	struct FileEntry {
		uint32 size, packedSize, offset, crc;
	};

	struct Entry {
		uint32 type, id, parent, disk;
		String name;
		FileEntry file;
	};

	// Everything read after the end is zero
	class Reader {
	public:
		Reader(const Array<byte> &data) : _data(data), _pos(0), _failed(false) {}

		uint32 pos() const { return _pos; }
		void seek(uint32 pos) { _pos = pos; _failed = pos > _data.size(); }
		bool hasFailed() const { return _failed; }

		void skip(uint32 count) {
			if (_failed || count > _data.size() - _pos)
				_failed = true;
			else
				_pos += count;
		}
		byte readByte() {
			skip(1);
			return _failed ? 0 : _data[_pos - 1];
		}
		uint16 readUint16() {
			skip(2);
			return _failed ? 0 : READ_LE_UINT16(&_data[_pos - 2]);
		}
		uint32 readUint32() {
			skip(4);
			return _failed ? 0 : READ_LE_UINT32(&_data[_pos - 4]);
		}
		void skipString() { skip(readUint16()); }
		String readString() {
			const uint16 length = readUint16();
			skip(length);
			return _failed || !length ? String() : String((const char *)&_data[_pos - length], length);
		}
		// Other languages can follow
		String readTranslatedString() {
			const String text = readString();
			for (uint i = readUint16(); i > 0 && !_failed; i--) {
				skip(2);
				skipString();
			}
			return text;
		}

	private:
		const Array<byte> &_data;
		uint32 _pos;
		bool _failed;
	};

	static bool skipToSetupTypes(Reader &reader, Layout layout);
	static bool skipSetupTypes(Reader &reader, Layout layout);
	static bool readHeader(Reader &reader, Layout layout, Entry &entry);
	static bool readEntry(Reader &reader, Layout layout, Entry &entry);
	bool readCatalog(const Array<byte> &data, Layout layout);

	ScopedPtr<SeekableReadStream> _stream;
	uint32 _start;

	typedef HashMap<Path, FileEntry, Path::IgnoreCase_Hash, Path::IgnoreCase_EqualTo> FileMap;
	FileMap _files;
};

bool WindowsVISEArchive::load() {
	// The archive is a section of the program, or behind all of them
	const uint32 kMaxStart = 1024 * 1024, kMaxCatalogEnd = 32 * 1024 * 1024;

	if (_stream->readUint16BE() != MKTAG16('M', 'Z'))
		return false;

	Array<byte> program(MIN<int64>(_stream->size(), kMaxStart));
	_stream->seek(0);
	if (_stream->read(program.data(), program.size()) != program.size())
		return false;

	for (_start = 0; _start + 16 <= program.size(); _start += 8) {
		if (READ_BE_UINT32(&program[_start]) != MKTAG('E', 'S', 'I', 'V') || READ_LE_UINT32(&program[_start + 8]) != 1)
			continue;

		Array<byte> data(MIN<int64>(_stream->size() - _start, kMaxCatalogEnd));
		_stream->seek(_start);
		if (_stream->read(data.data(), data.size()) != data.size())
			return false;

		for (int layout = 0; layout < kLayoutCount; layout++) {
			_files.clear();
			if (readCatalog(data, (Layout)layout)) {
				debug(1, "Installer VISE for Windows at %u, layout %d, %u files", _start, layout, _files.size());
				return true;
			}
		}
	}

	return false;
}

bool WindowsVISEArchive::skipToSetupTypes(Reader &reader, Layout layout) {
	// Signature, date, version and an unknown number, then two encoded names
	reader.skip(16);
	reader.skip(reader.readByte());
	while (reader.readByte()) {}

	// The files of the setup program, before the choice of the language and after it
	for (int part = 0; part < 2; part++) {
		if (part == 1) {
			// A password, and an unknown block
			if (reader.readByte() || reader.readByte())
				return false;

			// Languages
			reader.skip(2);
			reader.skipString();
			reader.skipString();
			reader.skip(2);
			reader.skipString();
			reader.skipString();

			for (uint i = reader.readUint16(); i > 0 && !reader.hasFailed(); i--) {
				reader.skip(2);
				reader.skipString();
				reader.skipString();
			}

			// Settings
			reader.skip(reader.readUint32());

			if (layout != kLayoutWithPaths) {
				reader.skip(1);

				for (uint32 i = reader.readUint32(); i > 0 && !reader.hasFailed(); i--) {
					Entry site;
					if (reader.readUint32() != kEntrySite || !readHeader(reader, layout, site))
						return false;

					reader.skipString();
					reader.skip(14);
				}

				for (uint32 i = reader.readUint32(); i > 0 && !reader.hasFailed(); i--) {
					// Variables
					reader.skipString();
					reader.skipString();
				}
			}

			// Servers and the folders on them
			for (uint32 i = reader.readUint32(); i > 0 && !reader.hasFailed(); i--) {
				reader.skip(16);
				reader.skipString();
				reader.skipString();
			}

			for (uint32 i = reader.readUint32(); i > 0 && !reader.hasFailed(); i--) {
				reader.skip(16);
				for (int j = 0; j < 5; j++)
					reader.skipString();
				reader.skip(2);
			}
		}

		const uint count = part == 1 && layout == kLayoutWithPaths ? reader.readByte() : reader.readUint16();
		for (uint i = 0; i < count && !reader.hasFailed(); i++) {
			reader.skip(reader.readByte());
			reader.skip(12);
			reader.skip(reader.readUint32());
		}
	}

	return !reader.hasFailed();
}

bool WindowsVISEArchive::skipSetupTypes(Reader &reader, Layout layout) {
	const uint count = reader.readUint16();
	for (uint i = 0; i < count && !reader.hasFailed(); i++) {
		reader.readTranslatedString();
		reader.readTranslatedString();
		reader.skip(1);
		reader.readTranslatedString();
		reader.skip(layout == kLayoutWithLongFlags ? 69 : 68);
		for (uint j = reader.readUint16(); j > 0 && !reader.hasFailed(); j--)
			reader.skip(5);

		reader.skip(1);
		if (layout == kLayoutWithLongFlags) {
			reader.skip(1);
			reader.skipString();
		}
	}

	return count > 0 && !reader.hasFailed();
}

bool WindowsVISEArchive::readHeader(Reader &reader, Layout layout, Entry &entry) {
	entry.id = reader.readUint32();
	entry.parent = reader.readUint32();
	const bool isFirstFlagValid = reader.readByte() <= 1;
	reader.skip(layout == kLayoutWithLongFlags ? 19 : 18);
	for (uint i = reader.readUint16(); i > 0 && !reader.hasFailed(); i--)
		reader.skip(5);
	const bool isSecondFlagValid = reader.readByte() <= 1;

	// Two lists of conditions
	for (int list = 0; list < 2; list++) {
		for (uint i = reader.readUint16(); i > 0 && !reader.hasFailed(); i--) {
			reader.skipString();
			reader.skip(4);
			reader.skipString();
			reader.skipString();
		}
	}

	// The setup types and languages it belongs to
	reader.skip(65);

	return isFirstFlagValid && isSecondFlagValid && entry.id < 0x100000 && entry.parent < 0x100000 && !reader.hasFailed();
}

bool WindowsVISEArchive::readEntry(Reader &reader, Layout layout, Entry &entry) {
	entry.type = reader.readUint32();
	if (entry.type < 1 || entry.type > kEntryLast || !readHeader(reader, layout, entry))
		return false;
	if (entry.type != kEntryFolder && entry.type != kEntryFile)
		return true;

	entry.name = reader.readTranslatedString();
	reader.skipString();
	if (layout == kLayoutWithPaths)
		reader.skipString();

	if (entry.type == kEntryFolder) {
		reader.skip(9);
		reader.skipString();
		reader.skip(3);
		reader.skipString();
		reader.skip(4);
	} else {
		entry.file.size = reader.readUint32();
		entry.file.packedSize = reader.readUint32();
		entry.disk = reader.readUint32();
		entry.file.offset = reader.readUint32();

		// Attributes, three dates, the date for DOS, the kind of the folder
		reader.skip(37);
		reader.skipString();

		// Rules for replacing older versions
		reader.skip(14);
		entry.file.crc = reader.readUint32();
		reader.skip(8);
		const byte source = reader.readByte();
		reader.skipString();
		reader.skip(source == 4 ? 26 : 10);
	}

	if (layout == kLayoutWithLongFlags)
		reader.skip(1);

	for (uint i = 0; i < entry.name.size(); i++) {
		if ((byte)entry.name[i] < 32)
			return false;
	}
	return !entry.name.empty() && !reader.hasFailed();
}

bool WindowsVISEArchive::readCatalog(const Array<byte> &data, Layout layout) {
	Reader reader(data);
	if (!skipToSetupTypes(reader, layout) || !skipSetupTypes(reader, layout))
		return false;

	const uint32 count = reader.readUint32();
	HashMap<uint32, Path> folders;
	Array<Path> paths;
	Array<FileEntry> files;
	uint fileCount = 0;

	for (uint32 i = 0; i < count; i++) {
		uint32 start = reader.pos();
		Entry entry;
		while (!readEntry(reader, layout, entry)) {
			// The length of the other entries, like registry keys and links, is not known, so look for the next one
			if (i == 0 || ++start >= data.size())
				return false;

			reader.seek(start);
		}

		if (entry.type != kEntryFolder && entry.type != kEntryFile)
			continue;

		const Path path = folders.getValOrDefault(entry.parent).appendComponent(entry.name.decode(kWindows1252).encode(kUtf8));
		if (entry.type == kEntryFolder) {
			folders[entry.id] = path;
			continue;
		}

		fileCount++;
		if (entry.disk == 1) {
			paths.push_back(path);
			files.push_back(entry.file);
		}
	}

	if (count == 0)
		return false;

	const uint32 size = _stream->size() - _start;
	for (uint i = 0; i < files.size(); i++) {
		// Deflate packs 258 bytes into two bits at best
		const FileEntry &file = files[i];
		if (file.offset < reader.pos() || file.offset > size || file.packedSize > size - file.offset || file.size / 1032 > file.packedSize)
			continue;

		// There can be several files with the same path, for different systems
		Path path = paths[i];
		for (int j = 2; _files.contains(path); j++)
			path = paths[i].append(String::format("-%d", j));
		_files[path] = file;
	}

	if (_files.size() < fileCount)
		warning("WindowsVISEArchive: %u of %u files are not in the installer, but next to it or on a server", fileCount - _files.size(), fileCount);

	return true;
}

int WindowsVISEArchive::listMembers(ArchiveMemberList &list) const {
	for (const auto &file : _files)
		list.push_back(getMember(file._key));
	return _files.size();
}

const ArchiveMemberPtr WindowsVISEArchive::getMember(const Path &path) const {
	return ArchiveMemberPtr(new GenericArchiveMember(path, *this));
}

SharedArchiveContents WindowsVISEArchive::readContentsForPath(const Path &path) const {
	const FileMap::const_iterator it = _files.find(path);
	if (it == _files.end())
		return SharedArchiveContents();

	const FileEntry &file = it->_value;
	if (!file.size)
		return SharedArchiveContents(nullptr, 0);

	// The bytes of every word are swapped
	Array<byte> packed(file.packedSize + (file.packedSize & 1));
	_stream->seek(_start + file.offset);
	const bool isComplete = _stream->read(packed.data(), file.packedSize) == file.packedSize;
	for (uint i = 0; i < packed.size(); i += 2)
		SWAP(packed[i], packed[i + 1]);

	ScopedPtr<byte, ArrayDeleter<byte> > data(new byte[file.size]);
	uint size = file.size;
	if (!isComplete || !inflateVISE(data.get(), &size, packed.data(), packed.size())
			|| size != file.size || CRC32().crcFast(data.get(), size) != file.crc) {
		warning("WindowsVISEArchive: The file %s is damaged", path.toString().c_str());
		return SharedArchiveContents();
	}

	return SharedArchiveContents(data.release(), file.size);
}

Archive *createWindowsVISEArchive(SeekableReadStream *stream) {
	ScopedPtr<WindowsVISEArchive> archive(new WindowsVISEArchive(stream));
	return archive->load() ? archive.release() : nullptr;
}

} // End of namespace Common
