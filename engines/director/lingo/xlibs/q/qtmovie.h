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

#ifndef DIRECTOR_LINGO_XLIBS_QTMOVIE_H
#define DIRECTOR_LINGO_XLIBS_QTMOVIE_H

namespace Video {
class VideoDecoder;
}

namespace Director {

class Window;

namespace QTMovie {

extern const char *const xlibName;
extern const XlibFileDesc fileNames[];

void open(ObjectType type, const Common::Path &path);
void close(ObjectType type);

// The next frame directly on the stage or in another window
void showFrame(Video::VideoDecoder &video, Window *window, const Common::Rect &rect, const Common::Rect &clip = Common::Rect());

void m_qtmovie(int nargs);

} // End of namespace QTMovie

} // End of namespace Director

#endif
