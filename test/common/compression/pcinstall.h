#include <cxxtest/TestSuite.h>

#include "common/archive.h"
#include "common/compression/dcl.h"
#include "common/compression/pcinstall.h"
#include "common/memstream.h"
#include "common/ptr.h"

/** The archive of setup programs made with PC-Install */
class PCInstallTestSuite : public CxxTest::TestSuite {
	// Packed text: AIAIAIAIAIAIA
	static const byte *getPacked(uint &size) {
		static const byte data[] = { 0x00, 0x04, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f };
		size = sizeof(data);
		return data;
	}

	static void writeZeros(Common::WriteStream &out, uint count) {
		while (count--)
			out.writeByte(0);
	}

	static void writeName(Common::WriteStream &out, const char *name, uint size) {
		out.writeString(name);
		writeZeros(out, size - strlen(name));
	}

	static void writeHeader(Common::WriteStream &out, const char *name, uint32 size, bool isLast) {
		out.writeUint32LE(isLast ? 0 : out.pos() + 276 + size);
		writeZeros(out, 12);
		out.writeUint32LE(size);
		writeName(out, name, 256);
	}

public:
	void test_archive() {
		static const char script[] = "REM Install\r\nFILE: \"media\\r01\\INTRO.000\", overwrite=yes, From=\"D:\\Intro.dxr\"\r\n";
		uint size;
		const byte *packed = getPacked(size);

		Common::MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
		out.writeUint32BE(0);
		writeHeader(out, "setup.cfg", strlen(script), false);
		out.writeString(script);
		const uint32 last = out.pos();
		writeHeader(out, "INTRO.000", 226 + size, true);
		writeZeros(out, 58);
		writeName(out, "Intro.dxr", 194 - 58);
		out.writeUint32LE(size);
		writeZeros(out, 226 - 198);
		out.write(packed, size);
		out.writeString("[20/20]");
		out.writeByte(0);
		out.writeUint32LE(4);
		out.writeUint32LE(last);

		byte *data = (byte *)malloc(out.size());
		memcpy(data, out.getData(), out.size());
		Common::ScopedPtr<Common::Archive> archive(Common::createPCInstallArchive(new Common::MemoryReadStream(data, out.size(), DisposeAfterUse::YES)));
		TS_ASSERT(archive);
		if (!archive)
			return;
		TS_ASSERT(archive->hasFile("setup.cfg"));
		Common::ScopedPtr<Common::SeekableReadStream> file(archive->createReadStreamForMember("media/r01/Intro.dxr"));
		TS_ASSERT(file);
		if (file)
			TS_ASSERT_EQUALS(file->readString(), "AIAIAIAIAIAIA");
	}

	void test_incomplete_data() {
		uint size;
		const byte *packed = getPacked(size);
		Common::MemoryReadStream complete(packed, size);
		Common::ScopedPtr<Common::SeekableReadStream> file(Common::decompressDCL(&complete));
		TS_ASSERT(file);
		Common::MemoryReadStream incomplete(packed, size - 2);
		TS_ASSERT(!Common::decompressDCL(&incomplete));
	}
};
