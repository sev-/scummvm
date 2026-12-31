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
#include "common/endian.h"
#include "common/fs.h"
#include "common/macresman.h"
#include "common/ptr.h"
#include "common/stream.h"

#include "common/compression/any_archive.h"
#include "common/compression/clickteam.h"
#include "common/compression/gentee_installer.h"
#include "common/compression/installshield_cab.h"
#include "common/compression/installshieldv3_archive.h"
#include "common/compression/pcinstall.h"
#include "common/compression/stuffit.h"
#include "common/compression/unarj.h"
#include "common/compression/unzip.h"
#include "common/compression/vise.h"
#include "common/compression/wise.h"

namespace Common {

static Archive *openInstallShieldV3(const FSNode &node, const Path &) {
	InstallShieldV3 *archive = new InstallShieldV3();
	if (archive->open(node))
		return archive;
	delete archive;
	return nullptr;
}

static Archive *openInstallShieldCabinet(const FSNode &node, const Path &name) {
	ScopedPtr<SeekableReadStream> stream(node.createReadStream());
	if (!stream || stream->readUint32BE() != MKTAG('I', 'S', 'c', '('))
		return nullptr;
	return makeInstallShieldArchive(name, SearchMan, false);
}

// Self-extracting archives and installers have it in their data fork
static Archive *openStuffIt(const FSNode &, const Path &name) {
	SeekableReadStream *stream = MacResManager::openFileOrDataFork(name);
	return stream ? createStuffItArchive(stream) : nullptr;
}

static bool readVISEHeader(SeekableReadStream *stream, uint32 &id, uint32 &number, uint32 &count) {
	if (!stream || stream->readUint32BE() != MKTAG('S', 'V', 'C', 'T'))
		return false;

	number = stream->readUint32BE();
	stream->skip(4);
	id = stream->readUint32BE();
	stream->skip(4);
	count = stream->readUint32BE();
	return stream->seek(0);
}

static Archive *openMacVISE(const FSNode &node, const Path &name) {
	Array<SeekableReadStream *> parts;
	parts.push_back(MacResManager::openFileOrDataFork(name));
	uint32 id;
	uint32 number;
	uint32 count;
	if (!readVISEHeader(parts[0], id, number, count) || number != 1) {
		delete parts[0];
		return nullptr;
	}

	FSList files;
	if (count > 1)
		node.getParent().getChildren(files, FSNode::kListFilesOnly);

	for (const FSNode &file : files) {
		SeekableReadStream *part = MacResManager::openFileOrDataFork(Path(file.getFileName(), Path::kNoSeparator));
		uint32 partId;
		uint32 unused;
		if (readVISEHeader(part, partId, number, unused) && partId == id && number > 1 && number < 100) {
			while (parts.size() < number)
				parts.push_back(nullptr);
			SWAP(parts[number - 1], part);
		}

		delete part;
	}

	return createMacVISEArchive(parts);
}

static Archive *openWindowsVISE(const FSNode &node, const Path &) {
	SeekableReadStream *stream = node.createReadStream();
	return stream ? createWindowsVISEArchive(stream) : nullptr;
}

static Archive *openPCInstall(const FSNode &node, const Path &) {
	SeekableReadStream *stream = node.createReadStream();
	return stream ? createPCInstallArchive(stream) : nullptr;
}

static Archive *openWise(const FSNode &node, const Path &) {
	SeekableReadStream *stream = node.createReadStream();
	return stream ? createWiseArchive(stream) : nullptr;
}

static Archive *openClickteam(const FSNode &node, const Path &) {
	return ClickteamInstaller::open(node);
}

static Archive *openZip(const FSNode &node, const Path &) {
	return makeZipArchive(node);
}

// NAME.ARJ goes on in NAME.A01, NAME.A02...
static Archive *openArj(const FSNode &node, const Path &name) {
	Array<Path> names;
	names.push_back(name);
	const String fileName = node.getFileName();
	if (fileName.hasSuffixIgnoreCase(".arj")) {
		const String baseName = fileName.substr(0, fileName.size() - 2);
		for (int i = 1; i < 100; i++) {
			const Path volume(String::format("%s%02d", baseName.c_str(), i), Path::kNoSeparator);
			if (!SearchMan.hasFile(volume))
				break;

			names.push_back(volume);
		}
	}

	Archive *archive = makeArjArchive(names);
	ArchiveMemberList files;
	if (archive->listMembers(files))
		return archive;

	delete archive;

	return nullptr;
}

// Their packages have no signature, so check everything we know before they are read
static Archive *openGentee(const FSNode &node, const Path &) {
	SeekableReadStream *stream = node.createReadStream();
	if (!stream)
		return nullptr;

	const uint32 size = stream->size();
	const bool isEmbedded = stream->readUint16BE() == MKTAG16('M', 'Z');
	uint32 start = 0;
	bool isValid = size > 1024;
	if (isValid && isEmbedded) {
		stream->seek(1024 - 16);
		const uint32 dllPos = stream->readUint32LE();
		const uint32 dllCompressedSize = stream->readUint32LE();
		const uint32 dllSize = stream->readUint32LE();
		isValid = dllPos >= 1024 && dllPos < size && dllCompressedSize && dllCompressedSize < size - dllPos && dllCompressedSize < dllSize;
		start = dllPos + dllCompressedSize;
	}

	if (isValid) {
		stream->seek(start);
		const uint32 end = stream->readUint32LE();
		isValid = isEmbedded ? end > start && end <= size : end == size;
	}

	if (!isValid) {
		delete stream;
		return nullptr;
	}

	stream->seek(0);

	return createGenteeInstallerArchive(stream, "", isEmbedded, false);
}

Archive *openAnyArchive(const FSNode &node, String &type) {
	// The formats with clear signatures come first
	static const struct {
		const char *type;
		Archive *(*open)(const FSNode &node, const Path &name);
	} formats[] = {
		{ "InstallShield 3", openInstallShieldV3 },
		{ "InstallShield cabinet", openInstallShieldCabinet },
		{ "StuffIt", openStuffIt },
		{ "Installer VISE", openMacVISE },
		{ "Installer VISE for Windows", openWindowsVISE },
		{ "PC-Install", openPCInstall },
		{ "Clickteam", openClickteam },
		{ "ZIP", openZip },
		{ "Wise", openWise },
		{ "Gentee", openGentee },
		{ "ARJ", openArj }
	};

	type.clear();
	if (!node.exists() || node.isDirectory())
		return nullptr;

	SearchMan.addDirectory(node.getParent());
	const Path name(node.getFileName(), Path::kNoSeparator);
	for (const auto &format : formats) {
		Archive *archive = format.open(node, name);
		if (archive) {
			type = format.type;
			return archive;
		}
	}

	return nullptr;
}

} // End of namespace Common
