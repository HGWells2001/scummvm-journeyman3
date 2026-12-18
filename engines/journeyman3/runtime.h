/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef JOURNEYMAN3_RUNTIME_H
#define JOURNEYMAN3_RUNTIME_H

#include "audio/mixer.h"
#include "common/error.h"
#include "common/fs.h"
#include "graphics/managed_surface.h"
#include "journeyman3/script.h"

class OSystem;
class Engine;

namespace Audio {
class RewindableAudioStream;
class SeekableAudioStream;
}

namespace Common {
struct Event;
class SeekableReadStream;
class WriteStream;
}

namespace Journeyman3 {

class PanoramaProjection;
struct MoviePlayback;
struct MoviePresentation;
struct MovieWalk;

enum class ArthurMode { kNormal, kChatty, kQuiet };

class GogRuntime final : public ScriptState::Host {
public:
	GogRuntime(const Common::FSNode &root, OSystem &system, const Common::Array<Room> &rooms,
	           const Common::Array<SoundResource> &sounds, const Common::Array<NarrativeCue> &narrativeCues,
	           const Common::Array<TimePosition> &timePositions, const Common::Array<SoundPanPoint> &soundPan,
	           const ArtifactTables &artifacts, const CursorTables &cursors);
	~GogRuntime() override;

	Common::Error playLogoActions();
	Common::Error verifyMovieTransitions();
	Common::Error verifyClosingCinematics();
	Common::Error verifyContextCursors();
	Common::Error verifyOptionalPuzzlePickups();
	Common::Error verifyDialogueCatalog(uint shard);
	Common::Error verifyOptionalDialogues();
	Common::Error verifyNarrativeDialogueStates();
	Common::Error verifyElDoradoCloseUpDialogues();
	Common::Error verifyThreeArtifactsAndCredits(int permutation = 0);
	bool copyTransitionThumbnail(Graphics::Surface &target) const;
	Common::Error verifyElDoradoArtifactReturn();
	Common::Error verifyShangriLaArtifactReturn(bool fromDoors, bool withLotus = false);
	Common::Error verifyShangriLaWheels(bool approach, bool visitBalcony);
	Common::Error verifyShangriLaTunnelGate(bool fromArrival);
	Common::Error verifyShangriLaIdentity36(bool findClues);
	Common::Error verifyShangriLaGateConversation();
	Common::Error verifyShangriLaGateToWheels();
	Common::Error verifyShangriLaFinalJourney();
	Common::Error verifyShangriLaIdentity38();
	Common::Error verifyShangriLaIdentity40();
	Common::Error verifyAtlantisArtifactReturn();
	Common::Error verifyAtlantisIslandArtifact();
	Common::Error verifyAtlantisArthurClue(bool openRocks);
	Common::Error verifyAtlantisWaterways();
	Common::Error verifyAtlantisReleasedGuard();
	Common::Error verifyAtlantisIslandAndWaterways(bool fromCity);
	Common::Error verifyAtlantisCanalDisguise(bool continueToShangriLa);
	Common::Error verifyWalkStops();
	Common::Error verifyAtlantisFerry();
	Common::Error verifyAtlantisReturnTrip();
	Common::Error verifyAtlantisIdentity();
	Common::Error verifyAtlantisIdentityExchange(bool firstArtifact);
	Common::Error verifyElDoradoWheels();
	Common::Error verifyElDoradoTemple();
	Common::Error verifyElDoradoDialoguePickup();
	Common::Error verifyWalkAcrossRooms();
	Common::Error verifyElDoradoDisguiseJourney(bool continuous, bool revisit = false);
	Common::Error start(bool verifyPrefix, bool unpacedNarrative, Engine &engine, int saveSlot, bool verifyEnd,
	                    bool playIntro = false, uint dialogueRoute = 0);
	Common::Error verifySavedArtifactJourney(Engine &engine, int saveSlot);
	Common::Error verifyTitleCommands(Engine &engine, bool playIntro = false);
	Common::Error verifyTimeFlybys();
	Common::Error verifyArthurOptions(Engine &engine);
	bool restartRequested() const { return _restartRequested; }
	bool canLoadFromMenu() const;
	bool canSaveFromMenu() const;
	Common::Error writeSave(Common::WriteStream &stream) const;
	Common::Error readSave(Common::SeekableReadStream &stream);
	Common::Error verifySaveRestore(Engine &engine);

private:
	void initGameScreen();
	void setCursorShape(int16 shape);
	void updateSceneCursor();
	int16 interactionCursor(const Interaction &interaction);
	struct Overlay {
		Graphics::ManagedSurface image;
		Common::Point position;
		int16 condition;
		uint frames;
		uint frameRate;
		uint32 start = 0;
		bool oneShot = false;
		bool signedDirection = false;
		bool indexed = false;
		bool playing = false;
	};

	struct LightCue {
		int16 x, y, brightness;
	};

	struct Lightning {
		int16 minDelay, maxDelay;
		int16 minStrength, maxStrength;
		int16 minDuration, maxDuration;
	};

	struct AmbientCue {
		int16 key, volume, angle, pan;
		bool immediate;
	};

	struct AmbientTrack {
		Audio::SoundHandle handle;
		int16 key = 0;
		int startVolume = 0;
		int targetVolume = 0;
		uint32 startTime = 0;
		uint32 duration = 0;
		int16 angle = 0;
		int16 pan = 0;
	};

	struct ConversationState {
		int16 menu = 1;
		int16 firstClip = 0;
		int16 repeatClip = 0;
		bool stop = false;
		int16 departure = 0;
		int16 room = 0;
		int16 node = 0;
		int16 arrival = 0;
		int16 departureCue = 0;
		int16 arrivalCue = 0;
		int16 arrivalCueCount = 0;
	};

	using Result = ScriptState::ActionResult;

	Result enter(int16 group, int16 room, int16 node);
	Result executeHostAction(const Action &action, ScriptState &state) override;
	Result loadImage(const Action &action);
	bool loadArtifactMasks();
	void selectArtifactMasks(const byte *(&masks)[3]) const;
	byte combineArtifactByte(const byte *const (&masks)[3], uint index) const;
	bool artifactsMatch() const;
	void drawArtifactMask(Graphics::ManagedSurface &buffer);
	Result collectItem(int16 item, bool showPickup, int16 pickupSound = 1053);
	Result playConversation(const Action &action);
	bool matchConversationRule(const ConversationRule &rule, int16 item, bool &matches);
	struct ConversationOpening {
		int16 clip;
		int16 rememberFlag;
		bool revisit;
	};
	bool selectConversationOpening(const ConversationRule &rule, int16 item, ConversationOpening &opening) const;
	Result runRoomScript(int16 group, int16 room, int16 node);
	Result playConversationTravel();
	Result playTravelSegments(const Room &room, int index, int16 cue);
	Result playConversationClip(const Conversation &conversation, int16 key);
	Result playConversationOption(const Conversation &conversation, const ConversationOption &option);
	Result playConversationAudio(Audio::SeekableAudioStream *stream, int16 first, int16 last);
	void collectConversationOptions(const ConversationRule &rule, int16 menuKey, int depth,
	                                Common::Array<const ConversationOption *> &options);
	const ConversationOption *chooseConversationOption(const Conversation &conversation,
	                                                  Common::Array<const ConversationOption *> &options,
	                                                  Result &result);
	Result openInventoryGrid();
	Result selectInventoryItem();
	bool inventoryItemPoint(int16 item, Common::Point &point) const;
	int inventoryChoiceAt(const Common::Point &point) const;
	int identityChoiceAt(const Common::Point &point) const;
	void drawPanelSelection(const Common::Rect &cell);
	void drawInventory();
	const SoundResource *findSound(int16 key) const;
	Common::String soundFilename(int16 key) const;
	Audio::RewindableAudioStream *openSound(const Common::FSNode &directory, int16 key, bool lowerCase) const;
	bool playEffect(int16 key);
	Result startSpeech(int16 key, bool optionalHint = false);
	void refreshSpeechState();
	Result waitForCondition(int16 condition);
	Result playArthurMovie(int16 clip);
	Result captureIdentity(int16 identity, int16 guard);
	Result grantIdentity(int16 value);
	Result replaceIdentity(int16 original, int16 replacement);
	Result equipIdentity(int16 identity);
	Result removeIdentity(int16 identity);
	Result openIdentityGrid();
	Result startIdentityDrag(int16 identity);
	Result showTimeBanner();
	Result openTimeDestinations();
	Result selectTimeDestination(int slot);
	bool timePanelEnabled() const;
	bool timeDestinationAvailable(int slot) const;
	int timeDestinationAt(const Common::Point &point) const;
	void captureTimePreview(int16 group);
	void drawTimePanel();
	Result jumpToTimeZone(int16 slot);
	Result playTimeArrival();
	Result playTimeDeparture(bool white = false);
	Result playTimeTransition(bool arrival, bool whiteDeparture = false);
	Result playLogo(const Action &action);
	Common::Error playGameMovie(const Common::FSNode &node, MoviePlayback &playback, const MoviePresentation &presentation);
	Result playNarrative(const Action &action);
	Result playMovieSegment(const Action &action);
	Result walkMovieSegments(const Action &action);
	bool mustStopWalking(const MovieSegment &segment);
	Result alignForMovie(const MovieSegment &segment);
	Result alignView(double pitch, double yaw);
	Result enterMovieDestination(const MovieSegment &segment, uint index);
	Result playMovieRange(const Room &room, const MovieSegment &first,
	                      const MovieSegment &last, MoviePlayback &playback,
	                      Graphics::ManagedSurface *lastFrame = nullptr, const MovieWalk *walk = nullptr,
	                      const Common::Rect *placement = nullptr,
	                      const Common::Functor1<int, void> *onFrame = nullptr);
	Result setAmbience(int level, uint32 duration);
	Result prepareAmbience(const Room &room, int16 node);
	Result selectAmbience(const Room &room, int16 key);
	Result applyAmbience(int level, uint32 duration);
	void updateAmbience();
	void positionAmbientSound(Audio::SoundHandle handle, int angle, int pan);
	void updateStinger(uint32 now);
	int randomInclusive(int min, int max);
	Result dispatchRules(const Node &node);
	Result dispatchInteraction(const Interaction &interaction);
	Result hover(const Node &node);
	Result verifyArtifactRotations(int16 target, int16 orientation, int goal);
	Common::Error runClosingPuzzle();
	bool verifiedArtifactDelivery(int previousCount) const;
	Result runArthurRules(int16 key);
	Result updateArthur();
	ArthurMode arthurMode() const;
	Result tickPanorama(const Node &node, uint32 second);
	Result handleInput(const Node &node, const Common::Event &event);
	Result verifyPanoramaPickup(const Node &node, const Interaction &hotspot);
	Result verifyInventorySelection();
	Result verifySelectItem(int16 item);
	Result verifyConversationChoices(int16 actor, const int16 *choices, uint count);
	Result verifyWheelSetting(int16 flag, int16 value);
	Common::Error runElDoradoWheels();
	Common::Error runElDoradoTemple();
	Common::Error runElDoradoDialoguePickup();
	Result verifyFirstTimeJump(const Node &departure);
	Result verifyArthurConversation();
	Result verifyFirstIdentity();
	Result verifyFirstDisguiseUse();
	Result verifyCircularWalk();
	Result verifyFirstReturn();
	Result verifyTimePanelSelection(int chosenSlot);
	Result verifyNextTimeDestination();
	Result verifySecondIdentity();
	Result verifyIdentityCapture(int16 identity, int16 guard, int16 script = 0);
	Result verifyDisguiseDrop(int16 identity);
	bool queueDialogueDisguiseDrop(const Node &node, const ConversationLabel &label);
	Result verifyElDoradoDisguises();
	Result verifySecondReturn();
	Result verifyShangriLaArrival();
	Result verifyShangriLaPassages();
	Result verifyThirdReturn();
	Result verifyAtlantisRevisit();
	Result verifyAtlantisHarbor();
	Common::Error runAtlantisFerry();
	Common::Error runAtlantisReturnTrip();
	Common::Error runAtlantisIdentityJourney();
	Common::Error runAtlantisIdentityExchange();
	Common::Error runAtlantisIdentityVariants();
	Common::Error runFirstArtifactAfterAtlantisExchange();
	Common::Error runAtlantisArtifactReturn();
	Result exchangeAtlantisCanalDisguise();
	Common::Error runShangriLaTunnelDisguise(int16 variant, int16 restored);
	Common::Error runShangriLaPalaceDisguise(bool findClues);
	Common::Error runShangriLaFromCanalDisguise();
	Common::Error runShangriLaFromTunnelToPalace();
	Common::Error runShangriLaFinalJourney();
	Common::Error runAtlantisAfterFirstArtifact();
	void saveJourneyCheckpoint(Engine &engine, int slot, const char *description);
	Result openShangriLaVillageGate();
	Result exchangeShangriLaGuardDisguise();
	Common::Error runAtlantisIslandArtifact();
	Common::Error verifyAtlantisRockGate();
	Common::Error runAtlantisArthurClue(bool openRocks);
	Common::Error runAtlantisCityFerry();
	Common::Error runAtlantisIslandAndWaterways();
	Common::Error runAtlantisWaterways();
	Result walkAtlantisIslandToPrisoner();
	Result walkAtlantisPrisonerToFerry();
	Result walkAtlantisHarborToGuard();
	Result walkAtlantisGuardToFerry();
	Common::Error runAtlantisReleasedGuard();
	Common::Error verifyShangriLaWheelApproach(bool visitBalcony);
	Common::Error runShangriLaTunnelToWheels(bool visitBalcony);
	Common::Error runShangriLaWheels(bool visitBalcony);
	Common::Error runShangriLaGateToWheels();
	Common::Error verifyShangriLaBalcony();
	Common::Error verifyShangriLaFirstDoors();
	Common::Error verifyShangriLaRemainingDoors();
	Common::Error runShangriLaArtifactReturn();
	Common::Error verifyShangriLaTunnelEntry();
	Common::Error verifyShangriLaTunnelSolution();
	Common::Error verifyShangriLaGateReward();
	Common::Error runElDoradoArtifactJourney();
	Common::Error runElDoradoDisguiseJourney(bool continuous);
	bool pointAtSceneRect(const int16 *rect, Common::Point &point);
	Result verifyWalkStep(uint opcode, int16 segment, int16 destination, bool releaseAtWaypoint, uint actionIndex = 0);
	bool scenePoint(Common::Point screen, Common::Point &position) const;
	Result dragPanoramaLine(Common::Point anchor, int16 target, int16 minPitch, int16 maxPitch);
	void queuePanoramaLineTestMove();
	const Interaction *hitTest(const Node &node, int16 disguise = -1, bool portraitDrag = true);
	enum class MenuCommand { kNone, kQuit, kLoad, kOptions, kTitle, kScummVM };
	Result runMenuCommand(Engine &engine);
	Common::Error runMenu(Engine &engine);
	void trackInput(const Common::Event &event);
	void turnPanorama(double yaw, double pitch);
	void advancePanoramaDrag(double seconds);
	bool waitForInputOrTime(uint32 millis, bool waitForMouseRelease);
	bool hasViewport() const;
	int overlayFrame(Overlay &overlay, uint32 now);
	void present(int black = 0, int white = 0);
	void drawInterfacePanels();
	void updateLightning();
	void presentPanorama(double fov = 90, int white = 0, int black = 0);
	PanoramaProjection panoramaProjection(double fov = 90) const;
	bool loadInterfacePanels();

	const Common::FSNode _root;
	OSystem &_system;
	const Common::Array<Room> &_rooms;
	const Common::Array<SoundResource> &_sounds;
	const Common::Array<NarrativeCue> &_narrativeCues;
	Common::Array<TimePosition> _timePositions;
	const Common::Array<SoundPanPoint> &_soundPan;
	const ArtifactTables &_artifacts;
	const CursorTables &_cursorTables;
	Common::Array<Common::Array<byte>> _artifactMasks;
	Graphics::ManagedSurface _artifactTexture;
	Graphics::ManagedSurface _transitionThumbnail;
	Common::Rect _artifactRect;
	int16 _artifactCondition = 0;
	bool _artifactXor = false;
	ScriptState _state;
	const Room *_room = nullptr;
	int16 _node = 0;
	uint _depth = 0;
	uint _entered = 0;
	uint _unsupported = 0;
	int _inputLocks = 0;
	bool _atMenuPoll = false;
	MenuCommand _menuCommand = MenuCommand::kNone;
	bool _restartRequested = false;
	bool _previousCursorVisible;
	bool _cursorInstalled = false;
	bool _originalCursorLoaded = false;
	bool _captureCursorActive = false;
	int16 _cursorShape = -1;
	Graphics::ManagedSurface _cursorImages[CursorTables::kCount];
	int16 _backgroundKey = 0;
	uint32 _timeOrigin = 0;
	uint32 _lastScriptSecond = 0;
	uint32 _randomSeed = 0;
	Common::Array<int16> _inventory;
	Common::Array<int16> _identities;
	const Room *_movieSourceRoom = nullptr;
	int16 _movieFallbackRoom = 0;
	ConversationState _conversation;
	Common::Array<int16> _movieFallbackNodes;
	Common::Array<Overlay> _overlays;
	Common::Array<LightCue> _lightCues;
	Lightning _lightning{};
	uint32 _lightningNextTick = 0;
	uint32 _lightningLastTick = uint32(-1);
	int _lightningDuration = 0;
	int _lightningStrength = 0;
	bool _lightningFlicker = false;
	double _pitch = 0;
	int16 _panoramaPitch = 0;
	int16 _panoramaYaw = -90;
	double _yaw = 90;
	uint32 _imageStart = 0;
	uint32 _swayStart = 0;
	uint32 _swayPeriod = 0;
	double _swayAmplitude = 0;
	double _swayDirection = 0;
	Graphics::ManagedSurface _panorama;
	Graphics::ManagedSurface _panoramaComposite;
	Graphics::ManagedSurface _panoramaView;
	Graphics::ManagedSurface _topPanel;
	Graphics::ManagedSurface _bottomPanel;
	Graphics::ManagedSurface _inventoryGrid;
	Graphics::ManagedSurface _inventoryPreview;
	int16 _inventoryPreviewItem = -1;
	Common::Array<int16> _inventoryChoices;
	Graphics::ManagedSurface _identityPortrait;
	Graphics::ManagedSurface _identityProjector;
	Graphics::ManagedSurface _arthurButtons[4];
	Graphics::ManagedSurface _arthurPortrait;
	Graphics::ManagedSurface _identityGrid;
	Graphics::ManagedSurface _timeBanner;
	Graphics::ManagedSurface _timeBannerLabels[4];
	Graphics::ManagedSurface _timeDestinations;
	Graphics::ManagedSurface _timeDestinationFrame;
	Graphics::ManagedSurface _timePreviews[3];
	Common::Array<AmbientCue> _ambientPlan;
	AmbientTrack _ambientTracks[2];
	AmbientCue _ambientStingerPlan{};
	const SoundResource *_stinger = nullptr;
	Audio::SoundHandle _stingerSound;
	uint32 _stingerStart = 0;
	uint32 _stingerDelay = 0;
	int _stingerVolume = 0;
	int _stingerLastVariant = -1;
	int _stingerYaw = 0;
	int _stingerPan = 0;
	Common::Point _mouse;
	struct PanoramaLine {
		Common::Point anchor;
		Common::Point tip;
		bool onTarget;
	};
	const PanoramaLine *_panoramaLine = nullptr;
	Common::Point _verifyPanoramaLineTarget{-1, -1};
	Audio::SoundHandle _effectSound;
	Audio::SoundHandle _speechSound;
	Audio::SoundHandle _arthurCueSound;
	int16 _speechKey = 0;
	bool _speechIsHint = false;
	uint _arthurRuleDepth = 0;
	int16 _arthurHint = 0;
	int16 _arthurComment = 0;
	int16 _pendingArthurHint = 0;
	bool _arthurAutoHintAvailable = true;
	int16 _draggedIdentity = -1;
	const Action *_identityTargetList = nullptr;
	uint32 _identityPressTime = 0;
	Common::Point _identityPressPosition;
	Common::Point _identityDragPosition;
	bool _identityPanelPressed = false;
	bool _mouseDown = false;
	bool _panning = false;
	bool _timePanelHeld = false;
	int _timeMenuFocus = -1;
	bool _pictureEnabled = true;
	bool _deferScenePresentation = false;
	bool _movieFrameVisible = false;
	bool _selectingAmbience = false;
	bool _unpacedNarrative = false;
	bool _unpacedRoute = false;
	uint _dialogueRoute = 0;
	bool _useConfiguredOptions = false;
	struct DialogueInput {
		int16 label;
		int16 item;
	};
	Common::Array<DialogueInput> _verifyDialogueChoices;
	Graphics::ManagedSurface _background;
	bool _backgroundInViewport = false;
};

} // namespace Journeyman3

#endif
