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

#include "common/compression/vise.h"

#include "common/macresman.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/compression/deflate.h"

// Installer VISE archive loader.
//
// Supported versions:
//
// Macintosh:
//     Installer VISE 2.0.1, 2.0.2 (3.5 Lite)
//     Installer VISE 3.0.0 (3.6 Lite), 3.0.1, 3.0.7, 3.0.8
//
// Windows:
//     None

namespace Common {

class MacVISEArchive : public Common::Archive {
private:
	struct FileDesc {
		FileDesc();

		byte finderInfo[16];
		byte dates[8];	// Creation and modification
		uint32 compressedDataSize;
		uint32 uncompressedDataSize;
		uint32 compressedResSize;
		uint32 uncompressedResSize;
		uint32 positionInArchive;

		uint16 containingDirectory;
		uint16 part;

		// Small files are compressed together
		bool isInGroup;
		uint32 dataOffset;
		uint32 resOffset;

		Common::String name;
		Common::Path fullPath;
	};

	struct DirectoryDesc {
		uint16 containingDirectory;

		Common::String name;
		Common::Path fullPath;
	};

	class ArchiveMember : public Common::ArchiveMember {
	public:
		ArchiveMember(const MacVISEArchive *archive, const FileDesc *fileDesc);

		Common::SeekableReadStream *createReadStream() const override;
		Common::SeekableReadStream *createReadStreamForAltStream(Common::AltStreamType altStreamType) const override;
		Common::String getName() const override;
		Common::Path getPathInArchive() const override;
		Common::String getFileName() const override;
		bool isInMacArchive() const override;

	private:
		Common::SeekableReadStream *createReadStreamForDataStream(bool isResFork) const;

		const MacVISEArchive *_archive;
		const FileDesc *_fileDesc;
	};

public:
	explicit MacVISEArchive(const Common::Array<Common::SeekableReadStream *> &parts);
	~MacVISEArchive() override;

	bool loadCatalog();

	const FileDesc *getFileDesc(const Common::Path &path) const;

	bool hasFile(const Common::Path &path) const override;
	int listMembers(Common::ArchiveMemberList &list) const override;
	const Common::ArchiveMemberPtr getMember(const Common::Path &path) const override;
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &path) const override;
	Common::SeekableReadStream *createReadStreamForMemberAltStream(const Common::Path &path, Common::AltStreamType altStreamType) const override;
	char getPathSeparator() const override;

private:
	bool getFileDescIndex(const Common::Path &path, uint &outIndex) const;
	bool readCompressedData(uint part, uint32 position, byte *data, uint32 size) const;

	Common::Array<Common::SeekableReadStream *> _parts;
	uint32 _catalogPosition;
	Common::Array<FileDesc> _fileDescs;
	Common::Array<DirectoryDesc> _directoryDescs;
};

MacVISEArchive::ArchiveMember::ArchiveMember(const MacVISEArchive *archive, const FileDesc *fileDesc)
	: _archive(archive), _fileDesc(fileDesc) {
}

Common::SeekableReadStream *MacVISEArchive::ArchiveMember::createReadStream() const {
	return createReadStreamForDataStream(false);
}

static Common::SeekableReadStream *createReadStreamForBytes(const byte *data, uint32 size) {
	Common::MemoryWriteStreamDynamic copy(DisposeAfterUse::NO);
	copy.write(data, size);
	return new Common::MemoryReadStream(copy.getData(), size, DisposeAfterUse::YES);
}

Common::SeekableReadStream *MacVISEArchive::ArchiveMember::createReadStreamForAltStream(Common::AltStreamType altStreamType) const {
	if (altStreamType == AltStreamType::MacFinderInfo) {
		return createReadStreamForBytes(_fileDesc->finderInfo, sizeof(_fileDesc->finderInfo));
	}

	if (altStreamType == AltStreamType::MacDates)
		return createReadStreamForBytes(_fileDesc->dates, sizeof(_fileDesc->dates));

	if (altStreamType == AltStreamType::MacResourceFork)
		return createReadStreamForDataStream(true);

	return nullptr;
}

static void swapBytes(Common::Array<byte> &data) {
	for (uint i = 1; i < data.size(); i += 2)
		SWAP(data[i - 1], data[i]);
}

Common::SeekableReadStream *MacVISEArchive::ArchiveMember::createReadStreamForDataStream(bool isResFork) const {
	static const uint8 vl3DeobfuscationTable[] = {
		0x6a, 0xb7, 0x36, 0xec, 0x15, 0xd9, 0xc8, 0x73, 0xe8, 0x38, 0x9a, 0xdf, 0x21, 0x25, 0xd0, 0xcc,
		0xfd, 0xdc, 0x16, 0xd7, 0xe3, 0x43, 0x05, 0xc5, 0x8f, 0x48, 0xda, 0xf2, 0x3f, 0x10, 0x23, 0x6c,
		0x77, 0x7c, 0xf9, 0xa0, 0xa3, 0xe9, 0xed, 0x46, 0x8b, 0xd8, 0xac, 0x54, 0xce, 0x2d, 0x19, 0x5e,
		0x6d, 0x7d, 0x87, 0x5d, 0xfa, 0x5b, 0x9b, 0xe0, 0xc7, 0xee, 0x9f, 0x52, 0xa9, 0xb9, 0x0a, 0xd1,
		0xfe, 0x78, 0x76, 0x4a, 0x3d, 0x44, 0x5a, 0x96, 0x90, 0x1f, 0x26, 0x9d, 0x58, 0x1b, 0x8e, 0x57,
		0x59, 0xc3, 0x0b, 0x6b, 0xfc, 0x1d, 0xe6, 0xa2, 0x7f, 0x92, 0x4f, 0x40, 0xb4, 0x06, 0x72, 0x4d,
		0xf4, 0x34, 0xaa, 0xd2, 0x49, 0xad, 0xef, 0x22, 0x1a, 0xb5, 0xba, 0xbf, 0x29, 0x68, 0x89, 0x93,
		0x3e, 0x32, 0x04, 0xf5, 0xde, 0xe1, 0x6f, 0xfb, 0x67, 0xe4, 0x7e, 0x08, 0xaf, 0xf0, 0xab, 0x41,
		0x82, 0xea, 0x50, 0x0f, 0x2a, 0xc6, 0x35, 0xb3, 0xa8, 0xca, 0xe5, 0x4c, 0x45, 0x8a, 0x97, 0xae,
		0xd6, 0x66, 0x27, 0x53, 0xc9, 0x1c, 0x3c, 0x03, 0x99, 0xc1, 0x09, 0x2e, 0x69, 0x37, 0x8d, 0x2f,
		0x60, 0xc2, 0xa6, 0x18, 0x4e, 0x7a, 0xb8, 0xcf, 0xa7, 0x3a, 0x17, 0xd5, 0x9e, 0xf1, 0x84, 0x51,
		0x0d, 0xa4, 0x64, 0xc4, 0x1e, 0xb1, 0x30, 0x98, 0xbb, 0x79, 0x01, 0xf6, 0x62, 0x0e, 0xb2, 0x63,
		0x91, 0xcb, 0xff, 0x80, 0x71, 0xe7, 0xd4, 0x00, 0xdb, 0x75, 0x2c, 0xbd, 0x39, 0x33, 0x94, 0xbc,
		0x8c, 0x3b, 0xb6, 0x20, 0x85, 0x24, 0x88, 0x2b, 0x70, 0x83, 0x6e, 0x7b, 0x9c, 0xbe, 0x14, 0x47,
		0x65, 0x4b, 0x56, 0x81, 0xf8, 0x12, 0x11, 0x28, 0xeb, 0x55, 0x74, 0xa1, 0x31, 0xf7, 0xb0, 0x13,
		0x86, 0xdd, 0x5f, 0x42, 0xd3, 0x02, 0x61, 0x95, 0x0c, 0x5c, 0xa5, 0xcd, 0xc0, 0x07, 0xe2, 0xf3,
	};

	uint32 uncompressedSize = isResFork ? _fileDesc->uncompressedResSize : _fileDesc->uncompressedDataSize;
	uint32 compressedSize = isResFork ? _fileDesc->compressedResSize : _fileDesc->compressedDataSize;
	uint32 streamSize = uncompressedSize;
	uint32 streamOffset = 0;
	uint32 filePosition = _fileDesc->positionInArchive;

	if (uncompressedSize == 0 && !isResFork) {
		// Always return a stream for the data fork, even if it's empty
		return new Common::MemoryReadStream(nullptr, 0, DisposeAfterUse::NO);
	}

	if (uncompressedSize == 0)
		return nullptr;

	if (_fileDesc->isInGroup) {
		// The sizes are those of the whole group
		compressedSize = _fileDesc->compressedDataSize;
		streamSize = _fileDesc->compressedResSize;
		streamOffset = isResFork ? _fileDesc->resOffset : _fileDesc->dataOffset;
		if (streamOffset > streamSize || uncompressedSize > streamSize - streamOffset)
			return nullptr;
	} else if (isResFork) {
		filePosition += _fileDesc->compressedDataSize;
	}

	if (compressedSize == 0)
		return nullptr;

	Common::Array<byte> compressedData;
	compressedData.resize(compressedSize);

	if (!_archive->readCompressedData(_fileDesc->part, filePosition, &compressedData[0], compressedSize)) {
		warning("Cannot read the %s fork of file %s", isResFork ? "resource" : "data", _fileDesc->fullPath.toString().c_str());
		return nullptr;
	}

	swapBytes(compressedData);

	// Undo obfuscation
	for (byte &b : compressedData)
		b = vl3DeobfuscationTable[b];

	byte *decompressedData = static_cast<byte *>(malloc(streamSize));
	if (!decompressedData)
		return nullptr;

	uint decompressedSize = streamSize;
	if (!Common::inflateVISE(decompressedData, &decompressedSize, &compressedData[0], compressedSize) || decompressedSize != streamSize) {
		warning("Cannot decompress the %s fork of file %s", isResFork ? "resource" : "data", _fileDesc->fullPath.toString().c_str());
		free(decompressedData);
		return nullptr;
	}

	if (streamOffset)
		memmove(decompressedData, decompressedData + streamOffset, uncompressedSize);

	return new Common::MemoryReadStream(decompressedData, uncompressedSize, DisposeAfterUse::YES);
}

Common::String MacVISEArchive::ArchiveMember::getName() const {
	return getPathInArchive().getLastComponent().toString(':');
}

Common::Path MacVISEArchive::ArchiveMember::getPathInArchive() const {
	return _fileDesc->fullPath;
}

Common::String MacVISEArchive::ArchiveMember::getFileName() const {
	return _fileDesc->name;
}

bool MacVISEArchive::ArchiveMember::isInMacArchive() const {
	return true;
}

MacVISEArchive::FileDesc::FileDesc() : finderInfo(), dates(), compressedDataSize(0), uncompressedDataSize(0), compressedResSize(0), uncompressedResSize(0), positionInArchive(0),
	containingDirectory(0), part(0), isInGroup(false), dataOffset(0), resOffset(0) {
}

MacVISEArchive::MacVISEArchive(const Common::Array<Common::SeekableReadStream *> &parts) : _parts(parts), _catalogPosition(0) {
}

MacVISEArchive::~MacVISEArchive() {
	for (Common::SeekableReadStream *part : _parts)
		delete part;
}

// Newer versions have more data at the ends of the entries: go to the next one, and return its first letter
static byte findCatalogEntry(Common::SeekableReadStream &stream) {
	uint32 magic = stream.readUint32BE();
	while (!stream.eos()) {
		if (magic == MKTAG('D', 'V', 'C', 'T') || magic == MKTAG('F', 'V', 'C', 'T'))
			return magic >> 24;
		magic = (magic << 8) | stream.readByte();
	}
	return 0;
}

// The size is only known after it is unpacked
static Common::SeekableReadStream *unpackCatalog(Common::SeekableReadStream &stream, uint32 packedSize) {
	const uint32 kBlockTableSize = 80, kMaxSize = 64 * 1024 * 1024;

	stream.skip(kBlockTableSize);
	if (!packedSize || packedSize > stream.size() - stream.pos())
		return nullptr;

	Common::Array<byte> packed(packedSize);
	if (stream.read(packed.data(), packedSize) != packedSize)
		return nullptr;
	swapBytes(packed);

	for (uint32 maxSize = 256 * 1024; maxSize <= kMaxSize; maxSize *= 4) {
		byte *data = static_cast<byte *>(malloc(maxSize));
		uint size = maxSize;
		if (data && Common::inflateVISE(data, &size, packed.data(), packedSize) && size < maxSize)
			return new Common::MemoryReadStream(data, size, DisposeAfterUse::YES);

		free(data);
	}

	return nullptr;
}

bool MacVISEArchive::loadCatalog() {
	Common::SeekableReadStream &stream = *_parts[0];

	uint8 vl3Header[44];
	if (stream.read(vl3Header, 44) != 44 || memcmp(vl3Header, "SVCT", 4)) {
		debug(1, "Failed to read VISE header");
		return false;
	}

	_catalogPosition = READ_BE_UINT32(vl3Header + 36);
	uint32 archiveVersion = READ_BE_UINT32(vl3Header + 16);

	// The positions of the names in the entries of directories and files
	uint directorySize, fileSize;
	switch (archiveVersion) {
	case 0x80010201:
	case 0x80010202:	// 3.5 Lite
		directorySize = 78;
		fileSize = 120;
		break;

	case 0x80010300:	// 3.6 Lite
	case 0x80010301:
	case 0x80010302:
	case 0x80010303:
		directorySize = 84;
		fileSize = 120;
		break;

	case 0x80010304:
		directorySize = 100;
		fileSize = 136;
		break;

	case 0x80010307:
		directorySize = 144;
		fileSize = 182;
		break;

	case 0x80010308:
	case 0x8001030b:
		directorySize = 148;
		fileSize = 186;
		break;

	default:
		warning("Unsupported version %08x of a VISE archive", archiveVersion);
		return false;
	}

	uint8 vl3Catalog[20];
	if (!stream.seek(_catalogPosition) || stream.read(vl3Catalog, 20) != 20 || memcmp(vl3Catalog, "CVCT", 4)) {
		warning("Failed to read VISE catalog");
		return false;
	}

	Common::ScopedPtr<Common::SeekableReadStream> unpackedCatalog;
	if (READ_BE_UINT32(vl3Catalog + 8) == 1) {
		unpackedCatalog.reset(unpackCatalog(stream, READ_BE_UINT32(vl3Catalog + 4)));
		if (!unpackedCatalog) {
			warning("Failed to unpack VISE catalog");
			return false;
		}
	}

	Common::SeekableReadStream &catalog = unpackedCatalog ? *unpackedCatalog : stream;

	uint16 numEntries = READ_BE_UINT16(vl3Catalog + 16);

	for (uint16 i = 0; i < numEntries; i++) {
		const byte entryType = findCatalogEntry(catalog);
		const uint size = entryType == 'D' ? directorySize : fileSize;
		uint8 data[186];
		if (!entryType || catalog.read(data, size) != size) {
			warning("Failed to read VISE catalog item");
			return false;
		}

		const uint8 nameLength = data[entryType == 'D' ? 76 : 118];
		char nameChars[256];
		if (catalog.read(nameChars, nameLength) != nameLength) {
			warning("Failed to read the name of a VISE catalog item");
			return false;
		}

		const Common::String name(nameChars, nameLength);

		if (entryType == 'D') {
			DirectoryDesc desc;
			desc.containingDirectory = READ_BE_UINT16(data + 68);
			desc.name = name;
			_directoryDescs.push_back(desc);
			continue;
		}

		FileDesc desc;
		memcpy(desc.finderInfo, data + 40, sizeof(desc.finderInfo));
		memcpy(desc.dates, data + 56, sizeof(desc.dates));

		desc.compressedDataSize = READ_BE_UINT32(data + 64);
		desc.uncompressedDataSize = READ_BE_UINT32(data + 68);
		desc.compressedResSize = READ_BE_UINT32(data + 72);
		desc.uncompressedResSize = READ_BE_UINT32(data + 76);
		desc.containingDirectory = READ_BE_UINT16(data + 92);
		desc.part = READ_BE_UINT16(data + 94);
		desc.positionInArchive = READ_BE_UINT32(data + 96);
		desc.isInGroup = data[8] & 0x10;
		desc.dataOffset = READ_BE_UINT32(data + 100);
		desc.resOffset = READ_BE_UINT32(data + 104);
		desc.name = name;

		// Others are actions like making an alias, or files which are next to the installer
		if (!(data[8] & 0x08) && desc.part != 0)
			_fileDescs.push_back(desc);
	}

	// Generate full paths
	for (DirectoryDesc &dirDesc : _directoryDescs) {
		if (dirDesc.containingDirectory == 0)
			dirDesc.fullPath = dirDesc.name;
		else {
			if (dirDesc.containingDirectory > _directoryDescs.size()) {
				warning("VISE 3 containing directory index was invalid");
				return false;
			}

			dirDesc.fullPath = _directoryDescs[dirDesc.containingDirectory - 1].fullPath.appendComponent(dirDesc.name);
		}
	}

	for (FileDesc &fileDesc : _fileDescs) {
		if (fileDesc.containingDirectory == 0)
			fileDesc.fullPath = fileDesc.name;
		else {
			if (fileDesc.containingDirectory > _directoryDescs.size()) {
				warning("VISE 3 containing directory index was invalid");
				return false;
			}

			fileDesc.fullPath = _directoryDescs[fileDesc.containingDirectory - 1].fullPath.appendComponent(fileDesc.name);
		}
	}

	return true;
}

const MacVISEArchive::FileDesc *MacVISEArchive::getFileDesc(const Common::Path &path) const {
	for (const FileDesc &desc : _fileDescs) {
		if (desc.fullPath == path)
			return &desc;
	}

	return nullptr;
}

bool MacVISEArchive::hasFile(const Common::Path &path) const {
	uint index = 0;
	return getFileDescIndex(path, index);
}

// The data can go on in the next part, after its header
bool MacVISEArchive::readCompressedData(uint part, uint32 position, byte *data, uint32 size) const {
	const uint32 kHeaderSize = 44;

	for (; part <= _parts.size() && _parts[part - 1]; part++) {
		Common::SeekableReadStream &stream = *_parts[part - 1];
		const uint32 end = (part == 1 && _parts.size() > 1) ? _catalogPosition : stream.size();
		if (position < end) {
			const uint32 count = MIN<uint32>(size, end - position);
			if (!stream.seek(position) || stream.read(data, count) != count)
				return false;

			data += count;
			size -= count;
			if (!size)
				return true;

			position = end;
		}

		position = position - end + kHeaderSize;
	}

	return false;
}

int MacVISEArchive::listMembers(Common::ArchiveMemberList &list) const {
	int numMembers = 0;
	for (uint fileIndex = 0; fileIndex < _fileDescs.size(); fileIndex++) {
		const FileDesc &desc = _fileDescs[fileIndex];

		list.push_back(Common::ArchiveMemberPtr(new ArchiveMember(this, &desc)));
		numMembers++;
	}
	return numMembers;
}

const Common::ArchiveMemberPtr MacVISEArchive::getMember(const Common::Path &path) const {
	uint descIndex = 0;
	if (!getFileDescIndex(path, descIndex))
		return nullptr;

	return Common::ArchiveMemberPtr(new ArchiveMember(this, &_fileDescs[descIndex]));
}

Common::SeekableReadStream *MacVISEArchive::createReadStreamForMember(const Common::Path &path) const {
	Common::ArchiveMemberPtr archiveMember = getMember(path);
	if (!archiveMember)
		return nullptr;

	return archiveMember->createReadStream();
}

Common::SeekableReadStream *MacVISEArchive::createReadStreamForMemberAltStream(const Common::Path &path, Common::AltStreamType altStreamType) const {
	Common::ArchiveMemberPtr archiveMember = getMember(path);
	if (!archiveMember)
		return nullptr;

	return archiveMember->createReadStreamForAltStream(altStreamType);
}

char MacVISEArchive::getPathSeparator() const {
	return ':';
}

bool MacVISEArchive::getFileDescIndex(const Common::Path &path, uint &outIndex) const {
	for (uint descIndex = 0; descIndex < _fileDescs.size(); descIndex++) {
		const FileDesc &desc = _fileDescs[descIndex];

		if (desc.fullPath == path) {
			outIndex = descIndex;
			return true;
		}
	}

	return false;
}

Common::Archive *createMacVISEArchive(Common::SeekableReadStream *stream) {
	return createMacVISEArchive(Common::Array<Common::SeekableReadStream *>(1, stream));
}

Common::Archive *createMacVISEArchive(const Common::Array<Common::SeekableReadStream *> &parts) {
	MacVISEArchive *archive = new MacVISEArchive(parts);
	if (!archive->loadCatalog()) {
		delete archive;
		return nullptr;
	}

	return archive;
}

} // End of namespace Common
