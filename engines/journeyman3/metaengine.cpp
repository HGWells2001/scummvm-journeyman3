/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "base/plugins.h"
#include "common/config-manager.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/ptr.h"
#include "common/textconsole.h"
#include "common/translation.h"
#include "common/util.h"
#include "engines/advancedDetector.h"
#include "engines/engine.h"
#include "graphics/managed_surface.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/popup.h"
#include "image/bmp.h"
#include "image/jpeg.h"
#include "journeyman3/archive.h"
#include "journeyman3/media.h"
#include "journeyman3/panorama.h"
#include "journeyman3/runtime.h"
#include "journeyman3/script.h"

namespace Journeyman3 {

namespace {

Common::Error openImageArchive(const Common::Path &path, ImageKind kind, Common::File &file, ImageArchive &archive) {
	if (!file.open(Common::FSNode(path)))
		return Common::Error(Common::kNoGameDataFoundError, path.toString());
	if (!archive.readIndex(file, kind))
		return Common::Error(Common::kReadingFailed, path.toString());
	return Common::kNoError;
}

Common::Error verifyImageArchive(const Common::Path &path, ImageKind kind, uint &total) {
	Common::File file;
	ImageArchive archive;
	const Common::Error opened = openImageArchive(path, kind, file, archive);
	if (opened.getCode() != Common::kNoError)
		return opened;

	Image::BitmapDecoder bmp;
	Image::JPEGDecoder jpeg;
	Image::ImageDecoder &decoder = kind == ImageKind::kBitmap ?
	                               static_cast<Image::ImageDecoder &>(bmp) : static_cast<Image::ImageDecoder &>(jpeg);
	for (uint i = 0; i < archive.count(); ++i) {
		if (kind == ImageKind::kJpeg && archive.findImage(archive.nodeImage(i)->key) != int(i))
			return Common::Error(Common::kReadingFailed, "Duplicate JPEG node image ID");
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
				"%s, member %u", path.toString().c_str(), i));
	}
	total += archive.count();
	return Common::kNoError;
}

} // namespace

class JourneymanEngine final : public Engine {
public:
	explicit JourneymanEngine(OSystem *system) : Engine(system) {}
	bool hasFeature(EngineFeature feature) const override {
		return feature == kSupportsSavingDuringRuntime || feature == kSupportsLoadingDuringRuntime ||
		       feature == kSupportsChangingOptionsDuringRuntime || Engine::hasFeature(feature);
	}
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override {
		return _runtime && _runtime->canSaveFromMenu();
	}
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override {
		return _runtime && _runtime->canLoadFromMenu();
	}
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave) override {
		return _runtime ? _runtime->writeSave(*stream) : Common::kWritingFailed;
	}
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override {
		return _runtime ? _runtime->readSave(*stream) : Common::kReadingFailed;
	}

	bool copyTransitionThumbnail(Graphics::Surface &target) const {
		return _runtime && _runtime->copyTransitionThumbnail(target);
	}

	Common::Error run() override {
		const Common::FSNode root(ConfMan.getPath("path"));
		Common::File pe;
		if (!pe.open(root.getChild("Legacy.exe")))
			return Common::Error(Common::kNoGameDataFoundError, "Legacy.exe");
		Common::Array<Room> rooms;
		Common::Array<SoundResource> sounds;
		Common::Array<NarrativeCue> narrativeCues;
		Common::Array<TimePosition> timePositions;
		Common::Array<SoundPanPoint> soundPan;
		ArtifactTables artifacts;
		CursorTables cursors;
		if (!loadGogScripts(pe, rooms, sounds, narrativeCues, timePositions, soundPan, artifacts, cursors))
			return Common::Error(Common::kReadingFailed, "Legacy.exe script data");

		const int mode = ConfMan.getInt("boot_param");
		if (mode == 0) {
			// A launcher entry can still point to a folder from which data was removed.
			const Common::Error data = checkImageArchives(root.getPath(), rooms);
			if (data.getCode() != Common::kNoError) {
				warning("Journeyman 3: %s", data.getDesc().c_str());
				return data;
			}
			int saveSlot = ConfMan.hasKey("save_slot") ? ConfMan.getInt("save_slot") : -1;
			bool playIntro = saveSlot < 0;
			for (;;) {
				GogRuntime runtime(root, *_system, rooms, sounds, narrativeCues, timePositions, soundPan, artifacts, cursors);
				_runtime = &runtime;
				const Common::Error result = runtime.start(false, false, *this, saveSlot, false, playIntro);
				_runtime = nullptr;
				if (result.getCode() != Common::kNoError || !runtime.restartRequested())
					return result;
				saveSlot = -1;
				playIntro = false;
			}
		}
		if ((mode >= 3 && mode <= 44) || (mode >= 46 && mode <= 50) || (mode >= 52 && mode <= 74)) {
			GogRuntime runtime(root, *_system, rooms, sounds, narrativeCues, timePositions, soundPan, artifacts, cursors);
			_runtime = &runtime;
			Common::Error result;
			if (mode == 6)
				result = runtime.verifyWalkStops();
			else if (mode == 7)
				result = runtime.verifyAtlantisFerry();
			else if (mode == 8)
				result = runtime.verifyAtlantisIdentity();
			else if (mode == 9)
				result = runtime.verifyElDoradoWheels();
			else if (mode == 10)
				result = runtime.verifyElDoradoTemple();
			else if (mode == 11)
				result = runtime.verifyElDoradoDialoguePickup();
			else if (mode == 12)
				result = runtime.verifyWalkAcrossRooms();
			else if (mode == 13 || mode == 14 || mode == 25)
				result = runtime.verifyElDoradoDisguiseJourney(mode != 13, mode == 25);
			else if (mode == 15 || mode == 32)
				result = runtime.verifyAtlantisIdentityExchange(mode == 32);
			else if (mode == 16)
				result = runtime.verifyClosingCinematics();
			else if (mode == 17)
				result = runtime.verifyElDoradoArtifactReturn();
			else if (mode == 18)
				result = runtime.verifySaveRestore(*this);
			else if (mode == 19 || mode == 33 || mode == 52)
				result = runtime.verifyShangriLaArtifactReturn(mode == 33, mode == 52);
			else if (mode == 20)
				result = runtime.verifyAtlantisArtifactReturn();
			else if (mode == 21)
				result = runtime.verifyAtlantisReturnTrip();
			else if (mode == 22 || mode == 23 || mode == 27)
				result = runtime.verifyShangriLaWheels(mode != 22, mode == 27);
			else if (mode == 24 || mode == 26)
				result = runtime.verifyShangriLaTunnelGate(mode == 26);
			else if (mode == 28)
				result = runtime.verifyAtlantisIslandArtifact();
			else if (mode == 29 || mode == 31)
				result = runtime.verifyAtlantisArthurClue(mode == 31);
			else if (mode == 30)
				result = runtime.verifyAtlantisWaterways();
			else if (mode == 34 || mode == 39)
				result = runtime.verifyAtlantisIslandAndWaterways(mode == 39);
			else if (mode == 35)
				result = runtime.verifyThreeArtifactsAndCredits();
			else if (mode == 36 || mode == 40)
				result = runtime.verifyShangriLaIdentity36(mode == 40);
			else if (mode == 37)
				result = runtime.verifyShangriLaIdentity38();
			else if (mode == 38)
				result = runtime.verifyShangriLaIdentity40();
			else if (mode == 41 || mode == 42)
				result = runtime.verifyAtlantisCanalDisguise(mode == 42);
			else if (mode == 43)
				result = runtime.verifyAtlantisReleasedGuard();
			else if (mode == 44)
				result = runtime.verifyShangriLaGateConversation();
			else if (mode == 46)
				result = runtime.verifyShangriLaGateToWheels();
			else if (mode == 47)
				result = runtime.verifyShangriLaFinalJourney();
			else if (mode == 49)
				result = runtime.verifySavedArtifactJourney(*this, ConfMan.hasKey("save_slot") ? ConfMan.getInt("save_slot") : -1);
			else if (mode == 50 || mode == 55)
				result = runtime.verifyTitleCommands(*this, mode == 55);
			else if (mode == 53)
				result = runtime.verifyTimeFlybys();
			else if (mode == 54)
				result = runtime.verifyArthurOptions(*this);
			else if (mode == 56)
				result = runtime.verifyContextCursors();
			else if (mode == 57)
				result = runtime.verifyOptionalPuzzlePickups();
			else if (mode >= 58 && mode <= 63)
				result = runtime.verifyThreeArtifactsAndCredits(mode - 57);
			else if (mode >= 64 && mode <= 68)
				result = runtime.verifyDialogueCatalog(mode - 64);
			else if (mode == 69)
				result = runtime.verifyOptionalDialogues();
			else if (mode == 70)
				result = runtime.verifyNarrativeDialogueStates();
			else if (mode == 71)
				result = runtime.verifyElDoradoCloseUpDialogues();
			else if (mode == 72 || mode == 73)
				result = runtime.start(true, true, *this, -1, true, true, mode - 71);
			else if (mode == 74)
				result = runtime.verifyMovieTransitions();
			else
				result = mode == 3 ? runtime.playLogoActions() : runtime.start(true, mode == 4 || mode == 48, *this, -1, mode == 48, mode == 48);
			_runtime = nullptr;
			if (result.getCode() != Common::kNoError)
				warning("Journeyman 3 test mode %d: %s", mode, result.getDesc().c_str());
			return result;
		}
		if (mode == 2 || mode == 51) {
			MediaSummary summary;
			const Common::Error result = verifyGogMedia(root, rooms, summary, mode == 51);
			if (result.getCode() != Common::kNoError)
				return result;
			debug("Journeyman 3 media check: %u AIFF, %u PCM samples, %u MOV first frames, %u MOV without video, %u MOV missing header",
			      summary.aiff, summary.aiffSamples, summary.moviesWithVideo, summary.moviesWithoutVideo, summary.moviesMissingHeader);
			debug("Journeyman 3 movie ranges: %u with video, %u audio only, %u visual ends at file boundary",
			      summary.visualRanges, summary.audioRanges, summary.rangesWithClippedEnd);
			if (mode == 51) {
				debug("Journeyman 3 full video check: %u frames decoded in %u MOV files",
				      summary.decodedVideoFrames, summary.moviesWithVideo);
				debug("Journeyman 3 full movie audio check: %u tracks, %llu PCM samples",
				      summary.decodedMovieAudioTracks, (unsigned long long)summary.decodedMovieAudioSamples);
			}
			return Common::kNoError;
		}
		if (mode != 1)
			return Common::Error(Common::kUnsupportedGameidError,
				"Journeyman 3 is under development. Use --boot-param=1 to verify the original data.");

		if (!testScriptInterpreter() || !testPanoramaProjection())
			return Common::Error(Common::kUnknownError, "Journeyman 3 interpreter self-test");

		uint bmps = 0, jpegs = 0;
		Common::Error result = verifyImageArchive(root.getPath().join("graph.arc"), ImageKind::kBitmap, bmps);
		if (result.getCode() != Common::kNoError)
			return result;
		for (const Room &room : rooms) {
			if (strcmp(room.archiveTag, "XX") == 0)
				continue;
			result = verifyImageArchive(gogNodeArchivePath(root.getPath(), room.archiveTag), ImageKind::kJpeg, jpegs);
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

		uint ambient = 0, walkStops = 0, actors = 0, menus = 0, options = 0;
		for (const Room &room : rooms) {
			ambient += room.ambience.size();
			walkStops += room.walkStops.size();
			actors += room.conversations.size();
			for (const Conversation &conversation : room.conversations)
				for (const ConversationRule &rule : conversation.rules) {
					menus += rule.menus.size();
					for (const ConversationMenu &menu : rule.menus)
						options += menu.options.size();
				}
		}
		debug("Journeyman 3 sound catalog: %u resources, %u ambient entries", sounds.size(), ambient);
		debug("Journeyman 3 walk stop catalog: %u rules", walkStops);
		debug("Journeyman 3 conversation catalog: %u actors, %u menus, %u options", actors, menus, options);
		debug("Journeyman 3 GOG check: %u rooms, %u nodes, %u rules, %u interactions, %u actions, %u BMP, %u JPEG",
		      rooms.size(), nodes, rules, interactions, actions, bmps, jpegs);
		return Common::kNoError;
	}

private:
	static Common::Error checkImageArchives(const Common::Path &root, const Common::Array<Room> &rooms) {
		Common::File graph;
		ImageArchive images;
		const Common::Error opened = openImageArchive(root.join("graph.arc"), ImageKind::kBitmap, graph, images);
		if (opened.getCode() != Common::kNoError)
			return opened;
		for (const Room &room : rooms) {
			if (strcmp(room.archiveTag, "XX") == 0)
				continue;
			Common::File file;
			ImageArchive nodes;
			const Common::Error checked = openImageArchive(gogNodeArchivePath(root, room.archiveTag), ImageKind::kJpeg, file, nodes);
			if (checked.getCode() != Common::kNoError)
				return checked;
		}
		return Common::kNoError;
	}

	GogRuntime *_runtime = nullptr;
};

class JourneyOptionsWidget final : public GUI::OptionsContainerWidget {
public:
	JourneyOptionsWidget(GUI::GuiObject *boss, const Common::String &name, const Common::String &target)
		: OptionsContainerWidget(boss, name, "Journeyman3GameOptions", target) {
		_flybys = new GUI::CheckboxWidget(widgetsBoss(), _dialogLayout + ".Flybys", _("Play time-jump fly-through movies"));
		_cue = new GUI::CheckboxWidget(widgetsBoss(), _dialogLayout + ".ArthurCue", _("Play a sound when Arthur has a comment"));
		new GUI::StaticTextWidget(widgetsBoss(), _dialogLayout + ".ArthurLabel", _("Arthur comments"));
		_comments = new GUI::PopUpWidget(widgetsBoss(), _dialogLayout + ".ArthurMode");
		_comments->appendEntry(_("Normal"), uint32(ArthurMode::kNormal));
		_comments->appendEntry(_("Chatty"), uint32(ArthurMode::kChatty));
		_comments->appendEntry(_("Quiet"), uint32(ArthurMode::kQuiet));
	}

	void load() override {
		_flybys->setState(ConfMan.getBool("time_flybys", _domain));
		_cue->setState(ConfMan.getBool("arthur_comment_cue", _domain));
		const int setting = ConfMan.getInt("arthur_comments", _domain);
		_comments->setSelectedTag(CLIP<int>(setting, int(ArthurMode::kNormal), int(ArthurMode::kQuiet)));
	}

	bool save() override {
		ConfMan.setBool("time_flybys", _flybys->getState(), _domain);
		ConfMan.setBool("arthur_comment_cue", _cue->getState(), _domain);
		ConfMan.setInt("arthur_comments", _comments->getSelectedTag(), _domain);
		return true;
	}

private:
	void defineLayout(GUI::ThemeEval &layouts, const Common::String &layoutName, const Common::String &overlayedLayout) const override {
		layouts.addDialog(layoutName, overlayedLayout);
		layouts.addLayout(GUI::ThemeLayout::kLayoutVertical).addPadding(0, 0, 0, 0);
		layouts.addWidget("Flybys", "Checkbox");
		layouts.addLayout(GUI::ThemeLayout::kLayoutHorizontal).addPadding(0, 0, 0, 0);
		layouts.addWidget("ArthurLabel", "OptionsLabel");
		layouts.addWidget("ArthurMode", "PopUp").closeLayout();
		layouts.addWidget("ArthurCue", "Checkbox");
		layouts.closeLayout().closeDialog();
	}

	GUI::CheckboxWidget *_flybys;
	GUI::CheckboxWidget *_cue;
	GUI::PopUpWidget *_comments;
};

class JourneyMetaEngine final : public AdvancedMetaEngine<ADGameDescription> {
public:
	const ADExtraGuiOptionsMap *getAdvancedExtraGuiOptions() const override {
		static const ADExtraGuiOptionsMap options[] = {
			{ GUIO_GAMEOPTIONS1, { _s("Play time-jump fly-through movies"),
			                      _s("Show the original fly-through when you select a time destination."),
			                      "time_flybys", true, 0, 0 } },
			AD_EXTRA_GUI_OPTIONS_TERMINATOR
		};
		return options;
	}
	const char *getName() const override { return "journeyman3"; }

	void registerDefaultSettings(const Common::String &target) const override {
		MetaEngine::registerDefaultSettings(target);
		ConfMan.registerDefault("arthur_comments", int(ArthurMode::kNormal));
		ConfMan.registerDefault("arthur_comment_cue", true);
	}

	GUI::OptionsContainerWidget *buildEngineOptionsWidget(GUI::GuiObject *boss, const Common::String &name,
	                                                    const Common::String &target) const override {
		return new JourneyOptionsWidget(boss, name, target);
	}

	void getSavegameThumbnail(Graphics::Surface &thumb) override {
		if (g_engine && g_engine->getMetaEngine() == this &&
		    static_cast<const JourneymanEngine *>(g_engine)->copyTransitionThumbnail(thumb))
			return;
		MetaEngine::getSavegameThumbnail(thumb);
	}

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
