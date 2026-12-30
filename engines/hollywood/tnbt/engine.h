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

#ifndef HOLLYWOOD_TNBT_ENGINE_H
#define HOLLYWOOD_TNBT_ENGINE_H

#include "common/hashmap.h"
#include "common/ptr.h"
#include "common/random.h"
#include "graphics/framelimiter.h"
#include "hollywood/runaway/graphics.h"
#include "hollywood/runaway/menu.h"
#include "hollywood/tnbt/actor.h"
#include "hollywood/tnbt/audio.h"
#include "hollywood/tnbt/dialogue.h"
#include "hollywood/tnbt/font.h"
#include "hollywood/tnbt/menu.h"
#include "hollywood/tnbt/room.h"
#include "hollywood/tnbt/scenes/scene.h"
#include "hollywood/tnbt/text.h"
#include "hollywood/tnbt/walk.h"

namespace Video {
class BinkDecoder;
class VideoDecoder;
}

namespace Hollywood {
namespace NextBigThing {

struct WorkPlace;

class NextBigThingEngine : public RunawayMenuEngine {
public:
	explicit NextBigThingEngine(OSystem *system);
	Common::Error run() override;
	bool hasFeature(EngineFeature feature) const override;
	void getHotspotPositions(Common::Array<Graphics::HotspotInfo> &hotspots) override;
	Graphics::HotspotRenderer *createHotspotRenderer() override;
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override;
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave = false) override;
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override;
	bool copySaveThumbnail(Graphics::Surface &thumbnail) override;
	static bool openArchive(ChunkArchive &archive, const Common::Path &name);
	static bool loadPicture(ChunkArchive &archive, uint chunk, Graphics::ManagedSurface &picture);

protected:
	void pauseEngineIntern(bool pause) override;

private:
	enum { kWidth = 1920, kHeight = 1080, kFrameTime = 80, kDoubleClickTime = 500 };
	enum { kCursorSize = 96, kCursorColumns = 16 };
	enum { kPlayerSize = 1080, kPlayerFrames = 123, kFadeSteps = 10 };
	enum { kHotspotNames = 99, kButtonNames = 94 };
	// Each chapter has a page for its goals. What is around them has a number like theirs.
	enum { kGoalCount = 35, kPageWidth = 1586, kPreviousPage = 11, kNextPage, kPageEdge };
	enum { kSceneValueCount = 16 };
	// The noises and the music go on from a room to another one, on channels of their own.
	enum { kNoiseCount = 3, kMusicCount = 9, kEffectCount = 8, kOwnEffectCount = 10 };
	enum { kNightNoise, kPartyNoise };
	// A piece that starts from any point.
	static const uint32 kAnywhere = 0xffffffff;
	enum { kNightMusic, kPartyMusic, kOldRecord, kNewRecord, kThemeMusic, kSceneMusic };
	// In chapter 2 the ship and the storeroom have a music of their own. The one of a movie can go on after it.
	enum { kDayMusic, kShipMusic, kStoreroomMusic, kMovieMusic = 7 };
	// In the temple of chapter 3 the characters have their own music, and another one is for the embraces.
	enum { kTempleMusic, kCharacterMusic, kLoveMusic, kShellGameMusic = 6 };
	// In the dream of chapter 5 each place has its own music, and a moment of the story can have another one. The instruments
	// of the orchestra take the first channels, one each.
	enum { kMomentMusic, kOrchestraMusic, kPaintingMusic, kCrocodileMusic, kStudioMusic = 5, kJungleMusic, kFilmSetMusic };
	enum { kInstrumentCount = 6, kTangoInstruments = 4, kBeatTime = 500 };
	// What happens when the player touches an instrument.
	enum Performance { kInstrumentFits, kInstrumentIsOffBeat, kInstrumentIsWrong, kTangoIsReady };
	// In chapter 4 some rooms have their own music, and the robot is the theme. When Liz whistles one hears her in the music.
	enum { kZeppelinMusic, kTrophyRoomMusic, kBoxMusic, kStaircaseMusic = 5, kArmchairMusic, kWhistleMusic, kLastMusic };
	// Chapter 6 has a music for the laboratory and its caves, and one for the studios above them. Dan has one for his great
	// moments, and one for his thoughts.
	enum { kLaboratoryMusic, kCorridorMusic, kGreatMomentMusic, kThoughtMusic };
	// The buttons of the bar at the top of the screen have a number like the hotspots.
	enum { kHelpButton = 50, kHotspotsButton, kInventoryButton, kSummaryButton, kMenuButton, kButtonCount = 5 };
	enum ToolbarState { kToolbarHidden, kToolbarOpens, kToolbarOpen, kToolbarLeaves, kToolbarReturns };

	enum NarratorState { kNarratorWaits, kNarratorTalks, kNarratorStops };
	// The characters of each scene.
	enum { kDanActor, kRobotActor = 0, kEdgar = 0, kJimmy = 0, kPhonograph = 0, kGuest = 0, kLeftGuard = 0, kRightGuard, kWaiter, kFitz, kGardener, kActorCount = 8 };
	enum DanState { kDanAway, kDanWaits, kDanGestures, kDanLooksUp, kDanDrinks, kDanTurns, kDanListens, kDanTurnsBack };
	// The robot sleeps on the ground until somebody talks to it. Then it listens from there, or it gets up.
	enum RobotState { kRobotSleeps, kRobotWakes, kRobotLiesDown, kRobotListens, kRobotRises, kRobotStands, kRobotSinks, kRobotSways };
	// The two robots that guard the stairs look around, and turn to the player when it talks to them.
	enum GuardState {
		kGuardRests, kGuardTurnsAside, kGuardLooksAside, kGuardTurnsBack, kGuardStartles, kGuardTurnsAhead, kGuardLooksAhead, kGuardReturns,
		kGuardBounces, kGuardBoxes, kGuardTurns, kGuardListens, kGuardLeaves, kGuardRaisesFists, kGuardThreatens, kGuardLowersFists
	};
	// FitzRandolph smokes his pipe, and stops when the player sits down next to him.
	enum HostState {
		kHostSmokes, kHostTakesPipe, kHostPutsPipeBack, kHostListens, kHostLeansForward, kHostIsNear, kHostLeansBack, kHostDrawsBack,
		kHostIsPuzzled, kHostRelaxes
	};
	enum GuestState { kGuestRises, kGuestSitsDown, kGuestSits, kGuestLeansOver, kGuestLeans, kGuestStraightens, kGuestIsUp };
	// Edgar rehearses in front of the window of the coat check, and comes to the counter to talk.
	enum EdgarState {
		kEdgarRests, kEdgarActs, kEdgarStopsActing, kEdgarTurnsHead, kEdgarAsks, kEdgarComes, kEdgarBreaksOff, kEdgarTurns,
		kEdgarListens, kEdgarGetsShy, kEdgarIsShy, kEdgarRecovers, kEdgarGoesBack
	};
	// Jimmy opens the doors of the hallway, when he is awake. In the end he breaks one of them, and stays on the floor.
	enum JimmyState {
		kJimmySleeps, kJimmyHears, kJimmyBreathes, kJimmyWakes, kJimmyDozesOff, kJimmyListens, kJimmyChecks, kJimmyTakesCan,
		kJimmyDrinks, kJimmyGivesCan, kJimmyShakes, kJimmyRests, kJimmyTwitches, kJimmyTurns, kJimmyAnswers, kJimmyTurnsBack,
		kJimmyRuns, kJimmyIsGone
	};
	enum FitzState { kFitzIsAway, kFitzWaits, kFitzSmokes, kFitzTakesPipe, kFitzListens, kFitzPutsPipeBack };
	// The doors of the elevator are the last actor of the rooms of the dream. Liz can go in when they are half open.
	enum { kElevator = kActorCount - 1 };
	enum ElevatorState { kElevatorOpens, kElevatorIsHalfOpen, kElevatorIsOpen, kElevatorCloses, kElevatorIsClosed };

	struct State {
		uint room = kParkingLot;
		Common::Point position;
		byte facing = 3;
		Difficulty difficulty = kEasy;
		byte flags[kFlagCount] = {};
		Common::Array<byte> items;
		// How much help the player has had, and where it has looked for the hotspots.
		uint16 hints = 0;
		Common::Array<uint16> helpedRooms;
		Statistics statistics;
	};

	// The story, and where each music was.
	struct SavedGame {
		State state;
		byte pieces[kMusicCount] = {};
		uint32 positions[kMusicCount] = {};
	};

	// An item has a picture, and a close-up in the movie of the items of its chapter.
	struct ItemInfo {
		ItemInfo(byte picture_, uint16 firstFrame_, uint16 lastFrame_, byte nameVariant_ = 0, byte name_ = 0) :
			picture(picture_), firstFrame(firstFrame_), lastFrame(lastFrame_), nameVariant(nameVariant_), name(name_) {}

		byte picture;
		uint16 firstFrame, lastFrame;
		// An item can have another name when it changes, and the number of the name can be another one than its own.
		byte nameVariant, name;
	};
	// The picture of a goal has a border, that shines under the mouse.
	struct Goal {
		byte number = 0, spot = 0, frame = 0;
		bool done = false;
		Common::Point position;
		RoomGraphic border;
	};
	// What the player does when it gets to a hotspot.
	struct Action {
		byte spot = 0, item = 0;
		Verb verb = kLook;
		// After a double click on an exit the player is at once in the next room.
		bool atOnce = false;
	};
	// Where the player is, and which of its pictures it shows.
	struct Figure {
		Common::Point position;
		byte facing, zone;
		uint frame;
	};
	struct MovieLine {
		int frame = 0;
		int text = -1;
	};

	bool running() const;
	uint32 gameTime() const { return _system->getMillis() - _pausedTime; }
	void fail(const char *message);
	bool poll(bool interactive);
	void pressKey(uint action);
	void pauseGame();
	void tick();
	void advanceScene(uint elapsed);
	void wait(uint duration);

	void startGame();
	bool chooseDifficulty();
	void showMenu();
	bool readGame(Common::SeekableReadStream &stream, SavedGame &game) const;
	bool resumeGame(const SavedGame &game);
	bool loadChapter(uint chapter);
	bool loadRoom(uint id);
	bool loadBackground();
	void changeBackground(uint chunk);
	bool loadCovers();
	bool openRoom(uint id);
	void enter(uint id, uint way, bool atOnce = false);
	void comeIn(uint way, bool atOnce);
	// Some entrances are a part of the story. It is true when the player is already in its place.
	bool playEntrance(uint way, bool &atOnce);
	void placePlayer(Common::Point position, byte facing, byte frame = 0);
	void updatePlace();
	// The screen goes to another corner of the room, while the player stays where it is.
	void panCamera(Common::Point corner, uint duration);
	void walkTo(int x, int y, byte facing = 0xff);
	void startWalk(Common::Point target, byte facing, bool stop = true);
	void walkInView(Common::Point target, byte facing, bool stop = true);
	void walkToSpot(byte spot);
	void turnPlayer(byte facing) { walkInView(_state.position, facing); }
	// Where a hotspot is, from the player.
	byte facingSpot(byte spot) const;
	void finishWalk();
	bool jump();
	void animate(uint chunk, uint first = 0, int last = -1, int companion = -1);
	void hold(uint chunk, uint frame, int companion = -1, bool talks = false);
	// The player gets to a frame where it can talk, and in the end goes back.
	void startGesture(uint chunk, uint frame);
	void endGesture();
	// 0 in front of all that a scene draws, 1 behind it. In some rooms it can be behind something more.
	uint isBehind(Common::Point position, byte zone) const;
	void drawRoom();
	void drawActor(uint behind);
	void advanceActors();
	void waitForActor(uint actor, byte state);
	// A dialogue goes on when everybody is in a place where one can talk.
	bool areActorsStill() const;
	void waitForActors();
	void runDialogueEvent(byte event);
	void startAction(byte spot, Verb verb);
	void runAction();
	bool hasItem(byte item) const;
	void addItem(byte item);
	void removeItem(byte item);
	void take(byte item, uint row, uint variant, uint room = 0, uint32 other = 0);
	void refuse();
	// The lines are the ones of the inventory, or of a room. Room 0 has the ones for every chapter.
	void showItem(byte item, uint row, uint variant, int second = -1, int third = -1, int room = -1);
	uint nextLine(Flag flag, uint count);
	// The first two lines, and a third one after something has happened.
	uint nextLineAfter(Flag flag, bool happened);
	uint pickNew(byte &used, byte among);
	ItemInfo itemInfo(byte item) const;
	void examine(byte item);
	void combine(byte item);
	// The player tries to use what it does not have any more.
	void useNothing(Flag flag, uint row);

	bool loadPlayer(uint chapter, uint sprites);
	bool loadPlayerFrame(uint facing, uint frame);
	Common::Rect playerBounds(byte facing, uint frame, RoomGraphic::Part part) const;
	bool loadGraphic(uint chunk);
	bool isBlinking() const { return _time % 3100 >= 2950; }
	byte playerSpeaker() const { return _character == kLiz ? TextStore::kLizSpeaker : TextStore::kDanSpeaker; }
	bool isPlayerTalking() const { return _speaking && _speaker == playerSpeaker(); }
	uint face(bool talking) const { return talking ? mouthFrame() : isBlinking(); }
	uint mouthFrame() const;
	void advancePlayerIdle();
	void restPlayer();
	// The player moves its weight to a foot, or to the other one.
	void leanPlayer(bool right);
	// All the picture gets darker or lighter, by a step at each frame.
	void fadeLight(float light, float step);
	void waitForLight();
	void dimScreen();
	// Something can be nearer or farther than the room, and move by itself.
	void drawAnimation(uint chunk, uint frame, byte alpha = 255, Common::Point shift = Common::Point());
	Figure playerFigure() const;
	void drawPlayer(const Figure &figure, float opacity);
	void drawPlayerPart(const Figure &figure, float opacity, RoomGraphic::Part part, const Common::Rect &bounds);

	bool loadInterface();
	byte buttonAt(Common::Point position) const;
	bool isButtonEnabled(byte button) const;
	void advanceInterface(uint elapsed);
	void hideToolbar();
	void advanceToolbar();
	void drawToolbar();
	byte inventoryAt(Common::Point position) const;
	void toggleInventory();
	bool menuInventoryOpen() const override { return _inventory; }
	void toggleMenuInventory() override { pressButton(kInventoryButton); }
	void drawInventory();
	void turnToSepia();
	bool openSummary(uint chapter);
	bool loadGoalPage(uint chapter);
	// While a page comes the last one goes away.
	void framePage(int offset);
	bool canTurnPage(bool next) const;
	void turnPage(bool next);
	void showGoal(uint number, uint32 id);
	void showSummary();
	void closeSummary();
	void clickSummary(bool right);
	const Goal *goalAt(byte spot) const;
	byte pageSpotAt(Common::Point position) const;
	void advancePage();
	void drawPage();
	bool openHelpMovie(const char *name);
	void showHelpFrame(uint frame);
	void advanceHelp(uint elapsed);
	void setHelpGesture(uint gesture);
	uint countHint(byte step);
	uint hint(byte step, uint line, uint picture = 0, uint other = 0);
	void showHintPicture(uint picture);
	void sayHint(uint line);
	void showHelp();
	Common::U32String hotspotName(byte spot) const;
	byte hotspotAt(Common::Point position) const;
	Verb defaultVerb(byte spot) const;
	Verb nextVerb(byte spot, Verb verb) const;
	int cursorTile() const;
	int hotspotTile(byte spot, Verb verb, uint frame) const;
	static Common::Rect cursorRect(int tile, int columns = kCursorColumns);
	void setCursorTile(int tile);
	void updatePointer();
	void showAllHotspots();
	void click(bool right);
	void pressButton(byte button);
	int choose();
	void draw();
	void drawHotspotName();
	uint32 speakerColor(byte speaker) const;

	uint chapter() const { return _state.room / 100; }
	// The page of the goals is there too. The second part of the dream has other items, in RESOURCE.E10.
	static Common::Path itemArchive(uint chapter, bool secondPart = false) {
		return Common::Path(Common::String::format("RESOURCE.%c%u0", 'A' + chapter - 1, secondPart));
	}
	Common::Path soundBank() const { return Common::Path(Common::String::format("RESOURCE.S%02u", chapter())); }
	void playInterfaceSound(uint sample);
	void playNoise(uint channel, uint sample, float volume, float side = 0.5f, uint fadeIn = 0);
	// A silent noise stops, and the other ones go on or start.
	void setNoise(uint channel, uint sample, float volume, float side);
	void playMusic(uint channel, uint sample, float volume, float side = 0.5f, uint fadeIn = 0, uint32 start = 0);
	void resumeMusic(uint channel, float volume, float side = 0.5f, uint fadeIn = kMusicFade);
	// The music of a room starts again after some silence.
	void keepMusic(uint channel, uint sample, float volume, uint elapsed);
	// The music of a character goes on until the scene stops it.
	void playTheme(uint sample, float volume, uint fadeIn = 0, uint32 start = 0, uint channel = kThemeMusic);
	void updateSounds();
	// The last music can go on from a chapter to the next one.
	void stopSounds();
	void advanceSounds(uint elapsed);
	Common::Array<MovieLine> loadMovieLines(const Common::String &name) const;
	// The last picture can stay on the screen, until the close-up is free.
	bool playMovie(const Common::String &name, bool hold = false, uint first = 1, uint last = 0);
	void movieCue(const Common::String &name, uint frame);
	Effect &playEffect(uint sample, float side = 0.5f, float volume = 1, GameAudio::Mode mode = GameAudio::kOnce);
	void playEffect(Effect &effect, uint sample, float side, float volume, GameAudio::Mode mode = GameAudio::kOnce);
	// On the floor where the player is, or on another one. Without a volume it is as loud as the player is near.
	void playStep(float side, int surface = -1, bool stop = false, float volume = 0);
	bool isPlayerDistant() const { return _room.hasPlayer && _room.playerHeight(_map, _state.position) < 240; }
	void say(uint row, uint variant);
	// Somebody interrupts who is speaking, before the last word.
	void sayInterrupted(uint row, uint variant, uint cut = 400);
	// Somebody says the same words together with the player.
	void sayTogether(uint row, uint variant, uint otherRow, uint otherVariant);
	void inventoryLine(uint row, uint variant);
	bool startLine(int line);
	void speak(uint32 id);
	void finishSpeech(uint cut = 0);

	void startChapter1(uint boot);
	void chapter1Goals(byte *goals) const;
	void chapter1Hint();
	void updateChapter1Sounds();
	void advanceChapter1Sounds(uint elapsed);
	void playPartyMusic(float volume, float side);
	void examineChapter1(byte item);
	void combineChapter1(byte item);
	void endChapter1();
	void startChapter2();
	void startChapter3();
	void startChapter4();
	void startChapter5(bool secondPart);
	void startChapter6();
	bool isSecondDream() const;
	void chapter2Goals(byte *goals) const;
	void chapter2Hint();
	void updateChapter2Sounds();
	void advanceChapter2Sounds(uint elapsed);
	void chapter2MovieCue(const Common::String &name, uint frame);
	void playPoetTheme(uint32 start);
	void leaveTheme();
	void examineChapter2(byte item);
	void combineChapter2(byte item);
	void chapter3Goals(byte *goals) const;
	void chapter3Hint();
	void updateChapter3Sounds();
	void advanceChapter3Sounds(uint elapsed);
	void chapter3MovieCue(const Common::String &name, uint frame);
	void examineChapter3(byte item);
	void combineChapter3(byte item);
	void chapter4Goals(byte *goals) const;
	void chapter4Hint();
	void updateChapter4Sounds();
	void advanceChapter4Sounds(uint elapsed);
	void chapter4MovieCue(const Common::String &name, uint frame);
	void playArmchairMusic();
	void examineChapter4(byte item);
	void combineChapter4(byte item);
	void chapter5Goals(byte *goals) const;
	void chapter5Hint();
	void secondDreamHint();
	// The channel for the music of the place, and the piece that goes on there now, or 0.
	uint dreamMusic() const;
	uint dreamPiece() const;
	void updateChapter5Sounds();
	void advanceChapter5Sounds(uint elapsed);
	void chapter5MovieCue(const Common::String &name, uint frame);
	void playPaintingTheme();
	void leavePaintingTheme();
	void playOrchestra(uint piece);
	uint instrumentPiece(uint instrument);
	void startInstruments();
	// Where the instruments are in a measure, from 0 to 3.
	uint beat() const { return _musics[0].elapsed() / kBeatTime % 4; }
	Performance switchInstrument(uint instrument);
	void slowInstruments();
	void stopInstruments();
	void pressElevatorButton(uint chunk, uint frame = 0);
	void setUpElevator();
	void comeFromElevator(bool atOnce);
	void takeElevator();
	bool isInElevator() const;
	void advanceElevator(float side = 0.52f);
	void examineChapter5(byte item);
	void examineSecondDream(byte item);
	void combineChapter5(byte item);
	void combineSecondDream(byte item);
	void endDream();
	// The player says that an item does nothing here.
	void refuseAloud();
	void chapter6Goals(byte *goals) const;
	void chapter6Hint();
	void updateChapter6Sounds();
	void advanceChapter6Sounds(uint elapsed);
	void chapter6MovieCue(const Common::String &name, uint frame);
	void examineChapter6(byte item);
	void combineChapter6(byte item);
	void playEnding();
	void showNames(uint chunk);
	void addToKit(Flag part);
	bool isKitComplete() const;
	ItemInfo chapter1Item(byte item) const;
	ItemInfo chapter2Item(byte item) const;
	ItemInfo chapter3Item(byte item) const;
	ItemInfo chapter4Item(byte item) const;
	ItemInfo chapter5Item(byte item) const;
	ItemInfo chapter6Item(byte item) const;
	void admireKit();
	void enterParkingLot();
	void updateParkingLot();
	bool isDanStill() const;
	void advanceDan();
	void drawParkingLot();
	void parkingLotAction(byte spot, Verb verb, byte item);
	void danAction(Verb verb, byte item);
	void giveTicketsToDan();
	void quarrelWithDan();
	void talkToDan();
	void leanOnCar(bool closer);
	void setUpDanDialogue();
	void danReply(uint menu, uint option);
	void trunkAction(Verb verb);
	void hipFlaskAction(Verb verb, byte item);
	void hoodAction(Verb verb, byte item);
	void enterMansion();
	void drawMansion();
	void advanceRobot();
	void raiseRobot(bool up);
	bool isRobotStill() const;
	void mansionAction(byte spot, Verb verb, byte item);
	void robotAction(Verb verb, byte item);
	void doghouseAction(Verb verb, byte item);
	void windowAction(Verb verb, byte item);
	void feedTobby();
	void talkToPhil();
	void setUpPhilDialogue();
	void philReply(uint menu, uint option);
	void enterHall();
	bool playHallEntrance();
	void drawHall();
	void advanceHall();
	bool isHostStill() const;
	bool isGuestStill() const;
	void hallAction(byte spot, Verb verb, byte item);
	void talkToFitz();
	void leaveFitz();
	void moveFitz(byte state);
	void setUpFitzDialogue();
	void fitzReply(uint menu, uint option);
	void enterCoatCheck();
	bool playCoatCheckEntrance();
	void drawCoatCheck();
	void advanceEdgar();
	bool isEdgarStill() const;
	void coatCheckAction(byte spot, Verb verb, byte item);
	void edgarAction(Verb verb, byte item);
	void dressEdgar();
	void posterAction(Verb verb, byte item);
	void bookAction(Verb verb, byte item);
	void talkToEdgar();
	void setUpEdgarDialogue();
	void edgarReply(uint menu, uint option);
	void enterHallway();
	void updateHallway();
	bool isBeverleysDoorOpen() const;
	bool playHallwayEntrance(uint way, bool atOnce);
	void drawHallway();
	void advanceJimmy();
	void playJimmyRun(uint frame);
	bool isJimmyStill() const;
	void hallwayAction(byte spot, Verb verb, byte item);
	void tryDoor(uint chunk);
	void lookAtDoor();
	void lookAtPicture(byte spot);
	void showPortrait(uint eyes);
	void jimmyAction(Verb verb, byte item);
	void callJimmy(uint row, uint variant);
	void wakeJimmy();
	void leaveJimmy();
	void offerPunch();
	void serveJimmy();
	void checkPlayer(bool opens);
	void talkToJimmy();
	void breakDoor();
	void consoleJimmy();
	void setUpJimmyDialogue();
	void jimmyReply(uint menu, uint option);
	void enterOffice();
	void updateOffice();
	bool playOfficeEntrance();
	void leaveWindow();
	void drawOffice();
	void officeAction(byte spot, Verb verb, byte item);
	void phonographAction(Verb verb, byte item);
	void turnWall();
	void paintingAction(Verb verb);
	void sitInOffice();
	void enterBeverleysOffice();
	void updateBeverleysOffice();
	bool playBeverleysOfficeEntrance(uint way, bool atOnce);
	void drawBeverleysOffice();
	void beverleysOfficeAction(byte spot, Verb verb, byte item);
	void armorAction(Verb verb, byte item);
	void enterReadingRoom();
	void updateReadingRoom();
	bool playReadingRoomEntrance(uint way, bool atOnce);
	void drawReadingRoom();
	void readingRoomAction(byte spot, Verb verb);
	void enterVestibule();
	void updateVestibule();
	bool playVestibuleEntrance(uint way, bool &atOnce);
	void drawVestibule();
	void advanceVestibule();
	void advanceGuard(uint number);
	void moveGuard(uint number, byte state);
	bool isGuardStill() const;
	void vestibuleAction(byte spot, Verb verb, byte item);
	void pumpkinAction(Verb verb, byte item);
	void guardAction(uint number, Verb verb, byte item);
	void ballroomAction(Verb verb, byte item);
	void callGuard(uint number, uint row, uint variant);
	void leaveGuard();
	void talkToGuard(uint number);
	void setUpGuardDialogue();
	void guardReply(uint menu, uint option);
	void enterStoreroom();
	void updateStoreroom();
	bool playStoreroomEntrance(uint way, bool atOnce);
	void drawStoreroom();
	void storeroomAction(byte spot, Verb verb, byte item);
	void trapdoorAction(Verb verb, byte item);
	void storeroomPosterAction(Verb verb, byte item);
	void boothAction(Verb verb, byte item);
	void boilerAction(Verb verb, byte item);
	void sofaAction(Verb verb, byte item);
	void newspapersAction(Verb verb, byte item);
	void restOnSofa();
	void getUpFromSofa();
	void enterBackyard();
	void updateBackyard();
	bool playBackyardEntrance(uint way, bool atOnce);
	void drawBackyard();
	bool isWorkerStill() const;
	void moveWorker(byte state);
	void advanceWorker();
	void cleanWall(const WorkPlace &place);
	void backyardAction(byte spot, Verb verb, byte item);
	void kajdanovskiAction(Verb verb, byte item);
	void graffitiAction(Verb verb, byte item);
	void setUpBackyardDialogue();
	void talkToKajdanovski();
	void backyardReply(uint menu, uint option);
	void enterMansionByDay();
	void updateMansionByDay();
	void drawMansionByDay();
	void setRobot(uint number, byte state);
	void advanceRobotByDay(uint number);
	void advanceTobby();
	void advanceMansionByDay();
	void mansionByDayAction(byte spot, Verb verb, byte item);
	void tobbyAction(Verb verb, byte item);
	void elChupacabrasAction(Verb verb, byte item);
	void doorAction(Verb verb, byte item);
	void frontAction(Verb verb, byte item);
	void lookAtClaw();
	void callTobby();
	void pullClaw();
	void leaveTobby();
	void enterParkingLotByDay();
	void updateParkingLotByDay();
	void drawParkingLotByDay();
	void parkingLotByDayAction(byte spot, Verb verb, byte item);
	void falconSpiritAction(Verb verb, byte item);
	void setUpCarDialogue();
	void sitInCar();
	void wreckCar();
	void enterPier();
	void updatePier();
	bool playPierEntrance(uint way);
	void showPoet(bool there);
	void drawPier();
	bool isPoetStill() const;
	void advancePoet();
	void advancePier();
	void pierAction(byte spot, Verb verb, byte item);
	void shipAction(Verb verb, byte item);
	void ropeAction(Verb verb, byte item);
	void poetAction(Verb verb, byte item);
	void blackboardAction(Verb verb, byte item);
	void setUpPoetDialogue();
	void callPoet();
	void leavePoet();
	void recitePoem(uint row, uint variant, bool thinks);
	void listenToPoem(uint row, uint variant);
	void askPoet();
	void poetReply(uint menu, uint option);
	void talkToPoet();
	void enterFlysShip();
	void updateFlysShip();
	bool playFlysShipEntrance(uint way, bool atOnce);
	void drawFlysShip();
	bool isVisitorStill() const;
	void moveVisitor(byte state);
	void advanceVisitor();
	bool isFlyStill() const;
	void moveFly(byte state);
	void advanceFly();
	void advanceFlysShip();
	void flysShipAction(byte spot, Verb verb, byte item);
	void professorFlyAction(Verb verb, byte item);
	void scaleAction(Verb verb, byte item);
	void portholeAction(Verb verb, byte item);
	void consoleAction(Verb verb, byte item);
	void tableAction(Verb verb, byte item);
	void tankAction(Verb verb, byte item);
	void setUpTests();
	void setUpFlyDialogue();
	void showTest(byte menu);
	void closeTest();
	void getOnScale();
	void breathe();
	void breatheOnScale(bool surprised);
	void breatheThroughLeaf();
	void comeThroughHatch();
	void goThroughHatch();
	bool becomeVolunteer();
	void leaveFly();
	void explainScale(bool asks);
	void meetFly();
	void callFly();
	void talkToFly();
	void flyReply(uint menu, uint option);
	void meetKromHa();
	void drawTheaterBooth();
	void enterBedroom();
	bool playBedroomEntrance(uint way);
	void wakeWithKromHa();
	void drawBedroom();
	bool canKromHaTalk() const;
	bool isDanWithKromHa() const;
	bool areTheyStill() const;
	void moveKromHa(byte state);
	void advanceKromHa();
	void advanceBedroom();
	void bedroomAction(byte spot, Verb verb, byte item);
	void kromHaAction(Verb verb, byte item);
	void talkToKromHa();
	void leaveKromHa();
	// A click ends the embrace with Krom-Ha. It is true when it is also for the vase.
	bool endEmbrace();
	void vaseAction(Verb verb, byte item);
	void bedAction(Verb verb, byte item);
	void plantAction(Verb verb, byte item);
	void setUpKromHaDialogue();
	void kromHaReply(uint menu, uint option);
	void openPassage();
	void enterCourtyard();
	void updateCourtyard();
	bool playCourtyardEntrance(uint way, bool atOnce);
	void drawCourtyard();
	void advanceTempleGuard();
	void courtyardAction(byte spot, Verb verb, byte item);
	void eyeAction(Verb verb, byte item);
	void snakeAction(Verb verb, byte item);
	void pondAction(Verb verb, byte item);
	void templeGuardAction(Verb verb, byte item);
	void talkToTempleGuard();
	void visitTempleGuard();
	void leaveTempleGuard(bool walksBack = true);
	void enterOraclesRoom();
	void updateOraclesRoom();
	void nameOracle();
	uint countHieroglyphs() const;
	bool playOraclesRoomEntrance(uint way);
	void showOracle(byte view);
	void goToOracle();
	void leaveOracle();
	void drawOraclesRoom();
	void advanceOracle();
	void oraclesRoomAction(byte spot, Verb verb, byte item);
	void oracleAction(Verb verb, byte item);
	void talkToOracle();
	void giveToOracle(byte item);
	void placeHieroglyph(uint place, byte hieroglyph);
	void takeTest();
	void winBeetle();
	void askOracle();
	void setUpOracleDialogue();
	void oracleReply(uint menu, uint option);
	void fishbowlAction(Verb verb, byte item);
	void emergencyExitAction(byte item);
	void emergencySignAction(Verb verb, byte item);
	void statueAction(Verb verb, byte item);
	void enterCrypt();
	void updateCrypt();
	bool playCryptEntrance(uint way, bool atOnce);
	void moveCover(uint place, bool opens);
	void showMummy();
	void moveMummy();
	void openSarcophagus(uint place);
	void stopShellGame();
	void drawCrypt();
	void cryptAction(byte spot, Verb verb, byte item);
	void playShellGame(byte spot);
	void mummyAction(Verb verb, byte item);
	void enterTheater();
	void updateTheater();
	void showProps(bool close);
	bool playTheaterEntrance(uint way);
	void drawTheater();
	void drawProps(uint chunk);
	bool isPazzoStill() const;
	void advanceTheater();
	void theaterAction(byte spot, Verb verb, byte item);
	void rabbitAction(Verb verb, byte item);
	void carrotAction(Verb verb, byte item);
	void pazzoAction(Verb verb, byte item);
	void duckyAction(Verb verb, byte item);
	void theaterSarcophagusAction(Verb verb, byte item);
	void theaterBoothAction(Verb verb, byte item);
	void useRemoteControl();
	void setUpPazzoDialogue();
	void talkToPazzo(bool ducky);
	void pazzoReply(uint menu, uint option);
	void callDucky();
	void sendDucky();
	void enterAltarRoom();
	void updateAltarRoom();
	byte altarThing() const;
	uint spinFrame() const;
	bool isOverPyramid() const;
	void drawAltarRoom();
	void altarRoomAction(byte spot, Verb verb, byte item);
	void pyramidAction(Verb verb, byte item);
	void spinningTopHatAction(Verb verb, byte item);
	void lookAtPyramid();
	void pushPyramid();
	void enterLounge();
	void updateLounge();
	bool playLoungeEntrance(uint way);
	void drawLounge();
	void advanceAdrian();
	void loungeAction(byte spot, Verb verb, byte item);
	void freezerAction(Verb verb);
	void adrianAction(Verb verb, byte item);
	void kitchenAction(Verb verb, byte item);
	void lookAtPhotograph();
	void lookAtSculpture();
	void staircaseAction(Verb verb, byte item);
	void goDownstairs();
	void comeUpstairs();
	void talkToCowboy(byte item);
	void talkToAdrian();
	void setUpAdrianDialogue();
	void adrianReply(uint menu, uint option);
	void playRobotTheme(uint channel, uint sample, uint32 start);
	void leaveRobotTheme(uint channel);
	void enterColdRoom();
	void updateColdRoom();
	void nameSkier();
	void openColdRoom();
	void drawColdRoom();
	bool isLookingInside() const;
	void lookInside(byte pose);
	void advanceColdRoom();
	void coldRoomAction(byte spot, Verb verb, byte item);
	void skierAction(Verb verb, byte item);
	void foodAction(byte spot, Verb verb, byte item);
	void enterTrophyRoom();
	void updateTrophyRoom();
	void drawTrophyRoom();
	bool isBehindBox(byte zone) const;
	void advanceTrophyRoom();
	void trophyRoomAction(byte spot, Verb verb, byte item);
	void pistolsAction(Verb verb, byte item);
	void targetAction(Verb verb, byte item);
	void hangingBoxAction(Verb verb, byte item);
	void lookAtHangingBox();
	void shootParakeet();
	void lookAtPulley();
	void lowerBox();
	void loweredBoxAction(Verb verb, byte item);
	void bearAction(Verb verb, byte item);
	void lookAtFishHead();
	void enterBalcony();
	void drawBalcony();
	void balconyAction(byte spot, Verb verb, byte item);
	void curtainRingAction(Verb verb, byte item);
	void useSkiPoleWithCurtainRing();
	void openDome();
	void turnCurtainRing();
	void lookAtFootbridge();
	void enterElevatorPanel();
	bool playElevatorPanelEntrance(uint way);
	void drawElevatorPanel();
	void elevatorPanelAction(byte spot, byte item);
	void attachButton(uint hole, byte button);
	void sewButton(uint hole, byte button);
	void pressSewnButton(uint hole);
	void enterOtherElevatorPanel();
	bool playOtherElevatorPanelEntrance();
	void drawOtherElevatorPanel();
	void otherElevatorPanelAction(byte spot);
	void enterArmchair();
	void talkInArmchair();
	void showSpeaker(uint row, uint variant);
	void drawArmchair();
	bool isFitzStill() const;
	bool isLizStill() const;
	void advanceArmchair();
	void advanceLiz();
	void moveLiz(byte state);
	void setUpArmchairDialogue();
	void armchairReply(uint menu, uint option);
	void enterDiningRoom();
	void updateDiningRoom();
	void nameFitz();
	bool playDiningRoomEntrance(uint way);
	void callCook();
	void leaveArmchair();
	void drawDiningRoom();
	void setFitz(byte state);
	void advanceDiningRoom();
	void diningRoomAction(byte spot, Verb verb, byte item);
	void fitzAction(Verb verb);
	void useWithFitz(byte item);
	void shiftPlayer();
	bool saysMore(Flag flag);
	void pipeAction(Verb verb, byte item);
	void drugFitz();
	void cartAction(Verb verb);
	void safeAction(Verb verb, byte item);
	void lookAtSafe();
	void useSafe(byte item);
	void tryCombinations();
	void turnDial(uint sample, float volume, float step);
	void enterLaboratory();
	void setUpSleepers();
	void updateLaboratory();
	bool playLaboratoryEntrance(uint way, bool atOnce);
	void drawLaboratory();
	void drawCaptives();
	// Whoever has been called stays there until the end of the action.
	bool isCalled(uint who) const { return _busy && _sceneValues[who]; }
	bool isLaboratoryStill() const;
	void restInLaboratory(uint who);
	void advanceCagedFly();
	void advanceTiedDan();
	void advanceZelssius();
	void advanceSleepingLiz();
	void advanceLaboratory();
	void laboratoryAction(byte spot, Verb verb, byte item);
	void climbStairs();
	void comeDownStairs();
	void cageAction(Verb verb, byte item);
	void leverAction(Verb verb);
	void switchAction(Verb verb);
	void sleepingLizAction(Verb verb, byte item);
	void setUpCagedFlyDialogue();
	void talkToCagedFly();
	void cagedFlyReply(uint menu, uint option);
	void lookForZelssius();
	void setUpZelssiusDialogue();
	void talkToZelssius();
	void escapeFromLaboratory();
	void enterFilmSet();
	bool playFilmSetEntrance(bool atOnce);
	void drawFilmSet();
	void advanceFilmSet();
	void filmSetAction(byte spot, Verb verb, byte item);
	void cactusAction(Verb verb, byte item);
	void filmSetTableAction(Verb verb, byte item);
	void boxAction(byte spot, Verb verb);
	void nameBox(byte spot);
	void enterQueeniesStudio();
	void updateQueeniesStudio();
	bool playQueeniesStudioEntrance(bool atOnce);
	void drawQueeniesStudio();
	bool isQueenieStill() const;
	void moveQueenie(byte state);
	void advanceQueeniesStudio();
	void queeniesStudioAction(byte spot, Verb verb, byte item);
	void queenieAction(Verb verb, byte item);
	void tellMemory(uint number);
	void finishPaintings();
	void lookAtPainting(byte spot);
	void canvasAction(Verb verb, byte item);
	void findStudio();
	void sayToQueenie(uint row, uint variant, byte state);
	void talkToQueenie();
	void setUpQueenieDialogue();
	void queenieReply(uint menu, uint option);
	void enterBathroom();
	void updateBathroom();
	bool playBathroomEntrance(uint way, bool atOnce);
	void drawBathroom();
	void bathroomAction(byte spot, Verb verb, byte item);
	void bathroomSafeAction(Verb verb, byte item);
	void turnSafeDial();
	void trySafe();
	void meetSpencer();
	void bathroomPaintingAction(Verb verb, byte item);
	void bogeymanAction(Verb verb, byte item);
	void faucetAction(Verb verb);
	void turnFaucet(bool water);
	void closeFaucet();
	void brokenFaucetAction(Verb verb, byte item);
	void bathtubAction(Verb verb, byte item);
	void talkToSpencer();
	void setUpSpencerDialogue();
	void spencerReply(uint menu, uint option);
	void enterBallroom();
	void updateBallroom();
	bool playBallroomEntrance(uint way, bool atOnce);
	void finishDance();
	void showDanceCard();
	void drawBallroom();
	void advanceBallroom();
	void dreamBallroomAction(byte spot, Verb verb, byte item);
	void iceBucketAction(Verb verb, byte item);
	void armandoAction(Verb verb, byte item);
	void orchestraAction(Verb verb, byte item);
	void talkToArmando();
	void setUpArmandoDialogue();
	void armandoReply(uint option);
	void talkToOrchestra();
	void enterFlowerpot();
	void shuffleInstruments();
	bool playFlowerpotEntrance();
	void drawFlowerpot();
	void advanceFlowerpot();
	void flowerpotAction(byte spot);
	void wiltFlowers();
	void enterCrocodile();
	void updateCrocodile();
	bool playCrocodileEntrance(bool atOnce);
	void runFromCrocodile();
	bool isBehindDoors(byte zone) const;
	void drawCrocodile();
	void advanceCrocodile();
	void crocodileAction(byte spot, Verb verb, byte item);
	void mouthAction(Verb verb, byte item);
	void faceFear();
	void cardTreeAction(Verb verb, byte item);
	void extinguisherAction(Verb verb, byte item);
	void parakeetsAction(Verb verb, byte item);
	void enterJungle();
	bool playJungleEntrance();
	void drawJungle();
	void advanceJungle();
	void setUpJungleTobby();
	void advanceJungleTobby();
	void talkToWish();
	void enterIceCave();
	bool playIceCaveEntrance(uint way);
	void drawIceCave();
	void drawMonster(uint number);
	void advanceIceCave();
	void advanceIceCaveFly();
	void moveIceCaveFly(byte state);
	void iceCaveAction(byte spot, Verb verb, byte item);
	void iceCaveFlyAction(Verb verb, byte item);
	void giveToFly(byte item);
	void monsterAction(byte spot, Verb verb, byte item);
	void openGlass();
	void listenToMonsters();
	void cleanImmaterialMan();
	void enterProducersOffice();
	void updateProducersOffice();
	void sitWithFitz();
	void drawProducersOffice();
	void setUpProducerDialogue();
	void producerReply(uint option);
	void askAboutMasseur();
	void enterCaveBridge();
	void updateCaveBridge();
	void drawCaveBridge();
	void advanceCaveBridge();
	void caveBridgeAction(byte spot, Verb verb, byte item);
	void barrelAction(Verb verb, byte item);
	void lookAtBarrel();
	void enterStudio();
	bool playStudioEntrance(bool atOnce);
	void drawStudio();
	void advanceStudio();
	void studioAction(byte spot, Verb verb, byte item);
	void purseAction(Verb verb, byte item);
	void openPurse();
	void closePurse(uint frame);
	void findBigThing();
	void chairAction(Verb verb);
	void reaperAction(Verb verb, byte item);
	void evaAction(Verb verb, byte item);
	void talkToEva(bool first);
	void meetEva();
	void turnEva(byte state);
	void turnDan(bool toReaper);
	void callReaper(byte state);
	void leaveReaper();
	void quarrel();
	void setUpEvaDialogue();
	void evaReply(uint option);
	void enterCorridor();
	void updateCorridor();
	bool playCorridorEntrance(uint way, bool atOnce);
	void drawCorridor();
	void advanceCorridor();
	void corridorAction(byte spot, Verb verb, byte item);
	void machineAction(Verb verb, byte item);
	void pushMachine();
	void pressButtons(uint way);
	void dialCode();
	void goDownToLaboratory();
	void enterElevator();
	void hearFromFar(bool fromRight);
	void filmRoomAction(Verb verb, byte item);
	void peepIntoFilmRoom();
	void leaveKeyhole();
	void knock();
	void tryFilmRoomDoor();
	void blowUpDoor();
	void sayBehindDoor(uint row, uint variant);
	void talkAtDoor();
	void setUpDoorDialogue();
	void doorReply(uint menu, uint option);
	void enterLastScene();
	bool playLastSceneEntrance();
	void drawLastScene();
	void advanceLastScene();
	void lastSceneAction(byte spot, Verb verb, byte item);
	void giveTicketsAway();
	void enterTreeRings();
	bool playTreeRingsEntrance();
	void drawTreeRings();
	void advanceTreeRings();
	void guideKnife();
	void throwKnife();
	void enterOtherJungle();
	void updateOtherJungle();
	bool playOtherJungleEntrance(uint way, bool atOnce);
	void drawOtherJungle();
	void advanceOtherJungle();
	void otherJungleAction(byte spot, Verb verb, byte item);
	void jungleDanAction(Verb verb, byte item);
	void callJungleDan(uint row, uint variant);
	void giveTicketsToWitchDoctor();
	void talkToJungleDan();
	void setUpJungleDanDialogue();
	void jungleDanReply(uint menu, uint option);
	void enterMachineHall();
	void updateMachineHall();
	bool playMachineHallEntrance(bool atOnce);
	void drawMachineHall();
	void advanceMachineHall();
	void advanceDrums(uint beat);
	void machineHallAction(byte spot, Verb verb, byte item);
	void drummerAction(Verb verb, byte item);
	void talkToDrummer();
	void gramophoneAction(Verb verb, byte item);
	void scratchRecord();
	void carAction(Verb verb, byte item);
	void enterOtherFilmSet();
	void updateOtherFilmSet();
	void waitForOtherLiz();
	bool playOtherFilmSetEntrance(uint way, bool atOnce);
	void drawOtherFilmSet();
	void advanceOtherFilmSet();
	void advanceOtherLiz();
	void advanceTalkingLiz();
	void otherFilmSetAction(byte spot, Verb verb, byte item);
	void meetOtherLiz();
	void askOtherLiz(uint row, uint variant);
	void leaveOtherLiz();
	void welcomeOtherLiz();
	void otherLizAction(Verb verb, byte item);
	void toolsAction(Verb verb, byte item);
	void otherLizsBagAction(Verb verb, byte item);
	void talkToOtherLiz();
	void setUpOtherLizDialogue();
	void otherLizReply(uint menu, uint option);
	void sendOtherLizAway();
	void enterPianoRoom();
	void updatePianoRoom();
	void placeSnail();
	bool playPianoRoomEntrance(bool atOnce);
	void startPiano(uint fadeIn);
	void playTomTom();
	bool playsTomTom() const;
	void drawPianoRoom();
	void advancePianoRoom();
	void advanceAnneMarie();
	void pianoRoomAction(byte spot, Verb verb, byte item);
	void callAnneMarie(uint row, uint variant);
	void anneMarieAction(Verb verb, byte item);
	void giveTomTom();
	void lookAtRitual();
	void enterRitual();
	void listenFromPainting();
	void coatRackAction(Verb verb, byte item);
	void talkToAnneMarie();
	void setUpAnneMarieDialogue();
	void anneMarieReply(uint option);

	Common::RandomSource _random;
	Graphics::FrameLimiter _limiter;
	GameAudio _audio;
	FadingSound _noises[kNoiseCount];
	Music _musics[kMusicCount];
	Effect _effects[kEffectCount];
	// The characters stop their own noises.
	Effect _ownEffects[kOwnEffectCount];
	SoundChannel _footstep, _interface;
	ChunkArchive _archive, _sprites;
	Graphics::ManagedSurface _screen, _background, _closeup, _actor, _cursors, _bag, _itemCursors, _hintPicture, _toolbarLayer;
	// The page of the goals, the last one, and the room in sepia with the frame around them.
	Graphics::ManagedSurface _page, _lastPage, _pageFrame;
	Common::SharedPtr<Video::BinkDecoder> _helpMovie;
	Video::VideoDecoder *_movie = nullptr;
	Font _font, _lineFont;
	Dialogue _dialogue;
	DialogueChoices _choices;
	TextStore _texts;
	RoomInfo _room;
	RoomMap _map, _pageMap;
	WalkMap _walkMap;
	WalkPath _walk, _ghostWalk;
	Figure _ghost = {};
	Action _action;
	Character _character = kLiz;
	uint _spriteBank = 0;
	// What hides the player in the room, a byte for each pixel.
	Common::Array<Common::Array<byte>> _covers;
	Common::Array<byte> _descriptors;
	Common::HashMap<uint, RoomGraphic> _frames;
	Common::HashMap<uint, RoomGraphic> _graphics;
	RoomGraphic _itemIcons, _toolbar[kButtonCount], _pageArrows[2];
	Common::Array<Goal> _goals;
	State _state;
	// The archive with the items of the chapter, or of its part.
	Common::Path _itemArchive;
	RunawayStrings _strings;
	BigMenu _menu;
	Common::Point _camera, _fadeCamera, _mouse, _clickPlace;
	Common::U32String _subtitle;
	Common::Error _error = Common::kNoError;
	byte _zone = 0, _spot = 0, _held = 0, _exitSpot = 0;
	Verb _verb = kLook;
	int _cursor = -1, _animation = -1, _companion = -1;
	uint _frame = 0, _idleFrame = 0, _idleTime = 0;
	uint _partyPiece = 0, _interfaceTime = 0, _soundTime = 0, _goalPage = 0, _arrowFrame = 0;
	// The way that the player has taken to the room.
	uint _way = 0;
	float _light = 1, _lightWanted = 1, _lightStep = 0;
	ToolbarState _toolbarState = kToolbarHidden;
	byte _toolbarFrames[kButtonCount] = {}, _toolbarAlpha = 0;
	byte _speaker = 0, _lastStep = 0;
	NarratorState _narrator = kNarratorWaits;
	uint _helpGesture = 0, _helpFrame = 0, _helpTime = 0;
	Actor _actors[kActorCount];
	uint _actorTime = 0;
	// The state that the robot goes to, when it can.
	byte _robotWanted = 0;
	byte _guardWanted[2] = {}, _guard = 0, _edgarWanted = 0;
	bool _fitzCalled = false, _jimmyCalled = false, _together = false;
	uint _jimmyBeats = 0;
	Effect *_growl = nullptr;
	uint _growlNumber = 0;
	Effect *_dreamSound = nullptr;
	uint32 _time = 0, _speechStart = 0, _cursorStart = 0, _eventTime = 0, _fadeTime = 0, _clickTime = 0, _pauseTime = 0, _pausedTime = 0;
	byte _event = 0;
	// What a scene has to remember until the player leaves. Each scene gives its own names to them.
	int _sceneValues[kSceneValueCount] = {};
	bool _busy = false, _inventory = false, _summary = false, _refusing = false, _pointing = false, _choosing = false, _turning = false;
	bool _toolbarCalled = false, _toolbarEntered = false;
	// The player has left with a double click.
	bool _atOnce = false;
	// The music of the place does not start now.
	bool _quiet = false;
	// Who speaks is behind a door.
	bool _muffled = false;
	// Or on the left, at 0.
	float _voiceSide = 0.5f;
	bool _playerHidden = false, _fading = false, _animationTalks = false, _speaking = false, _inConversation = false;
};

} // End of namespace NextBigThing
} // End of namespace Hollywood

#endif
