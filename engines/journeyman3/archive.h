/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_ARCHIVE_H
#define JOURNEYMAN3_ARCHIVE_H

#include "common/array.h"
#include "common/scummsys.h"

namespace Common {
class FSNode;
class SeekableReadStream;
}

namespace Graphics {
class ManagedSurface;
}

namespace Journeyman3 {

bool decodeMonochromeBitmap(Common::SeekableReadStream &file, Graphics::ManagedSurface &surface);

enum class ImageKind { kBitmap, kJpeg };

struct NodeImage {
	int16 key;
	int16 x;
	int16 y;
	int16 frames;
	int16 frameRate;
};

Common::FSNode gogNodeArchive(const Common::FSNode &root, const char *roomTag);

class ImageArchive {
public:
	bool readIndex(Common::SeekableReadStream &file, ImageKind kind);
	uint count() const { return _members.size(); }
	const NodeImage *nodeImage(uint index) const;
	int findImage(int16 key) const;
	Common::SeekableReadStream *openMember(Common::SeekableReadStream &file, uint index) const;

private:
	struct Member {
		uint32 begin;
		uint32 end;
		NodeImage image;
	};
	Common::Array<Member> _members;
	bool _hasNodeImages = false;
};

} // namespace Journeyman3

#endif
