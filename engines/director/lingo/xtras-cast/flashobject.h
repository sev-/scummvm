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
#ifndef DIRECTOR_LINGO_XTRAS_CAST_FLASHOBJECT_H
#define DIRECTOR_LINGO_XTRAS_CAST_FLASHOBJECT_H

#include "director/flash/player.h"
#include "director/lingo/lingo-object.h"

namespace Director {

// An object, array, function or clip of a Flash movie as a value of Lingo, D9+
class FlashObject : public Object<FlashObject>, public Flash::Reference {
public:
	FlashObject(Flash::Script &script, Flash::Object *object);
	FlashObject(const FlashObject &source);

	Common::String asString() override;
	bool call(const Common::String &name, int nargs, bool allowRetVal) override;
	// A missing one is VOID and no error
	bool hasProp(const Common::String &propName) override { return true; }
	Datum getProp(const Common::String &propName) override;
	void setProp(const Common::String &propName, const Datum &value, bool force = false) override;

	bool hasVariable(const Common::String &name);
	Datum getNames();	// Symbols of all its variables

private:
	Datum getAt(const Datum &index);
	void setAt(const Datum &index, const Datum &value);
};

namespace FlashLingo {

Datum toDatum(Flash::Script &script, const Flash::Value &value);
Datum getVariable(Flash::Player &player, const Common::String &path);	// VOID if there is none
Datum newObject(Flash::Player &player, const Common::Array<Datum> &args);	// The name of the class and the arguments of its constructor
// The object or value of Lingo as this type: #image, #rect and #list for Lingo, #bitmapdata, #rectangle and #flashobjectarray for the movie
Datum convert(Flash::Player &player, const Datum &type, const Datum &value);
// The object or VOID, the name of its function, the handler and the script for it. This cannot be undone,
// without a handler the function does nothing
void setCallback(Flash::Player &player, const Common::Array<Datum> &args);

} // End of namespace FlashLingo

} // End of namespace Director

#endif
