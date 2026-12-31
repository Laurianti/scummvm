# Tools for The Next BIG Thing

The game keeps the logic of its scenes inside its program, not in script files. These ten
scripts take out of the program and of the data files everything that can be taken out
automatically, so that writing a scene starts from named functions and tables instead of a
disassembly. The last seven also run the code of the original, without its library of pictures: they
tell what an action has to do, how the characters move and walk, how a room has to look, and whether a
function that you have changed still does what the original does.

| Script      | Reads                         | Writes                                              |
|-------------|-------------------------------|-----------------------------------------------------|
| `lift.py`   | the program of the game       | a C++-like draft of every function                  |
| `tables.py` | the drafts and the data files | one C++ file for each room, and 30 tables           |
| `files.py`  | the data files                | rooms, texts, voices, sounds, routes, pictures      |
| `play.py`   | the program and the data files | what the original does for every action, a walkthrough, the story after each goal |
| `situations.py` | the scene files and the program | what the original does in the situations that one game does not meet, and the code that it never runs |
| `animations.py` | the scene files and the program | where the animations of each room are drawn, how they move and what each action shows, for the classes of the engine |
| `audio.py`  | the scene files and the program | the music, the noises and the sounds of the steps of each room |
| `walks.py`  | the program and the data files | every step of some walks in each room, to compare them with the ones of the engine |
| `picture.py` | the program and the data files | a picture of each room as the original draws it, with the player, a film of any action, what is different in a screenshot |
| `compare.py` | the scene files and the program | the functions that do not do what the original does |

They only work with The Next BIG Thing.

## In ten commands

```
python lift.py scene all          the drafts of the 49 rooms and of the 6 chapters, in out/
python tables.py all -o tables    the scene files and every table, in tables/
python files.py rooms             the rooms, their objects and what the player can do
python play.py game               plays the original from the start to the credits, in played/
python situations.py              adds the situations that this game has not met, in played/rooms/
python animations.py              the animations of the rooms and of the actions, in played/animations/
python audio.py                   what one hears in each room, in played/audio.txt
python walks.py                   the player walks in every room, step by step, in played/walks/
python picture.py                 how each room looks, in played/pictures/
python compare.py                 runs the scene files and the original side by side
```

`play.py` and `compare.py` take a minute or two each, `situations.py` about five, the others about
half a minute. You need:

- the game without copy protection, which is the GOG release: the program of the Steam release
  is encrypted;
- Windows and Python 3;
- `dumpbin.exe` and `undname.exe`, which come with the C++ tools of Visual Studio. Only
  `lift.py` uses them, and only the first time, to fill its `cache` folder.

The scripts look for the game in `C:\GOG Games\The Next BIG Thing`; `--game FOLDER` names
another folder. `-o FILE` writes to a file.

The drafts, the tables, what `play.py` writes and the `cache` folder contain the logic and the
texts of the original game: keep them on your disk, do not publish them. The `.gitignore` here
leaves `cache`, `out`, `tables` and `played` out of git.

## What do you want to do?

| I want to...                                   | Look at                                           |
|------------------------------------------------|---------------------------------------------------|
| write the code of a room                       | `tables/scenes/scene_A01.cpp`: every function of the room, with a name and with the calls already translated; `scene_A00.cpp` for what the rooms of chapter 1 share |
| change a function, and be sure that it still works | `python compare.py useLamp101`: runs it and the original, and tells the first thing that is different |
| see how a room has to look                     | `played/pictures/room104.png`, or `python picture.py 104 --at 560 800 2` with the player at a point |
| find what is different in a room of your engine | `python picture.py 104 --at 560 800 2 --with mine.png`: where your screenshot is not like the original |
| draw the animations of a room                  | `played/animations/scene_A01.cpp`: which ones are behind the player, in front or in the place of the player, and what fades |
| make the characters move                       | the same file: for each state of a character its frames, its sounds and the state that comes after |
| play the animations of an action               | the end of the same file: the frames, the layers and the sounds of each one, ready for `runActorReplacement()` |
| see how an action has to look                  | `python picture.py useLampWithDoor101`: a film of it, with the times of the original |
| know what the original does for an action      | `python play.py room 101 look trunk`: lines, walks, items, sounds, changes, one after the other |
| see whether the game can be completed          | `played/walkthrough.txt`: the actions from the start to the credits, tried on the code of the original |
| start from any point of the game               | `played/stories.cpp`: for each goal, a function that sets the variables, the items and the room |
| follow the story                               | `tables/goals.txt`: the 35 goals of the summary that the game shows to the player, how each one is reached, in the words of the game, and the variables that tell it |
| see how the rooms are connected                | `tables/map.dot`, a graph for Graphviz: what the player does to go from one to another |
| know what a room loads                         | `tables/graphics.txt`, then `python files.py animations RESOURCE.A01` for the frames and the place of each animation |
| know what the player can do in a room          | `python files.py rooms`: every object, where the player stands to use it, what each verb and each item runs; `tables/tests.txt` for the lines |
| see an animation, the player or the hotspots   | `python files.py sheets RESOURCE.A01 RESOURCE.SP1` for all the frames, `frame RESOURCE.A01 8 0` and `sprite RESOURCE.SP1 1 0 1` for one, `picture 101` for the hotspots |
| find where a line is said                      | `tables/lines.txt`                                |
| find the lines that the game never says        | `tables/check.txt` (a wrong number or a wrong variable in the original) and `tables/unused.txt` (candidates) |
| know what a variable of the story means        | `tables/scenes/flags.h`: what changes it, the goal that it closes and the hint of the game; `tables/flags.txt`: every function that changes it or reads it; `tables/puzzles.dot` for the whole picture |
| write the cursor, the bar at the top, the subtitles, the page of the goals | [The interface](#the-interface): the chunks, the places and the times |
| write the inventory                            | `tables/items.txt`: an enum for each chapter, the frames of each close-up, where items come and go; `scene_A00.cpp` for what the items do |
| write a dialogue                               | `tables/choices.txt`: every line to choose, its answer and when it is offered |
| write the help                                 | `tables/scenes/hints.cpp`: the hints of each chapter, in their order, and what each one waits for |
| make the player walk                           | [How the player walks](#how-the-player-walks), then `python walks.py 101 --with mine.txt` for the first step that is wrong |
| know where the player goes in a scene          | `python files.py routes RESOURCE.A01`, `tables/moves.txt`, `tables/zones.txt` |
| know how the player comes into a room          | the `Room` in each scene of the engine in this branch: its entrances, the doors that are always open, the sprites, what hides the player and where a click can take it, all compared with the original |
| play the music and the noises of a room        | `played/audio.txt`: what starts, stops or changes when the player comes in, and what comes now and then |
| play voices, sounds and videos                 | `python files.py voices`, `mouths`, `sounds`, `subtitles`; `tables/sounds.txt`, `tables/videos.txt` |
| know what the engine must offer to the scenes  | `tables/api.h`: the 125 functions that the scenes call, with what is known of each; `tables/needs.txt` for one scene |
| write less                                     | `tables/shapes.txt`: the functions that are the same in many scenes; `tables/unreached.txt`: the ones that nothing calls |
| test a room                                    | `played/rooms/room101.txt`: what comes out of every action, in a whole game and in the situations that it does not meet; `tables/tests.txt`: every action with the lines it can say |
| know what I do not have to write               | `played/never.txt`: the lines of code that the original never runs |
| check my reading of a function                 | `python lift.py func 401000`: the draft of the original function |
| give another name to a function or a variable  | add a line to `symbols.txt` and run the first two commands again |

## The scene files

`tables/scenes` holds one file for each room, `scene_A01.cpp` for room 101, and one for the code
that the rooms of a chapter share, `scene_A00.cpp` for chapter 1: its items, its goals, the
characters that turn up in more than one room. `hints.cpp` has the hints that the player can ask
for. The files of the rooms follow the layout that the Runaway 3 code had before each of its scenes
became a class:

- the `Room` line;
- a summary, as comments: the animations that the scene loads, with their chunk, their frames
  and the part of the room they cover, and the rooms it sends the player to;
- every function as a method of the engine, in the order of the original. A comment stands for the
  ones that nobody needs: what a video calls at every frame and does nothing, and what only gives
  their names to the saved variables;
- an enum of the hotspots of the room, and the function that runs the action of the player:
  a `switch` of the hotspot, the verb (`kLook`, `kUse`, `kTalk`, `kGo`: the same numbers as
  `RESOURCE.TAB`) and the item.

```cpp
const Room kRoom101 = {kRoom101, 1920, 1080, 12, "RESOURCE.A01", 0, 1, 3};

// 401000 in the original: use LAMP
void NextBigThingEngine::useLamp101() {
	if (!_state.flags[kUsedLamp101]) {
		walkTo(objects[kLamp101]);
		setLampState101(4);
		waitForLampState101(1);
		say(2, 0); // "It gives a warm light."
		_state.flags[kUsedLamp101] = 1; // the player has reached goal 3
		changeZone(4, 0);
	} else {
		say(2, 1); // "Too warm, in fact."
	}
}

enum Room101Spot {
	kLamp101 = 1, // LAMP
};

void NextBigThingEngine::room101Action(byte spot, Verb verb, byte item) {
	switch (spot) {
	case kLamp101:
		switch (verb) {
		case kUse:
			useLamp101();
			break;
		}
		break;
	}
}
```

The functions are drafts to rewrite, not code to compile. The names and the lines of this
example are invented, like the ones of the other examples of this page.

### The names

A function gets its name from what it is for, with the number of its room:

| The function                               | Its name                                             |
|--------------------------------------------|------------------------------------------------------|
| runs an action of the player               | `useLamp101`, `talkToGuard101`, `goToHall101`, `useKeyWithDoor101` |
| the same, on an item of the inventory      | `lookKey100`, `useOilWithKey100`: 100 for chapter 1, 200 for chapter 2... |
| is installed by the scene to draw the room | `drawRoom101`                                        |
| ... to move its animations on              | `animateRoom101`                                     |
| ... to show its objects in their state     | `showObjectsOfRoom101`                               |
| ... to find a place where the player can walk, near a click | `nearestWalkableInRoom101`          |
| ... to say behind what the player is       | `playerLayerOfRoom101`, `setMasksOfRoom101`          |
| opens the archive and loads the room       | `loadRoom101`, called by `enterRoom101`              |
| places the player on the way in            | `room101WayIn0`, `room101WayIn1`: one for each way in |
| frees the room on the way out              | `leaveRoom101`                                       |
| installs the functions of the scene        | `installRoom101`                                     |
| changes the state of something that moves  | `setLampState101`                                    |
| shows its next frame, or goes on to its next state | `advanceLampState101`                        |
| only waits for a state, or for another variable | `waitForLampState101`                           |
| tells whether it is in one of the states where it can stay | `isLampStill101`                    |
| starts the sounds of a room, its music, or both, in a chapter | `updateAmbience100`, `updateMusic100`, `updateRoomAudio100` |
| plays a sound now and then                 | `playRandomSound100`                                 |
| shows the items in their state             | `updateItems100`                                     |
| starts the line of another character       | `otherLine101`                                       |
| moves the mouth of a character             | `moveGuardAnimMouth101`                              |
| draws a character while it talks           | `drawGuardAnimTalking101`                            |
| gives the frame of a mouth                 | `playerMouthFrame101`, `otherMouthFrame101`          |
| prepares, runs and goes on with a dialogue | `setUpDialogue101`, `runDialogue101`, `waitChoice101` |
| plays a gesture of the player              | `playTakeAnimGesture101`                             |
| says a line over the close-up of an item   | `sayOverCloseUp100_16_0`: the room, the group and the index of the line |
| plays one video                            | `playVideoVA01`                                      |
| is used by one named function only         | `talkToGuard101Helper1`: a helper of that function   |
| is installed with a number that no object uses | `room101Function210`                             |
| saves or clears the variables of the room  | `saveRoom101`, `resetRoom101`                        |
| has a name in `symbols.txt`                | that name                                            |
| anything else                              | `room101_401A30`: its address                        |

About one function in thirteen still has its address in the name: neither its shape nor who uses it
tells what it is for. `tables/calls.txt` shows who calls each of them.

An animation that the original does not save has no name in the program: it is named after the
chunk it is loaded from. `animation12` is the animation of chunk 12 of the archive of the room,
and `animation[19 + a1]` one of a group that starts at chunk 19. Its fields are the ones of the
original: `iFotogramaActual` is the frame it shows, `changed` tells that it must be drawn again.
The tables use the same names.

The variables of the engine are named in `symbols.txt`: `objects[kLamp101].walkX`,
`playerMask[1].visible`, `sceneTimers[0]` (2 when it is time for the next frame),
`gameEngine.Sprite.camAct` (where the player is: `x`, `y`, `zone`, `direction`).

### The variables of the story

The original keeps the story in an array for each room, `A01_incid` for room 101 and `A00_incid` for
what the rooms of chapter 1 share, and nothing says what each number is for. `tables/scenes/flags.h`
gives a name to these 895 variables, and the scene files use them as the Runaway 3 code does:
`_state.flags[kTookKey101]`. The name tells what the player does to change the variable:

| What changes it                                   | Its name                                       |
|---------------------------------------------------|------------------------------------------------|
| looks at something, or examines an item           | `kSeenLamp101`, `kExaminedKey100`              |
| uses something                                    | `kUsedLamp101`, `kUsedKeyWithDoor101`          |
| gets an item                                      | `kTookKey101`                                  |
| talks to somebody, or says line 92, 3 to them     | `kTalkedToGuard101`, `kAsked101_92_3`          |
| goes to another place, or comes into a room       | `kWentToHall101`, `kVisitedRoom102`            |
| gets to another part of the chapter               | `kChapter1Phase`                               |
| does something else, or nothing changes it        | `kFlagA01_12`: its place in the original       |

- When a name is taken a number follows it: `kUsedLamp101_2`.
- In `flags.h` each variable has its name in the original, what changes it, the goal of
  `tables/goals.txt` that it closes, and the hint that the game gives to the player until then.
- These names come from rules, and you will find better ones. Change them in your copy of the scene
  files, `flags.h` included, or for good with a line like `A01_incid[3] kFoundKey` in `symbols.txt`.
- All the tables and the other scripts write the same names. `play.py` understands the original ones
  too.
- A few variables are reached with a computed number and stay in their array, `_state.E07_incid[a1]`.
  The functions that clear or save everything still name the arrays.

### The calls

The calls that always have the same shape in the original are written as calls of the engine.
Everything else is left as `lift.py` wrote it.

| In the drafts                                                       | In the scene files            |
|---------------------------------------------------------------------|-------------------------------|
| `engine.say(101, 2, 0);` then `(*waitPlayerLine)(1, 1, 1, 1);`      | `say(2, 0);`                  |
| `sub_401A80(101, 3, 0);`, that starts the line of another character, then `(*waitLine)(1, 1, 1, 1, &sub_401AC0);` | `say(3, 0);` |
| one of the two, then another function that waits: `sub_401B00(1, 1, 1, 1);`, `sub_401C00();` in a dialogue, `waitItemLine();` for an item | `say(3, 0);` |
| one of the two, as the last thing the function does                 | `say(3, 0);`                  |
| one of the two, anywhere else                                       | `startLine(3, 0);`            |
| `(*sceneAnimate)();` `(*sceneDraw)(0, 1);` `engine.updateScreen();` | `nextFrame();`                |
| `engine.goToRoom(1021, 0);`                                         | `goToRoom(kRoom102, 1);`      |
| `engine.walkTo(camAct.x, camAct.y, 630, 890, 3, 0, 1);`             | `walkTo(630, 890, 3);`        |
| the same, to `objects[5].walkX`, `objects[5].walkY` and `objects[5].facing` | `walkTo(objects[kLamp101]);` |
| `engine.placePlayer(630, 890, 3, 0, 255);`                          | `placePlayer(630, 890, 3);`   |
| a list on the stack, then `engine.changeMaps(2, &local_8);`         | `changeZone(4, 0);` `changeObject(2, 0);` |
| `(*wait)(160, 0);`                                                  | `wait(160);`                  |
| `chapter.addItem(5);`                                               | `addItem(kKey);`              |
| `takeItem(5, 1, 101, 4, 0, 3, 0, 0, 0);`, `showItem(5, 101, 4, 0, 0, 500);` | `takeItem(kKey, 4, 0);`, `showItem(kKey, 4, 0);` |
| `SND_Reproducir(2, -1, 45, 1, 0, 0.3f, ...);`                       | `playSound(45, 0.3f);`, with the name of the sound as a comment |
| `SND_ReproducirPasoAni(..., 0, 0.3f, 0.0f);`                        | `playStep(0.3f);`             |
| `if (A01_incid[6] < 2)` a line and `A01_incid[6]++`, or else one of these lines by chance | `say(2, nextLine(_state.flags[kSeenLamp101], 2));` |
| `animation12.SetFrame(0);`, then a loop that shows one more frame every time that a timer ends, until 18 | `animate(12, 1, 18);` |
| the same, with another animation that goes along on a layer of the room | `animate(12, 1, 18, 13);` |
| `videos.openVideo(videoSlot, "DATAV\\VA02.000")`, with what plays it and closes it | `playMovie("VA02.000");` |
| `texts.setOption(0, 1, 1, 2, 101, 92, 3, 101, 93, 3, 1, 0, 0, 0);`  | `setOption(0, 1, 1, 2, 92, 3, 93, 3);` |
| the 40 lines of the loop of a dialogue, that are the same in every room | `do {` `if (!choose()) break;` `sayChosenLine();` `sayAnswer();` `} while (nextMenu());` |
| `if (!setHelpStep(3)) showHelpPicture(4);` `startHelpLine(100, 90, 12);` `waitHelpLine();` | `hint(3, 12, 4);` |
| `randomNumber() % 100`                                              | `_random.getRandomNumber(99)` |
| `A01_incid[6]`                                                      | `_state.flags[kSeenLamp101]`  |
| `A01_ucLampState`, another variable of the saved games              | `_state.A01_ucLampState`      |
| `engine.updateScreen()`, `(*sceneDraw)(0, 1)`                       | `updateScreen()`, `sceneDraw(0, 1)` |
| `sub_401000()`, a function of the scene                             | `useLamp101()`                |

- `say` waits for the line; `startLine` does not. The speaker of a line is in its text, so the
  same `say` stands for the player and for the others; the function that the original passes
  to draw the mouth of the other character is dropped. When somebody else is talking the comment
  tells who: `say(3, 0); // 9: "Good evening."` is a line of speaker 9 of `tables/speakers.txt`.
- What changes just after a line, in the original, changes while somebody is saying it. In the scene
  files it is before the line: `_state.flags[kUsedLamp101] = 1;` `say(12, 0);`.
- In a dialogue the original waits with a function of the scene, `waitChoice101`. After the lines it
  also waits for the animations that have just been started, so the scene files still call it after
  the gestures.
- A line of another room keeps the room: `say(0, 1, 0);`.
- The number of `goToRoom` is room × 10 + the way in. The other argument is kept when it is not 0:
  with `doubleClicked` the player appears in the next room without walking in.
- The third number of `walkTo` and `placePlayer` is where the player faces: 0 is up, 2 right, 4 down,
  6 left, and the odd numbers are the diagonals. An object has its own `facing`: when the original
  uses another one it comes after the object, `walkTo(objects[kLamp101], 5)`.
- `changeZone(4, 0)` turns a walking zone into another one, or into 0, where the player cannot walk.
  `changeObject` does the same with the hotspots.
- The second number of `playSound` and the first one of `playStep` are the place of the sound, from 0
  on the left to 1 on the right. `playSound(45, 0.3f, 0.8f)` has a volume too, when it is not 1.
  `playStep` is a step on the ground where the player is, `playStep(0.3f, 2)` one on ground 2. The
  sounds that keep a channel are left as they are.
- `nextLine(flag, 2)` gives 0 and 1, once each, and then one of them by chance.
  `nextLine(flag, 2, 3)` does the same with 3 and 4.
- `animate(12, 1, 18)` shows the frames from 1 to 18 of `animation12`, one every 80 ms, in the place
  of the player. What starts with a frame comes just before it: in `animate(12, 1, 8);`
  `playSound(45, 0.3f);` `animate(12, 9, 18);` the sound starts with frame 9. When it starts with the
  first one there is `waitForTick();` before: it waits until it is time for a frame.
- `animate(12, 1, 18, 13)` also shows the same frames of `animation13`, on its layer. When the numbers
  are not the same they come after it: in `animate(12, 5, 8, 13, 4, 1)` the other one goes from 4 back
  to 1. `animateLayer(13, 1, 18)` only shows the one on the layer. `played/animations` tells which
  layer it is.
- The loops that do anything else with an animation, in some sixty functions, are left as they are:
  see [The actions](#the-actions) for what they show.
- `playMovie("VA02.000", &playVideoVA02Helper1)` calls that function at every frame of the video.
- `setOption(0, 1, 1, 2, 92, 3, 93, 3)` puts a line in a dialogue. It is in menu 0, with number 1,
  it can be seen (1), and menu 2 comes after it; 255 would end the dialogue. The player says
  `say(92, 3)` and gets the answer `say(93, 3)`: without an answer the last two numbers are not there.
  When four more come after them, they are the last ones of `struct Option` in `symbols.txt`.
- `choose()` shows the lines of the menu and waits until the player has chosen one; it is false when
  the player leaves with Escape. `sayChosenLine()` says it and `sayAnswer()` answers. `nextMenu()`
  goes on to the menu that comes next, and is false at the end of the dialogue. What only happens
  with some lines is in a function of the room, that has the words of the player next to each `case`.
- `hint(3, 12, 4)` is hint 3 of its chapter: the line `say(90, 12)`, and picture 4 when the player
  asks for help again at the same point. With two pictures, `hint(3, 12, 4, 5)`, they take turns.
  `sayHint(13)` is one more line. `setHelpGesture(1)` chooses the gesture for the next line.
- The names of the items are the ones of `tables/items.txt`, and the saved variables are the
  fields of `tables/state.cpp`.

In the Runaway 3 code the closest calls are:

| In these files                             | In the Runaway 3 code                                     |
|--------------------------------------------|-----------------------------------------------------------|
| `say(2, 0)`                                | `say(row, variant)`                                       |
| `say(2, nextLine(flag, 2))`                | `repeatLine(flag, row, count)`                            |
| `goToRoom(kRoom102, 1)`                    | `enter(room, position, facing)`                           |
| `walkTo(630, 890, 3)`                      | `walkTo(x, y, facing)`                                    |
| `animate(12, 1, 18)`                       | `animate(chunk, first, last)`                             |
| `playSound`, `playStep` between two of them | `playEffect(sample)`, `playFootstep()` in `animationSound(chunk, frame, reverse)` |
| `playMovie("VA02.000")`                    | `playMovie("DATAVB06.000")`                               |
| `takeItem(kKey, 4, 0)`, `showItem(kKey, 4, 0)` | `take(item, speech)`, `showItem(item, speech)`        |
| `removeItem(kKey)`                         | `removeItem(item)`                                        |
| `setOption(0, 1, 1, 2, 92, 3)`, for each line of a menu | `options.push_back({row, variant})`       |
| `if (!choose())`                           | `if (choose(options) < 0)`                                |
| `hint(3, 12, 4)`, `hint(3, 12, 4, 5)`      | `hint(step, variant, first, repeat)`, `alternate(step, variant, first, second)` in `chapter1Hint()`: there `first` is the picture of the first time, -1 for none |

The classes for the animations of the Hollywood Monsters code take the same numbers:
`animate(12, 1, 8);` `playSound(45, 0.3f);` `animate(12, 9, 18);` is
`AnimationFrameRange(1, 18, 80).soundAt(9, 45)`, and the other animation of `animate(12, 1, 18, 13)`
is what `mappedLayerFrames` wants. `animations.py` writes them, for every action of the game.

## The tables

`python tables.py NAME` prints one table; `python tables.py all -o FOLDER` writes them all.
`--drafts FOLDER` tells where the drafts are (the default is `out`, next to the scripts).

A line of a table names the scene, the function and what the player does to run it, then what
the table is about and the condition, as the drafts write it:

```
A01      401000 use LAMP                              -> room 102 way in 1  if !kUsedLamp101
```

The condition holds everything that leads there: the `if`s around, and the ones before that return.

**What a scene loads and shows**

- `graphics`: what each scene loads from the archive of its room: background, areas, maps,
  routes, alpha layers and animations, with the object that holds each animation.
- `frames`: the frames that the scenes show of every animation, function by function.
- `gestures`: the animations that take the place of the player.
- `zones`: when a scene changes a walking zone or an object of its room.
- `moves`: where the player walks and is placed, at which object, and how long the scenes wait.
- `exits`: where each scene sends the player: the room and the way in.
- `map`: the same as a graph for Graphviz, with what the player does to go from a room to another.
  The dashed ways are the ones that the story takes by itself.

**What a scene says and plays**

- `lines`: every text that a function names, with the functions that say it.
- `choices`: the dialogue menus: every line the player can choose, the answer, and when.
- `speakers`: for every speaker number, how many texts, the colour of its lines, the animations that
  move the mouth while it talks, which tell who it is, the effect of the sound library on its voice,
  like `Robot`, and the objects the player talks to when it speaks.
- `sounds`: the sounds (kind 2) and the music (kind 1) of each scene, with the name they have
  in the sound archive of the chapter.
- `videos`: the videos that each scene opens, and the frames it plays of them.
- `unused`: the texts that no function names. `unvoiced`: the lines said without a voice.

**The state of the game**

- `goals`: the 35 goals of the summary that the game shows to the player, chapter by chapter: when
  each one appears, when it is done, and what the player did, in the words of the game. Read in
  order they are a walkthrough.
- `flags`: every variable of the scenes, with the functions that change it and read it, and the
  goal that it closes. The ones of the story also have their name in the original.
- `puzzles`: what opens what, as a graph for Graphviz: an action changes a variable that
  another action reads.
- `items`: an enum of the items of each chapter, with the frames of their close-up and their
  icon, and where the player gets and loses them. Every chapter numbers its items from 1, and
  chapter 5 does it twice: from room 510 on the items are others.
- `state`: the variables that the game saves, as a C++ structure. The story is in `scenes/flags.h`.
- `statistics`: the counters of the game and the functions that change them.

**The engine**

- `api`: the functions of the original engine that the scenes call, as C++ declarations with
  the note of `symbols.txt`.
- `engine`: all the functions of the original engine, object by object.
- `strings`: the functions that have no name yet, with the strings they use: hints for a name.
- `calls`: every function of every scene: what it is for, who calls it and what it calls.
- `unreached`: the functions of the scenes that nothing calls, installs or points to: likely
  left over, so not worth writing first.
- `shapes`: the functions that have the same shape in many scenes, that is, that only differ in
  numbers, names and texts. Nearly a third of the functions of the scenes are in one of these
  groups: write each group once, in the engine. The scene files mark them.
- `needs`: what each scene needs from the engine: the functions it calls, most used first.
- `interface`: the chunks of `RESOURCE.IFZ`: what they are and which function loads them.

**Testing**

- `tests`: a sheet for the testers: every action of every room, with the lines it can say.
- `check`: what the scenes do, compared with the files of the game.

Three tables are guesses to check, not facts: `unused` (a line can be said in a way the table
does not see), the objects that `speakers` gives to each speaker, and the purposes that `calls`
gives to the functions without a player action.

### The check

`python tables.py check` compares what the scenes do with the files of the game:

- every animation that a scene loads must be an animation chunk, and every alpha layer a DDS;
- every frame that a scene shows must be one of the frames of its animation;
- every room, line, option, item, sound and video that a scene names must exist;
- every point where the player is sent or placed must be in a walking zone;
- the close-up of every item must be inside the video of the items of its chapter;
- the items of room 510 must have the names that the program gives them;
- something must change every variable of the story that a scene looks at;
- every condition on one of these variables must be true for some of the numbers that it can have.

It prints how many it checked of each kind, then what does not match: today 66 out of 10,379. Most
are mistakes of the original:

- A `line` whose text does not exist: the game shows nothing there. When the room of such a line is a
  number from 1 to 6, the check also shows the text of the same group under room 100, 200..., which
  is where the lines of that chapter are.
- A `variable` that nothing changes, or a `condition` that is never true: the scene counts with a
  variable and looks at another one, or it waits for a number that does not come. What is behind it
  is never seen.

## play.py

`play.py` runs the machine code of the original on a small processor written in Python,
`machine.py`. The scenes, the dialogues and the inventory are the original code. What the engine
draws, plays, waits for or reads from the disk is replaced by a few lines of Python. So it can
tell what the original does without starting the game.

### One action

```
python play.py room 101                            every action of room 101
python play.py room 101 look trunk                 one action, or the ones that hold these words
python play.py room 101 look trunk kUsedLamp101=1  with this value in the story
python play.py room 101 --after 2                  with the story as it is after goal 2
python play.py room 100                            what the player does with the items of chapter 1
```

It takes a few seconds, and the answer is written like the scene files. An invented example:

```
use KEY with DOOR: function 401500
    // 1, with kUsedKeyWithDoor101 = 0
    walkTo(630, 890, 3); // at DOOR
    startPlayerAnimation();
    animate(12, 1, 8);
    playSound(45, 0.3f); // A01_Key.wav
    animate(12, 9, 18);
    endPlayerAnimation(1);
    say(12, 0); // 3: "It fits."
    removeItem(kKey);
    changeZone(4, 0);
    _state.flags[kUsedKeyWithDoor101] = 1; // was 0
    // 2, with kUsedKeyWithDoor101 = 1
    say(12, 1); // 3: "It is open already."
```

- An action is repeated until it gives nothing new. Each result starts with its number and with
  the variables that its code looked at. The changes of the story come last.
- The number before the words is who says them: see `tables/speakers.txt`.
- The player comes in by the way in 1. `room 1012` is the way in 2 of room 101.
- Without anything else the story is the one of the start of the chapter. Many objects are not in
  their room yet, and what one does with them "cannot be done with this story". The numbers of
  `--after` are the ones of `tables/goals.txt`; it needs what the next command writes.

### The whole game

`python play.py game` starts from the first scene and tries everything, until it gets to the
credits. Then it looks for the few actions that are needed, follows them from the start to the
end, and writes in `played`:

- `walkthrough.txt`: these actions, 269 with the ones to go from a room to another, with the lines
  to choose in the dialogues, the items that come and go and the 35 goals.
- `stories.cpp`: a function for each goal, that puts the variables, the items and the player where
  they are when the goal has just been reached. A command of the debugger that calls them lets you
  start from there.
- `rooms/room101.txt`, `rooms/items100.txt`...: everything that came out of the 4402 actions that it
  tried, to compare with what your scene does. [`situations.py`](#situationspy) adds what this game does not meet.

### What it does not tell

- How things look and how long they take. There are no pictures, and every timer is always due:
  what happens has the order of the original, not its times. `animations.py` has the times of the
  animations.
- How the other characters move meanwhile: that is what `animations.py` is for.
- Everything that chance can bring: the random numbers are always the same ones.
- How to solve three puzzles where one has to see or to hear something: the exam of room 302, the
  sarcophagi of room 304 and the dance of room 508. There `play.py` reads the answer from the
  variables, and the walkthrough only says that the right object changes every time.

## situations.py

One game does not do everything: the player uses an item without looking at it, asks a question before another one,
never comes in by some door. `situations.py` looks for what is left out.

```
python situations.py            all the rooms
python situations.py 101 104    some rooms; 100 is for the items of chapter 1
```

First it plays the game twice, on the original and with the scene files in its place: so it knows which lines of code
run. Then in every room:

- It does the actions of `RESOURCE.TAB` that the game has not done: 485 of 2209.
- For every line of code that has not run it reads what the line waits for: the conditions around it, and the ones
  around the calls that lead there. It takes the moment of the game that is the nearest to them, changes the few
  variables that are missing, and does the action again. The same for what happens while the player comes in.
- When a line waits for something else it tries that too: other random numbers, another way into the room, a double
  click on the exit, Escape in a dialogue.

What the original does then goes to `played/rooms`, after the results of the game, with the words `made up`. An
invented example:

```
use LAMP: function 401000
    // 1, 3 times, with kUsedLamp101 = 0
    say(2, 0); // 3: "It gives a warm light."
    _state.flags[kUsedLamp101] = 1; // was 0
    // 2, made up, with kUsedLamp101 = 2, kTookBulb101 = 1
    say(2, 3); // 3: "It does not work any more."
```

- The variables only get values that the code of the original can give them. But perhaps not all of them together: a
  result like this can be one that no player ever sees.
- Of the lines of code behind the actions and the ways into the rooms one game runs 88%. With these situations it is 96%.
- `never.txt` lists the others, when the player would notice them: about a hundred lines. Where it says `never` the
  original never gives a variable the value that the line waits for: the line is not worth writing, and often there is a
  mistake.

## animations.py

```
python animations.py               all the rooms: played/animations/scene_A01.cpp...
python animations.py 101 104       some rooms, on the screen
```

It plays the game as `play.py` does, notes where the original draws each animation, then looks at how
each one moves. There is a file for each room, with the name of its scene file.

### Where they are drawn

First comes a table of all the animations that the room loads, from the back to the front, as the
`SceneLayerSpec` of the Hollywood Monsters code. An invented example:

```cpp
// The player is over layer 1 when y < 850, else layer 2.
// The masks that hide a part of the player: chunk 4 always, chunk 5 when zone == 3.
// Layers that fade: 1, in useLamp101.

static const SceneLayerSpec kLayers101[] = {
	{kSceneAnimationBehindActors,      9,   2, nullptr, 0, true,   0}, // 0: animation9, layer 0, painted; frame 0 when !kTookKey101, 1 when kTookKey101
	{kSceneAnimationBehindActors,      7,  37, nullptr, 0, true,   0}, // 1: A01_FireAnim, layer 1; addLoop(1, 80, 37)
	{kSceneAnimationScenePlaced,       6,  40, nullptr, 0, true,   0}, // 2: A01_LampAnim, layer 2, in front of the player when y < 850; kLampStates101
	{kSceneAnimationActorReplacement, 12,  18, nullptr, 0, false,  0}  // 3: animation12; useKeyWithDoor101
};
```

- A row has the chunk of the animation, how many frames it has, whether one can see it, and with which
  frame, the first time that the player can act in the room. The comment has the number of the row, the
  name of the animation in the scene file, and the layer where the original draws it.
- The original draws the background, layer 0, then up to nine layers one over the other, and the
  player right after one of them. What is on that layer or before it is behind the player, the rest
  is in front. In 20 rooms that layer changes, nearly always with the place of the player: what is
  behind at one place and in front at another is `kSceneAnimationScenePlaced`. `x`, `y` and `zone`
  are the ones of the player.
- `kSceneAnimationActorReplacement` is what the original draws in the place of the player.
- `painted`: the frames that were there before stay under the new one. On layer 0 they become a part
  of the background.
- At the end there is how it moves:
  - a call of `RealtimeAnimationTracks`, with the number of the row, the milliseconds and the frames.
    The five animations with more than 256 frames do not fit there, and only have the numbers;
  - the table of its states, that comes below, or `with` when it goes along with that table;
  - the frame that it shows at each point of the story;
  - or else the functions that draw it.
- A mask is a chunk as large as the room, that hides the player where something of the background is
  in front. The original does not use it for what it draws in the place of the player.

There are 462 animations in these tables. The five that nobody has seen, all of room 508, are named
in a comment.

### How they move

Nearly everything that moves in a room has a state, a number: in each state its animation goes from
a frame to another one, and then another state comes. In the scene files this takes two long
functions, one for the first frame of each state and one that moves the frames on. `animations.py`
runs them and writes what it sees, a line for each state. An invented example:

```cpp
// _state.A01_LampAnim. The state is in _state.A01_ucLampState:
// setLampState101 sets it, advanceLampState101 moves it on every 80 ms.
static const AnimationState kLampStates101[] = {
	{  0,   0,  1}, // 0: waits 10 to 42 turns; by chance also 2
	{  1,  12,  0}, // 1: sound 40 at 8
	{ 20,  13,  3}, // 2: with animation7 8 to 1
	{ 21,  21,  3}  // 3: talks from 21; 0 when _state.flags[kUsedLamp101] is 1
};
```

- The three numbers are the first frame, the last one and the state that comes after, like in the table
  of `advanceGuard` in the Runaway 3 code. A state with itself after it goes on until the scene
  changes it.
- The sounds have the frame where they start. `with` tells another animation that goes along, `talks
  from` the first of the frames of the mouth.
- How many turns a state waits, and what comes by chance, is what has been seen in 12 tries: the
  odds are in the function.

The 75 tables, with 659 states, stand for 147 functions, 7,900 lines of the scene files.

### The actions

When the player does something the scene moves some animations by itself and waits for them: one in
the place of the player, often others on the layers, with their sounds, and now and then the light or
the alpha of a layer. `animations.py` runs each of these actions once more, with a clock as fast as
the real one, and writes what it has seen, frame by frame, for the classes of the Hollywood Monsters
code. An invented example:

```cpp
// useKeyWithDoor101(): 1.1 s, after walkTo(410, 880, 3)
static ActionOverlaySpec useKeyWithDoor101() {
	static const byte kFrames[] = { 1, 2, 3, 4, 5, 6, 6, 6, 6, 5, 4, 3, 2, 1, 0 };
	static const byte kLayer2[] = { 13, 14, 15, 16, 17 };
	return ActionOverlaySpec(12, 18, kFrames, ARRAYSIZE(kFrames), 80).noFinalFrameDelay()
		.residentSoundAt(3, 6) // a step, at 0.3
		.soundAt(6, 45, 80) // Door.wav, at 0.3
		.mappedLayerFrames(2, kLayer2, ARRAYSIZE(kLayer2), 7) // A01_LampAnim
		.hookAt(12, 1); // setLampState101(3)
}

// Then say(12, 0).
```

- A function has the name that it has in the scene file, and the comment has the same call. An
  `ActionOverlaySpec` is for `runActorReplacement()`: `runActorReplacement(useKeyWithDoor101());`. An
  `AnimationFrameRange` is for `playAnimationFrames()`, when nothing takes the place of the player: a
  comment tells the layer.
- The layers are the rows of the first table of the file.
- An action that waits for something else, like a line or a video, is in more than one part. The comments
  tell what there is before, between and after them.
- An action that does not always go in the same way has a function for each way that comes out when one
  tries everything, with a letter after its name: the comment tells the arguments, or the variable that
  makes the difference. The scene file has the other ways, if there are some.
- `residentSoundAt` is a step, with the number of the ground. `at 0.3` is the side of a sound, from 0 to
  1 like in the scene files: the engine has no place for it.
- `hookAt` is for what the engine has no call for: the comment tells what it is, and the same number
  is always the same thing in a room. How the light changes, or the alpha of a layer, is in a comment.
- `noFinalFrameDelay()` is nearly everywhere because the original goes on as soon as the last frame is
  there.

The files compile as they are after `animation_layers.h`, `animation_player.h` and `action_overlay.h`,
with an `AnimationState` made of three numbers. There are 250 functions, for the 190 actions of the
game that move animations of their own.

## audio.py

```
python audio.py                    all the rooms, in played/audio.txt
python audio.py 101 104            some rooms, on the screen
```

Each chapter has a function that changes the music and the noises when the player comes into a room,
and one that goes on with them. `audio.py` runs both for every room and tells what they ask for, and
the sounds of the steps on each kind of ground. An invented example:

```
room 101
    background 0  0 (Night.mp3), volume 0.4
    background 1  if it is playing: volume 0.2, side 1
    music 0       after a silence, 5 or 6, volume 0.8; goes on from where it had stopped, volume 0.8
    now and then  30 (Owl00.wav) or 31 (Owl01.wav), volume 0.1 to 0.4
    steps on 2    28, 29 or 30, and 31 for the last one
  when kVisitedRoom102 is 1
    music 0       if it is playing: fades out, to go on from there another time
```

- `background` and `music` have some channels each, that go on from a room to the next one. What is
  not there stays as it is.
- The number of a sound is its slot in the archive of the chapter: `python files.py sounds`. Many
  have no name.
- `steps on 2` is where map 6 of the room is 2. These sounds are in `RESOURCE.S00`. The original takes
  one of the first three by chance, never the same twice in a row, and the fourth one when the player
  stops.
- The volume goes from 0 to 1. The side goes from 0, the left, to 1, the right; it is not there when
  the sound comes from the middle.
- `after a silence`: when a music is over the original waits for 60, 90, 120 or 150 seconds, by
  chance, then starts one of these.
- A music fades out, and in when it goes on, in two seconds.
- What also depends on the place of the player in the room is not there: see `playRandomSound100`.

### How loud it is

The library of the original changes these numbers before it plays a sound. A voice in the middle comes out
at 0.8, a movie at 1.

- **The kind.** Background, music, steps and interface are multiplied by 0.7. Voices and the other sounds are
  not.
- **The speakers.** The left one gets volume × (1 - side), the right one volume × side. Then what is up to 0.5
  is multiplied by 1.6, and what is above becomes 0.6 + 0.4 of it.
- **The steps** have the volume 0.7 × (0.5 + height of the player / 2000), and come from where the player is on
  the screen.
- **The interface** has the volume 0.7. Its sounds are in `RESOURCE.S00`: 0 when the cursor becomes another one,
  1 for a new item and for a goal, 6 for the pause, 12 for what has no effect.

### The voice of the robots

Speakers 7, 8, 9, 17, 18, 29, 30, 31 and 33 are robots. Before their lines the scenes set `bAudioFXRobot`, and the
library makes the voice go through two filters:

- it is multiplied by 0.7 + 0.3 × sin(2π × 1500 × t), with t in seconds;
- the tones around 1000 Hz get louder: with s the complex frequency divided by 2π × 1000, the filter is
  (s² + 3.606 s + 1) / (s² + 2.394 s + 1).

`bAudioFXOclusion` is for what is behind a wall, like Tobby in its house in room 102: only the lower tones pass.

`bAudioFXFiltroBP` is for the voice that comes from a record in room 514: only the tones around 2000 Hz pass. With s
the complex frequency divided by 2π × 2000, the filter is 1.25 s / (s² + 1.25 s + 1).

## walks.py

```
python walks.py                                 30 walks in every room, in played/walks
python walks.py 101 --count 200                 one room, with more walks
python walks.py 101 --walk 600 800 2 900 860    one walk, on the screen: from a point, facing right, to another one
python walks.py 101 --with mine.txt             the first step that is different in each walk of your engine
```

The original plans a walk at once, from the first step to the last one. This script puts the player on a
point of the floor, asks the code of the original to go to another one, and writes the steps. An invented
example:

```
walk 600 800 1 0 900 860 255 19     from x, y, facing 1, at frame 0, to x, y, facing 255; 19 steps
600 800 1 13 700                    a step: x, y, facing, frame, height
600 800 1 14 700
...
628 806 3 12 704
```

A step takes 80 ms. The directions go from 0, up, to 7, up left, and 255 means that it does not matter. The
walks are chosen by chance, but they are always the same ones. Some are short, and some start in the middle
of another walk, as when the player clicks again.

To check your engine, let it read the lines that start with `walk`, do the same walks and write them in the
same way. The number of the steps and the heights can be left out, and one pixel more or less does not
matter: every program rounds in its own way.

### How the player walks

These are the rules of `findRoute` (40BA10) and `addSteps` (408EB0). Code written from them takes the same
steps as the original in all the 1,200 walks of 40 rooms, with what is at the end for some of them. In the
other rooms the player does not walk.

- **The floor** is map 0 as it comes from the archive: what the scene has changed in it does not count. A
  player that is outside the floor is still in the last zone where it was.
- **The way.** Inside a zone the player goes straight to the end. It also does it to get to another zone, if
  it can: all the line must be on the floor, or have the floor in one of the eight pixels around. Otherwise it
  goes to the next zone that the routes say, and crosses at the point where the squares of the distances from
  where it is and from the end have the smallest sum. When another zone comes after that one, there is a
  second candidate, the point that is the nearest to the player: it wins if from there the next crossing is
  nearer. Then the same again from that point.
- **Where it faces.** On each leg: up or down if it goes further that way than to a side; right or left if it
  goes up or down less than 0.176 of what it goes to the side, ten degrees; a diagonal otherwise.
- **How many steps.** The table `strides` says how long a step is at full height, from up, clockwise: 11, 28,
  48, 28, 11, 28, 48, 28 pixels for Dan, 8, 19, 33, 19, 8, 19, 33, 19 for Liz. The player is Liz in chapters
  1, 4 and 5, Dan in the others. The length of a leg is how far it goes to the side or, when the player faces up
  or down, how far it goes that way. With h1 and h2 the heights at the two ends, the steps are
  length / (stride × (h1 + h2 / 2) / 1000) × (|h2 - h1| / 850 + 1), rounded; a half goes down. The original
  does add half of h2 to all of h1.
- **Where it stops.** Only at frame 3 or 9, when a foot is on the ground. If the last step would be one or two
  frames after them, there are one or two steps less; if not, there are more. When it is already there, with
  less than half a step to go, it does not take any.
- **How long each step is.** The height changes by the same amount at each step, and a step is as long as the
  stride at its height. Then all of them are multiplied by the same number, so that they end at the right
  point. In the other direction, the one that does not count for the length, they are all the same. The
  positions are cut to whole numbers, not rounded.
- **The frames.** At rest it is 0. To leave: 13, 14 and 11 in the same place, then an eighth of a turn at each
  step, the shortest way, clockwise for half a turn. Then 12, 1, 2 and so on, up to 12, and again from 1.
  Between two legs the next frame is for the turn, and is left out when there is nothing to turn. At the end it
  turns to where it has to face, and then 15, 16, 0 after frame 3, or 17, 18, 0 after frame 9. At rest it
  never faces right or left: it ends down right or down left.
- **Another click.** The new walk starts from the next frame. From 13 and 14 it goes on with 11, from 15 with
  15 and 3, from 16 with 3, from 17 with 17 and 9, from 18 with 9. A click on the place where the player already
  is only turns it: 13, 14, the turn, 0. If it has to stop where it is in the middle of a walk, it turns up, goes
  on in the same place to frame 2 or 8, turns to where it has to face, and then 17, 18, 0.
- **The sound** of a step comes with frames 2, 8 and 15, and the last one with 0. Map 6 says on what ground, and
  [audio.py](#audiopy) which sound.

Some scenes have something of their own:

- rooms 101, 201 and 603 say where the player faces when it goes from a zone to another one, and in some of
  the zones: see `findRouteInRoom101`;
- in rooms 101, 201 and 203 it never goes straight to the end;
- room 203 has other numbers in the place of 850 in two of its zones;
- in room 102 the height comes from where the player is, not from map 7, and in rooms 304 and 309 it can be
  more than 1000: see `heightInRoom102`.

## picture.py

```
python picture.py                       every room at the start of its chapter, in played/pictures
python picture.py 104                   one room, by the way in 1
python picture.py 1043 kTookKey104=1    by the way in 3, with this value in the story
python picture.py 104 --after 2         with the story as it is after goal 2: see play.py
python picture.py 104 --at 560 800 2    with the player at this point, facing right
python picture.py 102 --screen          only what is on the screen, 1920 by 1080
python picture.py 104 --with mine.png   where a screenshot of your engine is different
python picture.py useLampWithDoor101    a film of an action
```

It goes into the room as `play.py` does and stops when the player can act there. The code of the
original says which frame is on each layer and where the player is; the pixels come from the
archives.

With `--with` it also looks for what is different in a screenshot of your engine, that must be as large as the
picture: for a room that scrolls, add `--screen`. Put the player at the same point with `--at`. An invented
example:

```
room104_with.png: 5120 of 2073600 pixels are different
    3040 pixels between 400, 320 and 600, 760
    2080 pixels between 1200, 80 and 1280, 160
```

The first place here is somebody who was at another frame, the second one is the cursor. The picture has
only what is different, over black: something on the wrong layer, or a player of the wrong size, is seen at
once. Differences of eight levels or less, out of 255, do not count.

There are no words, no icons and no inventory in them. The player stands still, and the other
characters are at the frame where they happen to be.

A film is a PNG picture that moves: open it with a browser. The name is the one of any function of the
scene files, like the ones at the end of the files of `animations.py`. The script tries everything in its
chapter, and films the time when that function shows more, with the layers, the fades and the times of the
original. The lines and the walks take no time. It is as large as the room, so some films take 50
megabytes.

### How the original draws the player

- A picture of the player is 1080 pixels large and tall. Its point at 541, 890 is where the player is.
- Its size is the height that map 7 gives there, divided by 1000.
- When map 8 gives an angle the player leans: what is above the feet goes to the right by its distance
  from them, multiplied by the tangent of the angle.
- Maps 2 to 5 choose four lights for the place. Their colours, each divided by 255, multiplied by one
  another, multiply the ones of the picture, and change smoothly from a corner to the others.
- The shadow goes under the body, with the colour that the last three lights give it. Its alpha is
  160 when they say 100: nearly everywhere they say from 60 to 80.
- The masks take away what they cover, shadow included. Then all this goes over the layer that
  `playerLayerOfRoom104` says.

## compare.py

`compare.py` runs the functions of the scene files and the ones of the original from the same point
of the game, and tells the first thing that they do in a different way. So you can give a function
better names or a simpler shape, and know at once whether it still does the same.

```
python compare.py                      all the functions
python compare.py scene_A01            the functions of a file
python compare.py useLamp101           some functions, by name or by address
python compare.py --scenes FOLDER      the scene files of another folder
```

`tables.py` writes the scene files again every time: work on a copy. The folder can also hold only
the files that you have changed. An invented example, with two mistakes:

```
scene_A01.cpp:120 useLamp101
    line 126: say(2, 1); // 3: "Too warm, in fact."
        the original: say(2, 0); // 3: "It gives a warm light."
scene_A01.cpp:140 lookLamp101
    leaves 0 in _state.flags[kSeenLamp101]
        the original: 1
```

- The comment `// 401000 in the original` tells which function to compare with: keep it. A function
  without it is one of yours, that the others can call.
- It reads the C++ that a scene needs: variables with any name, arrays, pointers to an animation,
  `for (int i = 0; i < 6; ++i)`, `? :`, `MIN` and `MAX`. When there is something else it says where.

### How it compares

1. It plays the chapters as `play.py` does. When the game calls a function the original runs, then
   everything goes back to where it was and the one of the scene file runs. They must say, show and
   do the same things in the same order, leave the same memory, last as many turns of the game and
   ask for as many random numbers.
   The memory also tells on which layer each animation is drawn, and where.
2. It runs every function by itself too, with other values in the variables that it looks at, until
   no new piece of it runs, nor of the original.
3. It plays the chapters once more with the functions of the scene files in the place of the original
   ones: every action must give the same result.

As `tables.py` writes them, 3243 of the 3257 functions of the scenes do what the original does, and
none does something else. The 14 left do not run here: `-v` tells why. 30,748 of the 32,599
statements have run, and the 4,515 actions of the third step have the same results.

### What it does not see

- The statements that do not run: a function tells how many they are when you ask for it by name.
- What is not played: a call that only loads something, or that draws the player or the whole room, can
  be missing. The timers are always due, so a timer that starts with another number makes no difference.
- A `say` in the place of a `startLine`: where the original only starts a line, both are the same.
- The engine of the original, in `out/before_scenes.cpp`: only the scenes are compared.

## Mistakes of the original

Do not write these as they are:

- **Room 201 can freeze.** When the player uses the FALCON SPIRIT, function 455BA0 draws the lines to
  choose among the ones that have not been said yet, and it does not see that there are none left:
  - of the first group, when `kChapter2Phase`, `kSeenStudios203` and `kSeenZeppelin203` are set and
    `kUsedFalconSpirit201` is neither 0 nor 31;
  - of the third group, when `kUsedFalconSpirit201_3` is 255 and `kUsedFalconSpirit201_4` is 0:
    `python play.py room 201 use falcon kUsedFalconSpirit201_3=255` shows it.
- **Rooms 206 and 516 can change a zone or an object by chance.** `showObjectsOfRoom206` and
  `showObjectsOfRoom516` count more changes than they list, and the others are what is left on the
  stack. The scene files and `play.py` only have the ones that are listed.
- **The player runs out of words.** After a few times there is no line left for the KITCHEN KNIVES of
  room 406: the function counts to 3 and waits for 4. For the BALE OF HAY of room 505 it counts with
  `kUsedBaleOfHay505` and looks at `kTookSewingKit505`. The BAG of room 517 has the same counter as
  the boxes around it, `kUsedCactus517`. To find more of them, look for `// nothing` in
  `played/rooms`.
- **Some lines wait for something that never happens.** The counter of the MANSION of room 202 changes only when it is
  not 0 any more, so the player always gives the first answer. The one of the GROUND of room 402 goes to 1 every time.
  The TOP HAT with DUCKY, in room 305, counts with the variable of another action. The CHAIR of room 607 waits for a
  variable that is 1 and 2 at once. `played/never.txt` has all of them.
- **Room 104 loses two lines.** In `lookBallroom104` an `else` is missing: from the second phase on the first
  line starts, and the next one takes its place at once. The first time that the player comes in,
  `room104WayIn1` leaves out the line of FitzRandolph if he is still looking away at the end of the walk.
- **The guards of room 104 can have fewer than three questions.** After `kAsked104_92_1`, `setUpDialogue104`
  also counts a question that is already in the menu.
- **The robot of room 106 can do everything at once.** It wakes up at the end of a breath, which
  `waitForRobotState106` waits for. If the player calls it at frame 0, between two breaths, the end is 116
  frames away: before it listens it drinks, falls asleep and wakes up again.
- **Two items have the same counter.** The CAVIAR takes its line from `kFlagA00_33`, that nothing
  changes, and counts with `kExaminedGlasses100`, the one of the GLASSES.
- **Some lines are never said.** In room 607 the function of the dialogue counts the pairs of lines
  from 20 to 29 with `F07_incid[10]`, but takes them from `F08_incid[10]`: it says the first pair
  five times. The others are in `tables/check.txt`, under `variable` and `condition`.
- **A line of room 515 is never offered.** `setUpDialogue515` looks for item 23, that is not in that
  inventory: 23 is the number of the name of the PIECE OF APRON, and its item is 8.
- **A saved game forgets goal 23.** Its variable, `g_1FF0D50`, is not among the ones that are saved.
- **The first hint has a picture or not by chance.** `setHelpStep` (41B6F0) forgets to say that the
  step is new: it returns what is left in a variable that has no value. `hint` shows the picture
  only from the second time on, as the code around it means.
- **The party can play a noise in place of the music.** `playRandomSound100Helper1` (433B00) takes
  seven numbers from lists of six. After the last list it finds 0, which is the noise of the night, or
  the number of the last sound that came from the doghouse.
- **Room 108 asks for sprites that are not there.** `loadPlayerSprites(1, 1, 0)` is for a bank of
  `RESOURCE.SP1` that is empty: the original leaves the ones of the room before.
- **Some lines have no text**: see `tables/check.txt`.

## files.py

| Command                               | What it gives                                              |
|---------------------------------------|------------------------------------------------------------|
| `rooms`                               | Every room of `RESOURCE.TAB`: its objects by name, the icons of the cursor over them, where the player stands to use them and faces, the function that each verb and each item runs, and what the player does before it |
| `rooms --cpp`                         | The rooms as `Room` lines for the engine                   |
| `texts [ROOM...]`                     | The texts, with their id, speaker and the channel of their voice |
| `voices`                              | The voice of every text: archive, offset and size          |
| `mouths`                              | The frames of the mouth for every spoken text              |
| `sounds`                              | The sounds of the `RESOURCE.S0x` archives, slot by slot    |
| `subtitles`                           | The lines of every video, with the frame where each starts |
| `animations [ARCHIVE...]`             | The animations of the rooms: frames and the part of the room they cover |
| `routes [ARCHIVE...]`                 | The walking routes of the rooms: where the zones touch, and the way from each zone to the others |
| `sprites`                             | The sprites of the player: banks and frames in each direction |
| `sheets [ARCHIVE...]`                 | Writes a PNG picture for each animation, with all its frames, small and numbered; for `RESOURCE.SP1`... one for each bank and direction of the player. `-o` names the folder |
| `frame ARCHIVE CHUNK FRAME`           | Writes one frame of an animation of a room as a PNG picture |
| `sprite ARCHIVE BANK DIRECTION FRAME` | Writes one frame of the player as a PNG picture, with its shadow |
| `picture ROOM`                        | Writes a see-through PNG of a room: every object in its colour, the walking zones in white. Put it over the background |
| `chunks ARCHIVE`                      | The chunks of an archive, with their kind                  |
| `extract ARCHIVE CHUNK`               | Writes one chunk to a file: `extract RESOURCE.A01 0` is the background of room 101 |

## lift.py

The program was built without optimizations, so its machine code is very regular: `lift.py`
reads it and writes a C++-like draft of every function, with `if`, `while`, `for` and `switch`
in place of the jumps.

```
python lift.py scenes                 the scenes found in the program
python lift.py scene A01              the draft of a room; A00 is the code that the rooms of chapter 1 share
python lift.py scene all              one file for each scene in out/, plus before_scenes.cpp
python lift.py func 401000 401050     the draft of single functions, by address
python lift.py names                  the saved variables, with their original names
python lift.py rooms                  what every object of every room does, and its function
python lift.py api                    the engine and library functions that the game code calls
python lift.py stats                  how much is understood, and the self-check
```

- With `scene all`, `-o` names the folder of the drafts, in place of `out`. The folder also
  gets `saved_names.txt`, the output of `names`, and `before_scenes.cpp`, which holds the engine.
- `api` and `stats` look at the code from the address 41A000 on, where the game code starts.
  `stats` takes another address to start from: `python lift.py stats 430000`.
- `api` lists, most used first, the functions of the libraries and the engine functions that
  have no name in `symbols.txt` yet.

### How to read a draft

```cpp
// look LAMP
// 00401000
void sub_401000() {
	if (!A01_incid[2]) {
		engine.say(101, 1, 0); // "What a strange lamp."
	} else {
		engine.say(101, 1, 1); // "I have looked at it long enough."
	}
}
```

- The first line tells what the player does to call the function: an action on an object, or an
  item of the inventory used with it. It comes from `RESOURCE.TAB`, where every object of a room
  has the number of a function for each action; the scene puts its functions in that table
  (`functions[202] = sub_401000`).
- `sub_401000` is the function at that address. `g_5A0000` would be the variable at that address.
- Names come from three places: `symbols.txt`; the code that saves a game, which gives 284
  variables their original names; and the graphics and sound libraries of the game
  (`PS_GFXLib.dll`, `PS_SNDLib.dll`), whose function names are in the program: `SetFrame`,
  `DrawFrame`, `SND_Reproducir`...
- When the numbers of a call make the id of a text (room, group, index), the text is shown as a
  comment.
- `a1`, `a2` are the arguments, `local_8` a local variable, `r12` the result of a call that is
  used more than once.
- `asm(...)` marks an instruction that the tool does not understand; the header of the function
  says how many places are not understood.
- `B(...)`, `W(...)`, `D(...)` read a byte, a word or a double word at a computed address:
  `W(&g_5A0000 + a1 * 48)` is a word in an array of things of 48 bytes that has no name yet.
- `m_2E` is the field at offset 0x2E of an object that has no description yet.
- `byte local_C[8]` is a list that the function keeps on the stack.

### symbols.txt

`symbols.txt` gives names to the addresses of the program. It is meant to grow by hand: add a
line when you understand what a function or a variable is, then run the tools again. Every
name you add shows up in all the drafts, the scene files and the tables.

```
407910 say(room, group, index)    # shows a line of text
52CCA0 engine                     # the game object
52CCC2 functions[300*4]
1FAB515 objects[32] Object
4ED130 @ftol

struct Object 161
    0x04 walkX                    # where the player stands to use it
    0x08 walkY
```

- A line holds an address in hexadecimal, a name and, after a `#`, a note. Empty lines and lines
  that start with `#` are skipped.
- A function with a name is called by that name. A method is written after the name of its
  object: `engine.say(...)`.
- The names between brackets are the ones of the parameters. A pointer to a function can have them
  too, and gives them to all the functions that it gets: `scenePlayerLayer(Step step, Layer *layer)`.
- `name[count*size]` is an array of `count` elements of `size` bytes, and its elements are
  written `name[index]`.
- `struct` describes an object: its size, then the offset and the name of its fields, in lines
  that start with a space. `name Type` is an object, `name[count] Type` an array of them, and the
  drafts then show `objects[2].walkX` in place of an address. The variables that have a name in
  the saved games can have a type, or a number of elements and their size, as well.
- `1FEC744 *talk104 Animation` is a variable that points to an object: the drafts then show
  `talk104->iFotogramaActual`.
- `A01_incid[3] kFoundKey` gives a name to a variable of the story. `A04_incid[15-16]` tells the ones
  that stay in their array, because a function reaches them with a computed number.
- The tools look for many of the names that are there now, to find the rooms, the items, the goals
  and the calls that they translate: add names, but do not change those.
- A name that starts with `@` is a function of the compiler that the tool handles itself:
  `@ftol`, `@pow`, `@acos` and `@sqrt` take their numbers from the FPU, `@cookie` and `@chkstk` check
  the stack and are left out of the drafts.
- A question mark in a note marks a guess.

### How much it gets right

On the game code (3570 functions, 232,000 instructions): 99.5% of the functions are fully
understood, and 7 functions still need a `goto`.

`stats` also checks every draft against the original: each of the 28,632 calls and of the 40,294
statements must be written exactly once. What the compiler adds is then folded: `switch (x)` for a
copy of `x` in a variable of its own, where the cases get their numbers back,
`new ResourceFile(...)` for the memory and the constructor, one line for the copy of a structure.

That every condition and every expression is right is what `compare.py` finds out, for the scenes. The
drafts of the engine have no such check: when a detail matters, look at the instructions of the
original, in `cache/code.asm`.

### Known limits

- A structure passed by value to a function is shown as `stack`, unless it is a step of the player.
- A value that stays in a register from one block of code to another is shown with the name of
  the register (`eax`, `ecx`).
- Unsigned and signed comparisons are written in the same way.

## The formats

- **Archives** (`RESOURCE.A01`, `RESOURCE.IFZ`...): the size of the table, the offsets, the
  sizes, then the chunks. A room archive starts with the background (JPEG), the areas, the maps
  and the routes.
- **Areas and maps** (chunks 1 and 2 of a room archive): the areas are runs of an area number
  and a length, two 16-bit numbers each, row after row. The maps are nine tables of 65536
  bytes that give, for an area, its walking zone (table 0; zone 0 is where the player cannot
  walk), its object (table 1), its lights (2 to 5), the sound of the steps (6) and the planes that
  give the height (7) and the tilt (8) of the player.
- **Walking routes** (chunk 3 of a room archive): two tables for 32 zones. The first gives, for
  a zone and the one next to it, up to 20 points where the player can cross from one to the
  other (x and y as 32-bit numbers; the list ends at x = 65535): the original takes the nearest.
  The second gives, for any two zones, up to 30 bytes: the zones to go through, in order.
- **Animations**: a count of frames, a table of 14 bytes for each frame (offset, left, right,
  top, bottom, number of spans), then the spans: x, y, mode, count and the pixels. Mode 6 is
  BGR, 7 is BGR with alpha. The sprites of the player also have 8, the inside of the shadow, that has
  no pixels, and 4, its edge, with one byte of alpha.
- **Sprites of the player** (`RESOURCE.SP1`..., one for each chapter): four banks of nine
  chunks, some of them empty. The last two numbers of `loadPlayerSprites(1, 0, 1)` choose one, bank
  0 × 2 + 1: the first is 1 for the pictures in the shade, that go in the darker rooms, the second one is for
  the clothes, and only chapter 5 has two of them. A bank is a table of 8 directions by 123 frames, with 44
  bytes for each frame (offset, spans of the body, spans of the shadow, the rectangle of the body and the one
  of the shadow), and one chunk of spans for each direction.
- **Rooms** (`RESOURCE.TAB`): a count, the ids, the offsets, and for each room:
  - its size, the limits of the scrolling and the ones of the player;
  - the planes for the height and the ones for the tilt of the player: a number and three points
    x, y, z, as floats;
  - the lights: four groups, one for each of the maps from 2 to 5. A light has its number, then red,
    green and blue, 16 bits each, on the four corners of the player (top left, top right, bottom
    left, bottom right), then the colour of the shadow and how dark it is, out of 100, a byte each;
  - the objects, 27 bytes each: number, icons that the right button swaps, first icon, kind and
    direction of the arrow of an exit; then nine 16-bit numbers: the place where the player walks
    to, the one to turn to, the ones of the icon and of the name (x and y each), and one more;
    then four bytes, of which the second is where the player faces and the third is 1 for an exit
    that a double click leaves at once. Object 0 is the floor;
  - what each verb on an object runs, and what each item used on an object runs, 5 bytes each:
    object, verb or item, function (16 bits), and what the player does before: 0 turns to the
    object, 1 walks there, 3 walks there without stopping, 255 nothing.

  The functions are numbers: a scene installs its own from 201 on, a chapter the ones of its
  items from 101 on. The rooms 100, 200... are the inventories: their objects are the items.
- **Texts** (`RESOURCE.003`): a count, the sorted ids, and one record of 403 bytes for each text:
  401 bytes of text, the speaker and the channel of the voice; the colour of a line depends on its
  speaker. Every byte of a text is xored with the byte
  before it; the first one with the low byte of the record number. An id is
  room × 100000 + group × 1000 + index × 10 + variant. The variants 1, 2... are the next parts
  of a long line: the original shows them one after the other. Group 99 holds the names of the
  objects, where a variant is another name for the same object, and the rooms 100, 200... hold
  the lines and the names of the inventory items of their chapter. From room 510 on the items are
  numbered from 1 again, and their names are the ones from 15 to 28 of room 500.
- **Voices and sounds** (`Dataa/DATAA0.000`..., `RESOURCE.S00`...): a count and entries of 49
  bytes: offset, size, kind (1 for MP3, 0 for WAV) and a name of 20 UTF-16 characters. A voice
  is named after the id of its text (`10102000.mp3`). The voices of chapter N are in `DATAAN.000`
  and its sounds in `RESOURCE.S0N`.
- **Mouths** (`RESOURCE.004`): a table of (offset, size) pairs, one for each record of
  `RESOURCE.003`, then one byte for each step of the mouth while the line is said: a
  step lasts 40 milliseconds.
- **Subtitles** (`Datav/*.001`, next to the video of the same name): text. For each line a
  comment with the Spanish words, `B` and the frame where it starts, `F` and the room, the group
  and the index of the text.
- **Items** (`Datav/VA00.000`..., one video for each chapter, and `VE50.000` from room 510 on): the
  close-up of an item is a run of frames of the video, 49 for most items; the frames are counted
  from 1.
- **Pictures of the help** (`RESOURCE.G01`): JPEG pictures of 500 × 325. The original shows
  the picture "first of the chapter + number", and the chapters start at 0, 25, 137, 50, 72 and
  151.
- **Interface** (`RESOURCE.IFZ`): chunks 0 to 4 are the cursors, 16 in a row, in cells of 52,
  64, 72, 84 and 96 pixels; a font is two chunks, 7 bytes for each character and then the
  pixels. `tables/interface.txt` lists what is known of the others.

## The interface

What the original does with the chunks of `tables/interface.txt`, on a screen of 1920 by 1080. The numbers in
brackets are the functions, for `python lift.py func`.

- **The first pages** (420250). After the logos, `Datav/VZ02.000` and `Datav/VZ01.000`, the original asks who is
  playing: the players are over chunk 69, and a new one chooses its picture over chunk 70. Then it chooses the
  difficulty (421440), over chunk 77. There are a flag, chunk 88: this program always takes the one of France, frame
  3, but frame 6 is the one for English; the picture of the player, chunk 72 at 754, 258; the difficulty, chunk 85 at
  1001, 338; two bars, frame 100 of chunk 83 at 746, 266 and at 746, 314, and over them chunk 82 at the same places:
  frame 1 when there is the help, or 0, and 3 when there are the objects, or 2. Below them there are chunk 78 and Dan,
  chunk 94. The text is in group 92 of room 0, with its middle at 960, 995.
- **The difficulty** goes from 1 to 3. Chunk 78 rests at frames 0, 8 and 16, Dan at 0, 7 and 16, and the next one of
  his has the eyes shut. After a click chunk 78 moves first, a frame every 40 ms, then Dan, one every 80 ms, and all the
  rest changes at the end. It only matters for the bar at the top: from 2 on there is no help, and with 3 no objects
  either. Their buttons stay at frame 13, and a click or their key gives the cursor for what has no effect.
- **The buttons of these pages** are circles, with nine frames: 0, then 1 to 7 under the mouse, one every 40 ms, and 8
  when they do nothing. Back is chunk 26, at 146, 977, and play is chunk 81, at 1777, 977, with a radius of 75; the
  arrows are chunks 79 and 80, at 683, 800 and at 1237, 800, with a radius of 82.
- **The menu** (423AE0) is a dashboard, chunk 20, with the flag. The scene is in the windscreen, 724 by 408 at 598, 297:
  chunk 39 is the mask for its corners, from the bottom, and chunk 23 goes over it. The buttons have the nine frames
  of the first pages, and are in the map of chunks 21 and 22. From 1 to 13 they are chunks 25 leave, 26 back, 27 and
  28 the volume, 30 the sound, or 29 when it is off, 31 the credits, 32 save, 33 load, 34 delete, 35 and 36 the next and
  the previous rows, 37 the subtitles, 84 the statistics. Their texts are in group 93 of room 0.
- **The volume** is chunk 24, a frame for each hundredth: it changes by one every 40 ms while the button is held, by
  four when the sound goes off or comes back. Chunk 38 tells whether there are the subtitles, from frame 0 to 7.
- **The saved games** (426090). The windscreen goes up by 29 pixels every 40 ms, eight times. The pictures are 214 by
  121, three in a row, 224 pixels from one to the next. One can choose from the row at 629, 535; the ones 131 pixels
  above and below it are in the shade, chunk 55. Under the mouse a picture has a border, and is in the windscreen too.
  A game never takes the place of another one, and its name starts with a number.
- **To leave and to delete** the menu asks first: the windscreen is black, with chunk 41, no, and chunk 40, yes. Frame
  1 is for the mouse. There are 15 reasons to leave, from text 50 on, and 11 to stay, from text 30.
- **The credits** are chunk 56, 12742 pixels long, that goes up over chunk 86 between 627, 300 and 1293, 702: three
  pixels every 40 ms. The first and the last 24 rows fade.
- **The statistics** (4271B0) are over chunk 87, 36 pages with the texts of group 94. Only the time, the clicks, the
  items and the way are true, with 2000 steps to a mile: the other numbers start by chance and get larger every time.
- **The panel of the player** (426C60) has its bars at 1414, 303 and at 1414, 351, the picture at 1422, 295 and the
  difficulty at 1669, 390. The first bar tells how many of the 145 hints are left, the second one in how many of the
  43 rooms the player has never asked for the objects.
- **The cursor** (40E750). Chunk 4 of `RESOURCE.IFZ`, cells of 96 pixels, and the point of the cursor is the
  middle. Its cells: 0 to 7 the cross, 8 to 15 look, 16 to 23 use, 24 to 31 use when the object has the arrow
  1, 32 to 39 talk, 47 for what has no effect. The arrows of the exits start from 48, 24 cells for each
  direction. There is a new cell every 80 ms. The cross goes from 0 to 7 and back; the others go to 7, stay
  there for seven times more and come back. An arrow of kind 1 opens with 4, 6, 7 and then goes between 16 and 23, one
  of kind 2 between 8 and 15.
- **An item on the cursor.** Chunk 4 of the archive of the chapter, `RESOURCE.A00`: 15 cells for each picture,
  8 that go and come back, and 7 for when it is over something.
- **The name of an object** has the font of 36 pixels. It goes on the side of the cursor where there is more
  screen: the point that decides is the one of the name.
- **The bar at the top** (4287C0) opens when the mouse is on the first row of the screen, or with Esc, and
  closes when it leaves 600, 0 - 1320, 160. Its buttons are chunks 42 to 46, an animation each: help, objects,
  inventory, goals, menu. They are circles: the middles are at 670, 70, at 810, 70, at 960, 80, at 1110, 70 and at
  1250, 70, the radius is 60, and 72 for the inventory. Their names are the texts of group 94 of room 0. The
  middle one starts, the next ones when it is at frame 2, and so on: a frame every 40 ms, up to 5, or to 12 for
  the one under the mouse. At the end all the bar fades away, by 25 of 255 every 40 ms.
- **The inventory** (41F2C0). The room in sepia, chunk 17 over it, and seven columns by three rows of items:
  the first one is at 276, 248, the next ones 196 pixels away. The pictures are in chunk 5 of `RESOURCE.A00`, six
  frames for each item: the last ones shine. It closes when an item leaves 252, 223 - 1668, 856.
- **Sepia.** Red is (0.393 r + 0.769 g + 0.189 b) / 1.12, green (0.349 r + 0.686 g + 0.168 b) / 1.2 and blue
  (0.272 r + 0.534 g + 0.131 b) / 1.2.
- **The lines** have the font of 48 pixels, 43 from a row to the next one, 1680 at most. Behind them there is a
  box with round corners, black at one half, with 30 pixels more at the sides and 15 above and below. Its middle is
  at 960 and its bottom at 1070. The code says 950 and 1060, but the layer of the lines starts at 10, 10. In a
  dialogue the line under the mouse is orange, 255, 160, 0.
- **All the objects** (41E400). The room in sepia without the player, and over each object its own cursor, at the
  point of its icon. The one under the mouse moves. Any click closes it.
- **The goals** (41A2A0). The page is chunk 6 of `RESOURCE.A00`. The pictures of the goals are chunks 7 to 11, with
  frame 0 to do and frame 1 done, and chunk 12 has the lines between two goals that are done. Chunks 51 to 54
  of `RESOURCE.IFZ` are their borders, large and small, to do and done: they shine under the mouse. Chunk 48
  goes around the page, and chunk 47 tells how much of it one sees. Chunks 13 and 14 of `RESOURCE.A00` are the
  areas and the maps of the page: a goal is an object, and object 13 is what closes it. A click on a goal that is
  done says a line of group 90 of room 0.
- **A click** while the player walks changes its way at once: see [Another click](#how-the-player-walks). What it
  does on an object comes when the player gets there.
- **A double click**, within half a second. On the floor, if there are 14 steps or more to go, the player goes on
  for ten steps while it fades away, and at the same time it comes back in the last ten steps of its way; the
  screen gets there in 800 ms. There are no sounds of steps. On an exit that is marked for it the player leaves at
  once, and for this a click on an exit waits for half a second before the player starts. The objects of
  `RESOURCE.TAB` have the mark: "leaves at once".
- **At rest** the player moves after 3 or 4 seconds: 37 to 41 or 79 to 85, by chance. After 35 seconds more, 59 to
  75 and back to 41, or 103 to 119 and back to 85. It stays at 111, with the eyes shut at 112, until one chance in a
  hundred at every frame. It goes back to 0 with 76 to 78 from the first side, with 120 to 122 from the other
  one. When it faces right or left it stands still.
- **The keys.** Enter is a click, Esc goes on with a line or opens the bar, Tab is the inventory, F1 the help, F2 the
  objects, F3 the goals, F4 the menu, the space bar the pause.
- **The pause.** Everything stops, with chunk 63 of `RESOURCE.IFZ` in the middle of the screen and a black of 160 of
  255 over the rest. Its sound comes at the start and at the end.
- **The help** (41AF80). `Datav/VX01.000` is the narrator: three gestures of 75 frames. When he starts to talk the
  frames go on, whenever the mouth changes, up to the 74th and again from the first one; before he stops the last
  four bring him back. From the second time that the player asks for the same hint the movie is `VX02.000`, with
  the picture of the hint at 1150, 287.
