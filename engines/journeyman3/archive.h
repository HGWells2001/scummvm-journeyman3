/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_ARCHIVE_H
#define JOURNEYMAN3_ARCHIVE_H

#include "common/array.h"
#include "common/scummsys.h"

namespace Common {
class SeekableReadStream;
}

namespace Graphics {
class ManagedSurface;
}

namespace Journeyman3 {

bool decodeMonochromeBitmap(Common::SeekableReadStream &file, Graphics::ManagedSurface &surface);

enum class ImageKind { kBitmap, kJpeg };

class ImageArchive {
public:
	bool readIndex(Common::SeekableReadStream &file, ImageKind kind);
	uint count() const { return _members.size(); }
	Common::SeekableReadStream *openMember(Common::SeekableReadStream &file, uint index) const;

private:
	struct Member {
		uint32 begin;
		uint32 end;
	};
	Common::Array<Member> _members;
};

} // namespace Journeyman3

#endif
