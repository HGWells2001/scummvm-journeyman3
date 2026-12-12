/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "journeyman3/archive.h"
#include "common/endian.h"
#include "common/path.h"
#include "common/substream.h"
#include "common/util.h"
#include "graphics/managed_surface.h"

namespace Journeyman3 {

Common::Path gogNodeArchivePath(const Common::Path &root, const char *roomTag) {
	const Common::String name = Common::String::format("%snodes.arc", roomTag);
	if (strcmp(roomTag, "TD") == 0)
		return root.join("J3data").appendComponent(name);
	return root.join("data").appendComponent(roomTag).appendComponent(name);
}

bool ImageArchive::readIndex(Common::SeekableReadStream &file, ImageKind kind) {
	_members.clear();
	_hasNodeImages = false;
	const int64 size = file.size();
	if (size < 4 || size > 0xffffffff || !file.seek(0))
		return false;

	const bool bitmap = kind == ImageKind::kBitmap;
	const uint recordSize = bitmap ? 4 : 20;
	const uint minPayload = bitmap ? 14 : 5;
	const uint32 count = file.readUint32LE();
	if (file.err() || !count || count > (size - 4) / (recordSize + minPayload))
		return false;

	Common::Array<Member> members;
	members.reserve(count);
	uint32 expected = 4 + recordSize * count;
	for (uint32 i = 0; i < count; ++i) {
		const uint32 entry = 4 + recordSize * i;
		if (!file.seek(entry))
			return false;
		const uint32 begin = file.readUint32LE();
		const uint64 end = bitmap && i + 1 == count ? size :
		                   bitmap ? file.readUint32LE() : uint64(begin) + file.readUint32LE();
		if (file.err() || begin != expected || end < uint64(begin) + minPayload || end > uint64(size))
			return false;

		NodeImage image = {};
		if (!bitmap) {
			image.key = file.readSint16LE();
			image.x = file.readSint16LE();
			image.y = file.readSint16LE();
			image.frames = file.readSint16LE();
			image.frameRate = file.readSint16LE();
			if (file.err())
				return false;
		}

		byte header[6];
		if (!file.seek(begin) || file.read(header, bitmap ? 6 : 3) != (bitmap ? 6u : 3u))
			return false;
		if (bitmap) {
			if (header[0] != 'B' || header[1] != 'M' || READ_LE_UINT32(header + 2) != end - begin)
				return false;
		} else {
			if (header[0] != 0xff || header[1] != 0xd8 || header[2] != 0xff ||
			    !file.seek(end - 2) || file.readUint16BE() != 0xffd9 || file.err())
				return false;
		}

		expected = end;
		members.push_back(Member{begin, expected, image});
	}

	if (expected != size)
		return false;
	_members.swap(members);
	_hasNodeImages = !bitmap;
	return true;
}

Common::SeekableReadStream *ImageArchive::openMember(Common::SeekableReadStream &file, uint index) const {
	if (index >= _members.size())
		return nullptr;
	const Member &member = _members[index];
	return new Common::SafeSeekableSubReadStream(&file, member.begin, member.end);
}

const NodeImage *ImageArchive::nodeImage(uint index) const {
	return _hasNodeImages && index < _members.size() ? &_members[index].image : nullptr;
}

int ImageArchive::findImage(int16 key) const {
	if (_hasNodeImages) {
		for (uint index = 0; index < _members.size(); ++index)
			if (_members[index].image.key == key)
				return int(index);
	}
	return -1;
}

bool decodeMonochromeBitmap(Common::SeekableReadStream &file, Graphics::ManagedSurface &surface) {
	byte header[62];
	if (!file.seek(0) || file.read(header, sizeof(header)) != sizeof(header))
		return false;
	const uint32 pixels = READ_LE_UINT32(header + 10);
	const int32 width = READ_LE_INT32(header + 18);
	const int32 height = READ_LE_INT32(header + 22);
	const uint32 colors = READ_LE_UINT32(header + 46);
	if (header[0] != 'B' || header[1] != 'M' || READ_LE_UINT32(header + 14) != 40 ||
	    READ_LE_UINT16(header + 26) != 1 || READ_LE_UINT16(header + 28) != 1 ||
	    READ_LE_UINT32(header + 30) != 0 || (colors != 0 && colors != 2) ||
	    width <= 0 || width > 4096 || height == 0 || height < -4096 || height > 4096 ||
	    pixels < sizeof(header))
		return false;

	const uint rows = ABS(height);
	const uint rowBytes = ((width + 31) / 32) * 4;
	if (int64(pixels) + int64(rowBytes) * rows > file.size() || !file.seek(pixels))
		return false;

	Graphics::ManagedSurface decoded(width, rows);
	const byte palette[] = {header[56], header[55], header[54], header[60], header[59], header[58]};
	decoded.setPalette(palette, 0, 2);
	Common::Array<byte> row(rowBytes);
	for (uint y = 0; y < rows; ++y) {
		if (file.read(&row[0], rowBytes) != rowBytes)
			return false;
		byte *target = static_cast<byte *>(decoded.getBasePtr(0, height > 0 ? rows - 1 - y : y));
		for (int x = 0; x < width; ++x)
			target[x] = (row[x / 8] >> (7 - x % 8)) & 1;
	}
	surface = Common::move(decoded);
	return true;
}

} // namespace Journeyman3
