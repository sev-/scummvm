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

#ifndef COMMON_COMPRESSION_ANY_ARCHIVE_H
#define COMMON_COMPRESSION_ANY_ARCHIVE_H

namespace Common {

class Archive;
class FSNode;
class String;

/**
 * Open an archive or the archive of an installer, whatever its format is.
 *
 * The folder of the file is added to SearchMan, for archives which consist of
 * several files.
 *
 * @param node  The file, or the first one of several
 * @param type  Gets the name of the format
 *
 * @return The archive, or nullptr if no format fits
 */
Archive *openAnyArchive(const FSNode &node, String &type);

} // End of namespace Common

#endif
