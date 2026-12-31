#include <cxxtest/TestSuite.h>

#include "common/archive.h"
#include "common/compression/deflate.h"
#include "common/compression/vise.h"
#include "common/endian.h"
#include "common/memstream.h"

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
};
