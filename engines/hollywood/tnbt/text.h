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

#ifndef HOLLYWOOD_TNBT_TEXT_H
#define HOLLYWOOD_TNBT_TEXT_H

#include "common/array.h"
#include "common/ustr.h"

namespace Hollywood {
namespace NextBigThing {

// RESOURCE.003 stores the sorted text ids, followed by a fixed-size record for each text.
class TextStore {
public:
	bool load();
	Common::U32String get(uint room, uint group, uint index) const;

private:
	enum { kTextSize = 401, kRecordSize = 403 };

	Common::Array<uint32> _ids;
	Common::Array<byte> _records;
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
