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

#ifndef COMPRESSION_VISE_H
#define COMPRESSION_VISE_H

/**
 * @file
 * Installer VISE decompressor used in engines:
 * - director
 * - mtropolis
 */

#include "common/archive.h"

namespace Common {

// Loads a Macintosh Installer VISE archive from a stream, which belongs to the archive then
Common::Archive *createMacVISEArchive(Common::SeekableReadStream *stream);

// The same for an archive of several files, in their order. Missing ones are nullptr
Common::Archive *createMacVISEArchive(const Common::Array<Common::SeekableReadStream *> &parts);

// Loads an Installer VISE archive from a setup program for Windows, which belongs to the archive then
Common::Archive *createWindowsVISEArchive(Common::SeekableReadStream *stream);

} // End of namespace Common

#endif // COMPRESSION_VISE_H
