/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "base/plugins.h"
#include "common/config-manager.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/ptr.h"
#include "common/textconsole.h"
#include "engines/advancedDetector.h"
#include "engines/engine.h"
#include "graphics/managed_surface.h"
#include "image/bmp.h"
#include "image/jpeg.h"
#include "journeyman3/archive.h"
#include "journeyman3/media.h"
#include "journeyman3/script.h"

namespace Journeyman3 {

namespace {

const char *const kNodeDirectories[] = {
	"AD", "AI", "AL", "AP", "AS", "AT", "AU", "AW",
	"EA", "ED", "EF", "EP", "ET", "SA", "SB", "SG",
	"SH", "SK", "SP", "SR", "SS", "ST", "TX"
};

Common::Error verifyImageArchive(const Common::FSNode &node, ImageKind kind, uint &total) {
	Common::File file;
	if (!file.open(node))
		return Common::Error(Common::kNoGameDataFoundError, node.getPath().toString());
	ImageArchive archive;
	if (!archive.readIndex(file, kind))
		return Common::Error(Common::kReadingFailed, node.getPath().toString());

	Image::BitmapDecoder bmp;
	Image::JPEGDecoder jpeg;
	Image::ImageDecoder &decoder = kind == ImageKind::kBitmap ?
	                               static_cast<Image::ImageDecoder &>(bmp) : static_cast<Image::ImageDecoder &>(jpeg);
	for (uint i = 0; i < archive.count(); ++i) {
		Common::ScopedPtr<Common::SeekableReadStream> member(archive.openMember(file, i));
		bool decoded = false;
		if (member && kind == ImageKind::kBitmap && member->seek(28) && member->readUint16LE() == 1) {
			Graphics::ManagedSurface mono;
			decoded = decodeMonochromeBitmap(*member, mono);
		} else if (member && member->seek(0)) {
			decoded = decoder.loadStream(*member) && decoder.getSurface();
		}
		if (!decoded)
			return Common::Error(Common::kReadingFailed, Common::String::format(
				"%s, member %u", node.getPath().toString().c_str(), i));
	}
	total += archive.count();
	return Common::kNoError;
}

} // namespace

class JourneymanEngine final : public Engine {
public:
	explicit JourneymanEngine(OSystem *system) : Engine(system) {}

	Common::Error run() override {
		const Common::FSNode root(ConfMan.getPath("path"));
		Common::File pe;
		if (!pe.open(root.getChild("Legacy.exe")))
			return Common::Error(Common::kNoGameDataFoundError, "Legacy.exe");
		Common::Array<Room> rooms;
		if (!loadGogScripts(pe, rooms))
			return Common::Error(Common::kReadingFailed, "Legacy.exe script data");

		const int mode = ConfMan.getInt("boot_param");
		if (mode == 2) {
			MediaSummary summary;
			const Common::Error result = verifyGogMedia(root, summary);
			if (result.getCode() != Common::kNoError)
				return result;
			debug("Journeyman 3 media check: %u AIFF, %u PCM samples, %u MOV first frames, %u MOV without video, %u MOV missing header",
			      summary.aiff, summary.aiffSamples, summary.moviesWithVideo, summary.moviesWithoutVideo, summary.moviesMissingHeader);
			return Common::kNoError;
		}
		if (mode != 1)
			return Common::Error(Common::kUnsupportedGameidError,
				"Journeyman 3 is under development. Use --boot-param=1 to verify the original data.");

		if (!testScriptInterpreter())
			return Common::Error(Common::kUnknownError, "Journeyman 3 interpreter self-test");

		uint bmps = 0, jpegs = 0;
		Common::Error result = verifyImageArchive(root.getChild("graph.arc"), ImageKind::kBitmap, bmps);
		if (result.getCode() != Common::kNoError)
			return result;
		result = verifyImageArchive(root.getChild("J3data").getChild("TDnodes.arc"), ImageKind::kJpeg, jpegs);
		if (result.getCode() != Common::kNoError)
			return result;

		const Common::FSNode data = root.getChild("data");
		for (const char *directory : kNodeDirectories) {
			const auto name = Common::String::format("%snodes.arc", directory);
			result = verifyImageArchive(data.getChild(directory).getChild(name), ImageKind::kJpeg, jpegs);
			if (result.getCode() != Common::kNoError)
				return result;
		}

		uint nodes = 0, rules = 0, interactions = 0, actions = 0;
		for (const Room &room : rooms) {
			nodes += room.nodes.size();
			for (const Node &node : room.nodes) {
				rules += node.rules.size();
				interactions += node.interactions.size();
				for (const Rule &rule : node.rules)
					actions += rule.actions.size();
				for (const Interaction &interaction : node.interactions)
					actions += interaction.actions.size();
			}
		}

		debug("Journeyman 3 GOG check: %u rooms, %u nodes, %u rules, %u interactions, %u actions, %u BMP, %u JPEG",
		      rooms.size(), nodes, rules, interactions, actions, bmps, jpegs);
		return Common::kNoError;
	}
};

class JourneyMetaEngine final : public AdvancedMetaEngine<ADGameDescription> {
public:
	const char *getName() const override { return "journeyman3"; }

	Common::Error createInstance(OSystem *system, Engine **engine, const ADGameDescription *) const override {
		*engine = new JourneymanEngine(system);
		return Common::kNoError;
	}
};

} // namespace Journeyman3

#if PLUGIN_ENABLED_DYNAMIC(JOURNEYMAN3)
REGISTER_PLUGIN_DYNAMIC(JOURNEYMAN3, PLUGIN_TYPE_ENGINE, Journeyman3::JourneyMetaEngine);
#else
REGISTER_PLUGIN_STATIC(JOURNEYMAN3, PLUGIN_TYPE_ENGINE, Journeyman3::JourneyMetaEngine);
#endif
