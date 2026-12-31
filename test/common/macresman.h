#include <cxxtest/TestSuite.h>

#include "common/archive.h"
#include "common/hashmap.h"
#include "common/macresman.h"
#include "common/memstream.h"
#include "common/system.h"
#include "../system/null_osystem.h"

// Files in memory. Folders of files compare the real names, detection the encoded ones
template<class Hash, class EqualTo>
class MacTestArchive : public Common::Archive {
public:
	Common::HashMap<Common::Path, Common::Array<byte>, Hash, EqualTo> _files;

	bool hasFile(const Common::Path &path) const override { return _files.contains(path); }
	int listMembers(Common::ArchiveMemberList &list) const override { return 0; }
	const Common::ArchiveMemberPtr getMember(const Common::Path &path) const override {
		return hasFile(path) ? Common::ArchiveMemberPtr(new Common::GenericArchiveMember(path, *this)) : Common::ArchiveMemberPtr();
	}
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &path) const override {
		return hasFile(path) ? new Common::MemoryReadStream(_files[path].data(), _files[path].size()) : nullptr;
	}
};

class MacResManTestSuite : public CxxTest::TestSuite {
	typedef Common::MacResManager::NewResource NewResource;

	static NewResource makeResource(uint32 type, uint16 id, const char *name, const char *data, byte attributes = 0) {
		NewResource res;
		res.type = type;
		res.id = id;
		res.name = name;
		res.attributes = attributes;
		for (; *data; data++)
			res.data.push_back(*data);
		return res;
	}

public:
	void test_write_res_fork() {
		Common::Array<NewResource> resources;
		resources.push_back(makeResource(MKTAG('V', 'W', 'C', 'I'), 1025, "", "second"));
		resources.push_back(makeResource(MKTAG('s', 'n', 'd', ' '), 0xfffe, "Beep", "sound", 0x24));
		resources.push_back(makeResource(MKTAG('V', 'W', 'C', 'I'), 1024, "First", ""));

		Common::MemoryWriteStreamDynamic fork(DisposeAfterUse::YES), file(DisposeAfterUse::YES);
		TS_ASSERT(Common::MacResManager::writeResFork(fork, resources));

		Common::MemoryReadStream forkStream(fork.getData(), fork.size());
		TimeDate date = {};
		date.tm_mday = 1;
		date.tm_year = 90;
		Common::MacFinderInfo info;
		info.flags = 0x0104;
		Common::MacResManager::writeMacBinary(&file, nullptr, &forkStream, "Test", info, &date, &date);

		TS_ASSERT_EQUALS(file.size() % 128, 0);
		Common::MemoryReadStream header(file.getData(), file.size());
		Common::MacFinderInfo savedInfo;
		Common::MacFinderExtendedInfo extendedInfo;
		TS_ASSERT(Common::MacResManager::getFinderInfoFromMacBinary(&header, savedInfo, extendedInfo));
		TS_ASSERT_EQUALS(savedInfo.flags, 0x0104);

		Common::MacResManager manager;
		TS_ASSERT(manager.loadFromMacBinary(new Common::MemoryReadStream(file.getData(), file.size())));
		TS_ASSERT_EQUALS(manager.getResIDArray(MKTAG('s', 'n', 'd', ' ')).size(), 1u);
		const Common::MacResIDArray ids = manager.getResIDArray(MKTAG('V', 'W', 'C', 'I'));
		TS_ASSERT_EQUALS(ids.size(), 2u);
		TS_ASSERT_EQUALS(ids[0], 1025);
		TS_ASSERT_EQUALS(ids[1], 1024);
		TS_ASSERT_EQUALS(manager.getResName(MKTAG('V', 'W', 'C', 'I'), 1024), "First");
		TS_ASSERT_EQUALS(manager.getResName(MKTAG('s', 'n', 'd', ' '), 0xfffe), "Beep");
		TS_ASSERT_EQUALS(manager.getResAttributes(MKTAG('s', 'n', 'd', ' '), 0xfffe), 0x24);
		TS_ASSERT_EQUALS(manager.getResAttributes(MKTAG('V', 'W', 'C', 'I'), 1025), 0);

		Common::SeekableReadStream *data = manager.getResource(MKTAG('s', 'n', 'd', ' '), 0xfffe);
		TS_ASSERT(data);
		TS_ASSERT_EQUALS(data->readString(), "sound");
		delete data;
		TS_ASSERT_EQUALS(manager.getResLength(MKTAG('V', 'W', 'C', 'I'), 1024), 0u);
	}

	void test_write_res_fork_too_large() {
		Common::Array<NewResource> resources;
		resources.push_back(makeResource(MKTAG('B', 'I', 'T', 'D'), 1, "", ""));
		resources[0].data.resize(0x1000000);
		Common::MemoryWriteStreamDynamic fork(DisposeAfterUse::YES);
		TS_ASSERT(!Common::MacResManager::writeResFork(fork, resources));
	}

	template<class TestArchive>
	void checkEncodedName(const char *forkName, bool found) {
		Common::Array<NewResource> resources;
		resources.push_back(makeResource(MKTAG('V', 'W', 'C', 'I'), 1024, "", "first"));
		Common::MemoryWriteStreamDynamic fork(DisposeAfterUse::YES);
		TS_ASSERT(Common::MacResManager::writeResFork(fork, resources));

		TestArchive archive;
		archive._files["xn--Fgel-qoa"].push_back(1);
		archive._files[forkName] = Common::Array<byte>(fork.getData(), fork.size());
		Common::MacResManager manager;
		TS_ASSERT(manager.open("xn--Fgel-qoa", archive));
		TS_ASSERT_EQUALS(manager.hasResFork(), found);

		// Looks like an encoded one, but is none
		TS_ASSERT(!manager.open("xn--?", archive));
	}

	void test_encoded_name() {
#if NULL_OSYSTEM_IS_AVAILABLE
		Common::install_null_g_system();

		typedef MacTestArchive<Common::Path::IgnoreCaseAndMac_Hash, Common::Path::IgnoreCaseAndMac_EqualTo> RealNames;
		typedef MacTestArchive<Common::Path::IgnoreCase_Hash, Common::Path::IgnoreCase_EqualTo> EncodedNames;
		checkEncodedName<RealNames>("F\xc3\xa5gel.rsrc", true);
		checkEncodedName<RealNames>("xn--Fgel-qoa.rsrc", true);
		checkEncodedName<RealNames>("Other.rsrc", false);
		checkEncodedName<EncodedNames>("xn--Fgel.rsrc-52a", true);
		checkEncodedName<EncodedNames>("Other.rsrc", false);

		Common::uninstall_null_g_system();
#endif
	}
};
