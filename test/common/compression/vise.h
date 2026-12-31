#include <cxxtest/TestSuite.h>

#include "common/compression/deflate.h"

/**
 * Installer VISE archives: uncompressed blocks start and end at even
 * positions, relative to the start of the data.
 */
class ViseTestSuite : public CxxTest::TestSuite {
public:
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
};
