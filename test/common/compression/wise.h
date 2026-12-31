#include <cxxtest/TestSuite.h>

#include "common/archive.h"
#include "common/compression/deflate.h"
#include "common/compression/wise.h"
#include "common/crc.h"
#include "common/memstream.h"
#include "common/ptr.h"

/** The archive of setup programs made with the Wise Installation System */
class WiseTestSuite : public CxxTest::TestSuite {
	static const uint kFileSize = 7;

	static void writeZeros(Common::WriteStream &out, uint count) {
		while (count--)
			out.writeByte(0);
	}

	// The script is only found when it has its own codes
	static void writeScript(Common::WriteStream &out, const byte *data, uint size) {
		// All 256 literals and the end of the block have codes of 8 or 9 bits: 255 of 8 and two of 9
		uint32 bits = 0;
		uint count = 0;
		auto put = [&](uint32 value, uint length) {
			bits |= value << count;
			for (count += length; count >= 8; count -= 8, bits >>= 8)
				out.writeByte(bits & 0xff);
		};
		auto putCode = [&](uint32 code, uint length) {
			while (length--)
				put((code >> length) & 1, 1);
		};
		auto putLiteral = [&](uint value) {
			putCode(value < 255 ? value : 0x1fe + value - 255, value < 255 ? 8 : 9);
		};

		// The last block, with 257 literals and no distances. The lengths 0, 8 and 9 have codes of 1, 2 and 2 bits
		put(1, 1);
		put(2, 2);
		put(0, 5);
		put(0, 5);
		put(7 - 4, 4);
		static const byte lengths[] = { 0, 0, 0, 1, 2, 0, 2 };
		for (byte length : lengths)
			put(length, 3);
		for (uint i = 0; i < 257; i++)
			putCode(i < 255 ? 2 : 3, 2);
		putCode(0, 1);
		for (uint i = 0; i < size; i++)
			putLiteral(data[i]);
		putLiteral(256);
		put(0, 7);
		out.writeUint32LE(Common::CRC32().crcFast(data, size));
	}

	static void writeFile(Common::WriteStream &out, const Common::String &text) {
		out.writeByte(1);
		out.writeUint16LE(text.size());
		out.writeUint16LE(~text.size() & 0xffff);
		out.writeString(text);
		out.writeUint32LE(Common::CRC32().crcFast((const byte *)text.c_str(), text.size()));
	}

	static void writeEntry(Common::WriteStream &out, bool isLong, uint index, const char *name) {
		const uint kPackedSize = 1 + 4 + kFileSize + 4;
		writeZeros(out, 1 + 2);
		out.writeUint32LE(index * kPackedSize);
		out.writeUint32LE((index + 1) * kPackedSize);
		out.writeUint32LE(0);
		out.writeUint32LE(kFileSize);
		if (isLong) {
			writeZeros(out, 20);
			// This is like the start of a name
			out.writeUint32LE(0x25412541);
		}
		out.writeString(name);
		out.writeByte(0);
	}

public:
	void test_archive() {
		for (int isLong = 0; isLong < 2; isLong++) {
			Common::MemoryWriteStreamDynamic script(DisposeAfterUse::YES);
			for (int i = 0; i < 40; i++)
				script.writeString("Some message\n");
			writeEntry(script, isLong, 0, "%MAINDIR%\\Movies\\Intro.dxr");
			writeEntry(script, isLong, 1, "%SYS%\\Test.dll");
			writeEntry(script, isLong, 1, "%SYS%\\Test.dll");

			Common::MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
			out.writeUint16BE(MKTAG16('M', 'Z'));
			writeZeros(out, 400);
			writeScript(out, script.getData(), script.size());
			// A library of the setup program
			writeFile(out, "a library");
			writeFile(out, "a movie");
			writeFile(out, "for sys");

			byte *data = (byte *)malloc(out.size());
			memcpy(data, out.getData(), out.size());
			Common::ScopedPtr<Common::Archive> archive(Common::createWiseArchive(new Common::MemoryReadStream(data, out.size(), DisposeAfterUse::YES)));
			TS_ASSERT(archive);
			if (!archive)
				return;
			static const char *const files[][2] = {
				{ "Movies/Intro.dxr", "a movie" },
				{ "SYS/Test.dll", "for sys" },
				{ "SYS/Test.dll-2", "for sys" }
			};
			for (const auto &expected : files) {
				Common::ScopedPtr<Common::SeekableReadStream> file(archive->createReadStreamForMember(expected[0]));
				TS_ASSERT(file);
				if (file)
					TS_ASSERT_EQUALS(file->readString(), expected[1]);
			}
			data[out.size() - 5]++;
			TS_ASSERT(!archive->createReadStreamForMember("SYS/Test.dll"));
		}
	}

	void test_other_programs() {
		byte data[2048] = { 'M', 'Z' };
		TS_ASSERT(!Common::createWiseArchive(new Common::MemoryReadStream(data, sizeof(data))));
	}
};
