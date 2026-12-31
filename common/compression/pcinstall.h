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

#ifndef COMMON_COMPRESSION_PCINSTALL_H
#define COMMON_COMPRESSION_PCINSTALL_H

namespace Common {

class Archive;
class SeekableReadStream;

/**
 * Open the archive of a setup program made with PC-Install by 20/20 Software.
 *
 * @param stream The setup program, which belongs to the archive then. It is deleted when this fails.
 *
 * @return The archive, or nullptr if there is none.
 */
Archive *createPCInstallArchive(SeekableReadStream *stream);

} // End of namespace Common

#endif
