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
#include "common/compression/dcl.h"
#include "common/compression/pcinstall.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/hashmap.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/substream.h"

namespace Common {

/**
 * The archive is at the end of the setup program: a chain of files, and a trailer with
 * the positions of the first and the last one. Nearly all files are packed with the Data
 * Compression Library, and have the original name in a header of their own. The setup
 * script, which is not packed, tells their folders.
 */
class PCInstallArchive : public Archive {
public:
	PCInstallArchive(SeekableReadStream *stream) : _stream(stream) {}

	bool load();

	bool hasFile(const Path &path) const override { return _files.contains(path); }
	int listMembers(ArchiveMemberList &list) const override;
	const ArchiveMemberPtr getMember(const Path &path) const override;
	SeekableReadStream *createReadStreamForMember(const Path &path) const override;

private:
	static const uint kHeaderSize = 276;
	static const uint kPackedHeaderSize = 226;

	struct FileEntry {
		uint32 offset, size;
		bool isPacked;
	};

	typedef HashMap<String, Path, IgnoreCase_Hash, IgnoreCase_EqualTo> FolderMap;

	String readName(uint size);
	void readScript(const FileEntry &file, FolderMap &folders);

	ScopedPtr<SeekableReadStream> _stream;

	typedef HashMap<Path, FileEntry, Path::IgnoreCase_Hash, Path::IgnoreCase_EqualTo> FileMap;
	FileMap _files;
};

String PCInstallArchive::readName(uint size) {
	const String name = _stream->readString(0, size);
	return name.contains('/') || name.contains('\\') ? String() : name;
}

// Lines like FILE: "media\objects\BANANA.040", overwrite=yes, with the name in the archive
void PCInstallArchive::readScript(const FileEntry &file, FolderMap &folders) {
	SeekableSubReadStream script(_stream.get(), file.offset, file.offset + file.size);
	while (!script.eos() && !script.err()) {
		String line = script.readLine();
		line.trim();
		const size_t start = line.findFirstOf('"');
		const size_t end = line.findFirstOf('"', start + 1);
		if (!line.hasPrefixIgnoreCase("FILE:") || start == String::npos || end == String::npos)
			continue;

		const Path target(line.substr(start + 1, end - start - 1), '\\');
		folders[target.baseName()] = target.getParent();
	}
}

bool PCInstallArchive::load() {
	static const char signature[] = "[20/20]";
	const uint kTrailerSize = 16;

	const int64 size = _stream->size();
	if (size < kTrailerSize || size > 0x7fffffff)
		return false;

	char trailer[sizeof(signature)];
	_stream->seek(size - kTrailerSize);
	if (_stream->read(trailer, sizeof(trailer)) != sizeof(trailer) || memcmp(trailer, signature, sizeof(trailer)))
		return false;

	Array<String> names;
	Array<FileEntry> files;
	FolderMap folders;
	uint32 pos = _stream->readUint32LE();
	while (pos) {
		if (pos > size - kHeaderSize - kTrailerSize)
			return false;

		_stream->seek(pos);
		const uint32 next = _stream->readUint32LE();

		// Attributes and date
		_stream->skip(12);
		FileEntry file;
		file.size = _stream->readUint32LE();
		file.offset = pos + kHeaderSize;
		file.isPacked = false;
		if ((next && next <= pos) || file.size > size - kTrailerSize - file.offset)
			return false;

		String name = readName(kHeaderSize - 20);

		if (file.size > kPackedHeaderSize + 2) {
			_stream->seek(file.offset + 194);
			const uint32 packedSize = _stream->readUint32LE();
			_stream->seek(file.offset + kPackedHeaderSize);
			const byte mode = _stream->readByte();
			const byte dictionary = _stream->readByte();
			file.isPacked = packedSize == file.size - kPackedHeaderSize && mode <= 1 && dictionary >= 4 && dictionary <= 6;
		}

		if (!file.isPacked && name.hasSuffixIgnoreCase(".cfg"))
			readScript(file, folders);
		names.push_back(name);
		files.push_back(file);
		pos = next;
	}

	for (uint i = 0; i < files.size(); i++) {
		FileEntry &file = files[i];
		String name = names[i];
		if (file.isPacked) {
			_stream->seek(file.offset + 58);
			const String original = readName(120);
			if (!original.empty())
				name = original;
			file.offset += kPackedHeaderSize;
			file.size -= kPackedHeaderSize;
		}

		if (!name.empty())
			_files[folders.getValOrDefault(names[i]).appendComponent(name)] = file;
	}

	debug(1, "PC-Install archive with %u files", _files.size());

	return !_files.empty();
}

int PCInstallArchive::listMembers(ArchiveMemberList &list) const {
	for (const auto &file : _files)
		list.push_back(getMember(file._key));
	return _files.size();
}

const ArchiveMemberPtr PCInstallArchive::getMember(const Path &path) const {
	return ArchiveMemberPtr(new GenericArchiveMember(path, *this));
}

SeekableReadStream *PCInstallArchive::createReadStreamForMember(const Path &path) const {
	const FileMap::const_iterator it = _files.find(path);
	if (it == _files.end())
		return nullptr;

	const FileEntry &file = it->_value;
	SeekableSubReadStream data(_stream.get(), file.offset, file.offset + file.size);
	return file.isPacked ? decompressDCL(&data) : data.readStream(file.size);
}

Archive *createPCInstallArchive(SeekableReadStream *stream) {
	ScopedPtr<PCInstallArchive> archive(new PCInstallArchive(stream));
	return archive->load() ? archive.release() : nullptr;
}

} // End of namespace Common
