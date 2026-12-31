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

#include "common/system.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/x/xblankxfcn.h"

/**************************************************
 *
 * USED IN:
 * Opération Teddy Bear
 *
 **************************************************/

/*
 * Makes the desktop behind the stage black. There is nothing to see of it
 * when the stage is the whole screen.
 */

namespace Director {

const char *XBlankXFCN::xlibName = "XBlank";
const XlibFileDesc XBlankXFCN::fileNames[] = {
	{ "XBlank", nullptr },
	{ nullptr, nullptr }
};

static BuiltinProto builtins[] = {
	{ "XBlank", XBlankXFCN::m_XBlank, 0, 0, 400, HBLTIN },
	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

void XBlankXFCN::open(ObjectType type, const Common::Path &path) {
	g_lingo->initBuiltIns(builtins);
}

void XBlankXFCN::close(ObjectType type) {
	g_lingo->cleanupBuiltIns(builtins);
}

void XBlankXFCN::m_XBlank(int nargs) {
	g_lingo->dropStack(nargs);
	if (g_director->desktopEnabled())
		warning("STUB: XBlankXFCN::m_XBlank(): The desktop stays visible");
	g_lingo->push(Common::String());
}

}
