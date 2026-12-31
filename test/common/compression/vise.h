#include <cxxtest/TestSuite.h>

#include "common/archive.h"
#include "common/compression/deflate.h"
#include "common/compression/vise.h"
#include "common/crc.h"
#include "common/endian.h"
#include "common/memstream.h"
#include "common/ptr.h"

/** Installer VISE archives */
class ViseTestSuite : public CxxTest::TestSuite {
public:
	// Uncompressed blocks start and end at even positions, relative to the start of the data
	void test_stored_blocks() {
		// Two uncompressed blocks: "abc", and "de" as the last one
		static const byte data[] = {
			0x00, 0x00, 0x03, 0x00, 0xfc, 0xff, 'a', 'b', 'c', 0x00,
			0x01, 0x00, 0x02, 0x00, 0xfd, 0xff, 'd', 'e'
		};
		byte out[8];
		uint size = sizeof(out);

		TS_ASSERT(Common::inflateVISE(out, &size, data, sizeof(data)));
		TS_ASSERT_EQUALS(size, 5U);
		TS_ASSERT_SAME_DATA(out, "abcde", 5);
	}

	void test_padding_is_only_for_vise() {
		static const byte data[] = { 0x01, 0x00, 0x01, 0x00, 0xfe, 0xff, 'a' };
		byte out[8];
		uint size = sizeof(out);

		TS_ASSERT(Common::inflateVISE(out, &size, data, sizeof(data)));
		TS_ASSERT_EQUALS(size, 1U);
		size = sizeof(out);
		TS_ASSERT(!Common::inflateZlibHeaderless(out, &size, data, sizeof(data)));
	}

	static void addEntry(byte *&dst, char type, uint16 depth, const char *name) {
		const uint nameLength = strlen(name);
		WRITE_BE_UINT32(dst, MKTAG(type, 'V', 'C', 'T'));
		dst += 4;
		if (type == 'D') {
			WRITE_BE_UINT16(dst + 68, depth);
			dst[76] = nameLength;
			dst += 78;
		} else {
			WRITE_BE_UINT16(dst + 92, depth);
			WRITE_BE_UINT16(dst + 94, 1);
			dst[118] = nameLength;
			dst += 120;
		}
		memcpy(dst, name, nameLength);
		dst += nameLength;
	}

	void test_tree() {
		byte data[1024] = {};
		WRITE_BE_UINT32(data, MKTAG('S', 'V', 'C', 'T'));
		WRITE_BE_UINT32(data + 16, 0x80010202);
		WRITE_BE_UINT32(data + 36, 44);
		WRITE_BE_UINT32(data + 44, MKTAG('C', 'V', 'C', 'T'));
		WRITE_BE_UINT16(data + 44 + 16, 7);

		byte *dst = data + 44 + 20;
		addEntry(dst, 'D', 0, "Game");
		addEntry(dst, 'D', 1, "Movies");
		addEntry(dst, 'F', 2, "Intro");
		addEntry(dst, 'D', 1, "Xtras");
		addEntry(dst, 'F', 2, "FileIO");
		addEntry(dst, 'F', 1, "Start");
		addEntry(dst, 'F', 0, "Read me");

		Common::Archive *archive = Common::createMacVISEArchive(new Common::MemoryReadStream(data, sizeof(data)));
		TS_ASSERT(archive);
		if (!archive)
			return;
		TS_ASSERT(archive->hasFile("Game/Movies/Intro"));
		TS_ASSERT(archive->hasFile("Game/Xtras/FileIO"));
		TS_ASSERT(archive->hasFile("Game/Start"));
		TS_ASSERT(archive->hasFile("Read me"));
		delete archive;
	}

	static void writeZeros(Common::WriteStream &out, uint count) {
		while (count--)
			out.writeByte(0);
	}

	static void writeName(Common::WriteStream &out, const char *name) {
		out.writeUint16LE(strlen(name));
		out.writeString(name);
	}

	static void writeHeader(Common::WriteStream &out, int layout, uint32 type, uint32 id, uint32 parent) {
		out.writeUint32LE(type);
		out.writeUint32LE(id);
		out.writeUint32LE(parent);
		writeZeros(out, (layout == 2 ? 20 : 19) + 2 + 1 + 4 + 65);
	}

	static void writeFile(Common::WriteStream &out, int layout, uint32 parent, const char *name, uint32 size, uint32 packedSize, uint32 offset, uint32 crc) {
		writeHeader(out, layout, 2, 100, parent);
		writeName(out, name);
		writeZeros(out, 2 + 2 + (layout == 0 ? 2 : 0));
		out.writeUint32LE(size);
		out.writeUint32LE(packedSize);
		out.writeUint32LE(1);
		out.writeUint32LE(offset);
		writeZeros(out, 37 + 2 + 14);
		out.writeUint32LE(crc);
		writeZeros(out, 8 + 1 + 2 + 10 + (layout == 2 ? 1 : 0));
	}

	// The setup programs have no number for the layout: with a path for every file (0), without (1), with longer flags (2)
	void test_windows() {
		// An uncompressed block, with swapped bytes
		static const byte packed[] = { 0x00, 0x01, 0x00, 0x03, 0xff, 0xfc, 'b', 'a', 0x00, 'c' };

		for (int layout = 0; layout < 3; layout++) {
			// The offset of the file is known after the first pass
			uint32 offset = 0;
			for (int pass = 0; pass < 2; pass++) {
				Common::MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
				out.writeUint16BE(MKTAG16('M', 'Z'));
				writeZeros(out, 62);
				out.writeUint32BE(MKTAG('E', 'S', 'I', 'V'));
				out.writeUint32LE(0);
				out.writeUint32LE(1);
				out.writeUint32LE(0);
				// Names, setup files, languages, settings
				writeZeros(out, 2 + 2 + 2 + 2 + 4 + 2 + 4 + 2 + 4);
				if (layout > 0)
					writeZeros(out, 1 + 4 + 4);
				// Servers, folders on them, setup files
				writeZeros(out, 8 + (layout == 0 ? 1 : 2));
				// One setup type
				out.writeUint16LE(1);
				writeZeros(out, 4 + 4 + 1 + 4 + 68 + 2 + 1 + (layout == 2 ? 1 + 1 + 2 : 0));

				out.writeUint32LE(5);
				writeHeader(out, layout, 1, 7, 0);
				writeName(out, "Movies");
				writeZeros(out, 2 + 2 + (layout == 0 ? 2 : 0) + 9 + 2 + 3 + 2 + 4 + (layout == 2 ? 1 : 0));
				writeFile(out, layout, 7, "Intro", 3, sizeof(packed), offset, Common::CRC32().crcFast((const byte *)"abc", 3));
				// Something else, which is longer than its header
				writeHeader(out, layout, 5, 101, 0);
				out.writeString("some unknown data");
				writeFile(out, layout, 0, "Damaged", 3, sizeof(packed), offset, 0);
				writeFile(out, layout, 0, "Server", 3, 0, 0, 0);
				offset = out.pos() - 64;
				out.write(packed, sizeof(packed));
				if (pass == 0)
					continue;

				byte *data = (byte *)malloc(out.size());
				memcpy(data, out.getData(), out.size());
				Common::ScopedPtr<Common::Archive> archive(Common::createWindowsVISEArchive(new Common::MemoryReadStream(data, out.size(), DisposeAfterUse::YES)));
				TS_ASSERT(archive);
				if (!archive)
					return;
				Common::ScopedPtr<Common::SeekableReadStream> file(archive->createReadStreamForMember("Movies/Intro"));
				TS_ASSERT(file);
				if (file)
					TS_ASSERT_EQUALS(file->readString(), "abc");
				TS_ASSERT(archive->hasFile("Damaged"));
				TS_ASSERT(!archive->createReadStreamForMember("Damaged"));
				TS_ASSERT(!archive->hasFile("Server"));
			}
		}
	}
};
