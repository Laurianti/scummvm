# Tools for The Next BIG Thing

The game keeps the logic of its scenes inside its program, not in script files. These three
scripts take out of the program and of the data files everything that can be taken out
automatically, so that writing a scene starts from named functions and tables instead of a
disassembly.

| Script      | Reads                         | Writes                                              |
|-------------|-------------------------------|-----------------------------------------------------|
| `lift.py`   | the program of the game       | a C++-like draft of every function                  |
| `tables.py` | the drafts and the data files | one C++ file for each scene, and 28 tables          |
| `files.py`  | the data files                | rooms, texts, voices, sounds, routes, pictures      |

They only work with The Next BIG Thing.

## In three commands

```
python lift.py scene all          the drafts of the 46 scenes, in out/
python tables.py all -o tables    the scene files and every table, in tables/
python files.py rooms             the rooms, their objects and what the player can do
```

Each takes a few seconds. You need:

- the game without copy protection, which is the GOG release: the program of the Steam release
  is encrypted;
- Windows and Python 3;
- `dumpbin.exe` and `undname.exe`, which come with the C++ tools of Visual Studio. Only
  `lift.py` uses them, and only the first time, to fill its `cache` folder.

The scripts look for the game in `C:\GOG Games\The Next BIG Thing`; `--game FOLDER` names
another folder. `-o FILE` writes to a file.

The drafts, the tables and the `cache` folder contain the logic and the texts of the original
game: keep them on your disk, do not publish them. The `.gitignore` here leaves `cache`, `out`
and `tables` out of git.

## What do you want to do?

| I want to...                                   | Look at                                           |
|------------------------------------------------|---------------------------------------------------|
| write the code of a room                       | `tables/scenes/scene_A01.cpp`: every function of the scene, with a name and with the calls already translated |
| know what a room loads                         | `tables/graphics.txt`, then `python files.py animations RESOURCE.A01` for the frames and the place of each animation |
| know what the player can do in a room          | `python files.py rooms`, or `tables/tests.txt` with the lines of each action |
| see an animation, the player or the hotspots   | `python files.py frame RESOURCE.A01 8 0`, `sprite RESOURCE.SP1 1 0 1`, `picture 101` |
| find where a line is said                      | `tables/lines.txt`                                |
| find the lines that the game never says        | `tables/check.txt` (a wrong number in the original) and `tables/unused.txt` (candidates) |
| give a name to a flag                          | `tables/flags.txt`: who changes it and who reads it; `tables/puzzles.dot` for the whole picture |
| write the inventory                            | `tables/items.txt`: an enum for each chapter, the frames of each close-up, where items come and go |
| write a dialogue                               | `tables/choices.txt`: every line to choose, its answer and when it is offered |
| make the player walk                           | `python files.py routes RESOURCE.A01`, `tables/moves.txt`, `tables/zones.txt` |
| play voices, sounds and videos                 | `python files.py voices`, `mouths`, `sounds`, `subtitles`; `tables/sounds.txt`, `tables/videos.txt` |
| know what the engine must offer to the scenes  | `tables/api.h`: the 144 functions that the scenes call, with what is known of each; `tables/needs.txt` for one scene |
| write less                                     | `tables/shapes.txt`: the functions that are the same in many scenes; `tables/unreached.txt`: the ones that nothing calls |
| test a room                                    | `tables/tests.txt`: every action with the lines it can say |
| check my reading of a function                 | `python lift.py func 401000`: the draft of the original function |
| give a name to a function or a variable        | add a line to `symbols.txt` and run the three commands again |

## The scene files

`tables/scenes` holds one file for each scene, in the layout of the Runaway 3 code:

- the `Room` line of each room of the scene;
- a summary, as comments: the animations that the scene loads, with their chunk, their frames
  and the part of the room they cover, and the rooms it sends the player to;
- every function of the scene as a method of the engine, in the order of the original;
- an enum of the hotspots of each room, and the function that runs the action of the player:
  a `switch` of the hotspot, the verb (`kLook`, `kUse`, `kTalk`, `kGo`: the same numbers as
  `RESOURCE.TAB`) and the item.

```cpp
const Room kRoom101 = {kRoom101, 1920, 1080, 12, "RESOURCE.A01", 0, 1, 3};

// 401000 in the original: look LAMP
void NextBigThingEngine::lookLamp101() {
	if (!_state.A01_incid[3]) {
		say(2, 0); // "It gives a warm light."
	} else {
		setLampAnimFrame101(4);
		waitForUcLampState101(1);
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
		case kLook:
			lookLamp101();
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
| runs an action of the player               | `lookLamp101`, `talkToGuard101`, `goToHall101`, `useKeyWithDoor101` |
| is installed by the scene to draw the room | `drawRoom101`                                        |
| ... to move its animations on              | `animateRoom101`                                     |
| ... to show its objects in their state     | `showObjectsOfRoom101`                               |
| opens the archive and loads the room       | `loadRoom101`, called by `enterRoom101`              |
| places the player when he comes in         | `room101WayIn0`, `room101WayIn1`: one for each way in |
| frees the room when he goes out            | `leaveRoom101`                                       |
| installs the functions of the scene        | `installRoom101`                                     |
| only sets the frame of one animation       | `setLampAnimFrame101`                                |
| only waits for a variable                  | `waitForUcLampState101`                              |
| starts the line of another character       | `otherLine101`                                       |
| moves the mouth of a character             | `moveGuardAnimMouth101`                              |
| draws a character while it talks           | `drawGuardAnimTalking101`                            |
| plays a gesture of the player              | `playTakeAnimGesture101`                             |
| says a line over the close-up of an item   | `sayOverCloseUp100_16_0`: the room, the group and the index of the line |
| plays one video                            | `playVideoVA01`                                      |
| is used by one named function only         | `talkToGuard101Helper1`: a helper of that function   |
| is installed with a number that no object uses | `room101Function210`                             |
| has a name in `symbols.txt`                | that name                                            |
| anything else                              | `room101_401A30`: its address                        |

About a quarter of the functions still have their address in the name: neither their shape
nor who uses them tells what they are for. `tables/calls.txt` shows who calls each of them.

An animation that the original does not save has no name in the program: it is named after the
chunk it is loaded from. `animation12` is the animation of chunk 12 of the archive of the room,
and `animation12.iFotogramaActual` the frame it shows, as the original calls that field. The
tables use the same names.

### The calls

The calls that always have the same shape in the original are written as calls of the engine.
Everything else is left as `lift.py` wrote it.

| In the drafts                                                       | In the scene files            |
|---------------------------------------------------------------------|-------------------------------|
| `engine.say(101, 2, 0);` then `(*waitPlayerLine)(1, 1, 1, 1);`      | `say(2, 0);`                  |
| `engine.say(101, 2, 0);` as the last thing the function does        | `say(2, 0);`                  |
| `engine.say(101, 2, 0);` anywhere else                              | `startLine(2, 0);`            |
| `sub_401A80(101, 3, 0);` then `(*waitLine)(1, 1, 1, 1, &sub_401AC0);`, where the first only starts the line of another character | `say(3, 0);` |
| `(*sceneAnimate)();` `(*sceneDraw)(0, 1);` `engine.updateScreen();` | `nextFrame();`                |
| `engine.goToRoom(1021, 0);`                                         | `goToRoom(kRoom102, 1);`      |
| `engine.walkTo(camAct[3], camAct[5], 630, 890, 3, 0, 1);`           | `walkTo(630, 890, 3);`        |
| `(*wait)(160, 0);`                                                  | `wait(160);`                  |
| `chapter.addItem(5);`, `showItem(5, ...)`, `takeItem(5, ...)`       | `addItem(kPigment);`, `showItem(kPigment, ...)`, `takeItem(kPigment, ...)` |
| `SND_Reproducir(2, -1, 45, ...);`                                   | the same, with the name of the sound as a comment |
| `randomNumber() % 100`                                              | `_random.getRandomNumber(99)` |
| `A01_incid[6]`                                                      | `_state.A01_incid[6]`         |
| `engine.updateScreen()`, `(*sceneDraw)(0, 1)`                       | `updateScreen()`, `sceneDraw(0, 1)` |
| `sub_401000()`, a function of the scene                             | `lookLamp101()`               |

- `say` waits for the line; `startLine` does not. The speaker of a line is in its text, so the
  same `say` stands for the player and for the others; the function that the original passes
  to draw the mouth of the other character is dropped.
- A line of another room keeps the room: `say(0, 1, 0);`.
- The number of `goToRoom` is room × 10 + the way in. A second argument that is not 0 is kept.
- `walkTo` is only translated in this shape, which is 224 of the 231 calls of the game.
- The names of the items are the ones of `tables/items.txt`, and the saved variables are the
  fields of `tables/state.cpp`.

In the Runaway 3 code the closest calls are `say(row, variant)`, `enter(room, position, facing)`
for `goToRoom`, `walkTo(x, y, facing)`, `take(item, speech)` and `showItem(item, speech)` for
`takeItem` and `showItem`, `removeItem(item)`, `playMovie("DATAVB06.000")` for the videos, and
`choose(options)` for the menus of `tables/choices.txt`.

## The tables

`python tables.py NAME` prints one table; `python tables.py all -o FOLDER` writes them all.
`--drafts FOLDER` tells where the drafts are (the default is `out`, next to the scripts).

A line of a table names the scene, the function and what the player does to run it, then what
the table is about and the condition, as the drafts write it:

```
A01      401000 look LAMP                             -> room 102 way in 1  if !A01_incid[3]
```

**What a scene loads and shows**

- `graphics`: what each scene loads from the archive of its room: background, areas, maps,
  routes, alpha layers and animations, with the object that holds each animation.
- `frames`: the frames that the scenes show of every animation, function by function.
- `gestures`: the animations that take the place of the player.
- `zones`: when a scene changes a walking zone or an object of its room.
- `moves`: where the player walks and is placed, and how long the scenes wait.
- `exits`: where each scene sends the player: the room and the way in.

**What a scene says and plays**

- `lines`: every text that a function names, with the functions that say it.
- `choices`: the dialogue menus: every line the player can choose, the answer, and when.
- `speakers`: for every speaker number, how many texts, the colour of its lines, and the
  objects the player talks to when it speaks.
- `sounds`: the sounds (kind 2) and the music (kind 1) of each scene, with the name they have
  in the sound archive of the chapter.
- `videos`: the videos that each scene opens, and the frames it plays of them.
- `unused`: the texts that no function names. `unvoiced`: the lines said without a voice.

**The state of the game**

- `flags`: every variable of the scenes, with the functions that change it and read it.
- `puzzles`: what opens what, as a graph for Graphviz: an action changes a variable that
  another action reads.
- `items`: an enum of the items of each chapter, with the frames of their close-up and their
  icon, and where the player gets and loses them.
- `state`: the variables that the game saves, as a C++ structure.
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
does not see), `speakers` (the colours are matched to the speakers by their number) and the
purposes that `calls` gives to the functions without a player action.

### The check

`python tables.py check` compares what the scenes do with the files of the game:

- every animation that a scene loads must be an animation chunk, and every alpha layer a DDS;
- every frame that a scene shows must be one of the frames of its animation;
- every room, line, option, item, sound and video that a scene names must exist;
- every point where the player is sent or placed must be in a walking zone;
- the close-up of every item must be inside the video of the items of its chapter.

It prints how many it checked of each kind, then what does not match. Today that is 48 out of
5632, and what does not match is either a mistake of the tools or one of the original. A line
whose text does not exist is one of the original: the game shows nothing there. When the room
of such a line is a number from 1 to 6, the check also shows the text of the same group under
room 100, 200..., which is where the lines of that chapter are.

## files.py

| Command                               | What it gives                                              |
|---------------------------------------|------------------------------------------------------------|
| `rooms`                               | Every room of `RESOURCE.TAB`: its objects by name, and the function that each verb and each item runs |
| `rooms --cpp`                         | The rooms as `Room` lines for the engine                   |
| `texts [ROOM...]`                     | The texts, with their id, speaker and colour               |
| `voices`                              | The voice of every text: archive, offset and size          |
| `mouths`                              | The frames of the mouth for every spoken text              |
| `sounds`                              | The sounds of the `RESOURCE.S0x` archives, slot by slot    |
| `subtitles`                           | The lines of every video, with the frame where each starts |
| `animations [ARCHIVE...]`             | The animations of the rooms: frames and the part of the room they cover |
| `routes [ARCHIVE...]`                 | The walking routes of the rooms: where the zones touch, and the way from each zone to the others |
| `sprites`                             | The sprites of the player: banks and frames in each direction |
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
python lift.py scene A01              the draft of a scene, by archive name or by number
python lift.py scene all              one file for each scene in out/, plus before_scenes.cpp
python lift.py func 401000 401050     the draft of single functions, by address
python lift.py names                  the saved variables, with their original names
python lift.py rooms                  what every object of every room does, and its function
python lift.py api                    the engine and library functions that the game code calls
python lift.py stats                  how much is understood, and the self-check
```

- With `scene all`, `-o` names the folder of the drafts, in place of `out`. The folder also
  gets `saved_names.txt`, the output of `names`, and `before_scenes.cpp`, which holds the
  engine and the code that the scenes share.
- `api` and `stats` look at the code from the address 41A000 on, where the game code starts.
  `stats` takes another address to start from: `python lift.py stats 430000`.
- `api` lists, most used first, the functions of the libraries and the engine functions that
  have no name in `symbols.txt` yet.

### How to read a draft

```cpp
// look LAMP
// 00401000
void sub_401000() {
	if (!A01_lampSeen[0]) {
		engine.say(101, 2, 0); // "What a strange lamp."
	} else {
		engine.say(101, 2, 1); // "I have looked at it long enough."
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
- `B(...)`, `W(...)`, `D(...)` read a byte, a word or a double word at a computed address.

### symbols.txt

`symbols.txt` gives names to the addresses of the program. It is meant to grow by hand: add a
line when you understand what a function or a variable is, then run the tools again. Every
name you add shows up in all the drafts, the scene files and the tables.

```
407910 say            # (room, group, index): shows a line of text
52CCA0 engine         # the game object
52CCC2 functions[300*4]
4ED130 @ftol
```

- A line holds an address in hexadecimal, a name and, after a `#`, a note. Empty lines and lines
  that start with `#` are skipped.
- A function with a name is called by that name. A method is written after the name of its
  object: `engine.say(...)`.
- `name[count*size]` is an array of `count` elements of `size` bytes, and its elements are
  written `name[index]`. The array `functions` must keep its name: it is the table where the
  scenes put their functions.
- A name that starts with `@` is a function of the compiler that the tool handles itself:
  `@ftol` turns a float into an integer, `@cookie` and `@chkstk` check the stack and are left out
  of the drafts.
- A question mark in a note marks a guess.

### How much it gets right

On the game code (3570 functions, 232,000 instructions): 99.3% of the functions are fully
understood, and 8 functions still need a `goto`.

`stats` also checks every draft against the original: each of the 28,636 calls and of the 40,312
statements must be written exactly once.

What the check does not prove: that every condition has the right direction and that every
expression is right. Only a few functions were compared by hand with the disassembly. Compare a
draft with the game before trusting a detail.

### Known limits

- Structures passed by value to a function are shown as `stack`.
- A value that stays in a register from one block of code to another is shown with the name of
  the register (`eax`, `ecx`).
- Unsigned and signed comparisons are written in the same way.
- The scenes are found from the function where each one installs its own functions; a few scenes
  that do it differently end up in the file of the scene before them.

## The formats

- **Archives** (`RESOURCE.A01`, `RESOURCE.IFZ`...): the size of the table, the offsets, the
  sizes, then the chunks. A room archive starts with the background (JPEG), the areas, the maps
  and the routes.
- **Areas and maps** (chunks 1 and 2 of a room archive): the areas are runs of an area number
  and a length, two 16-bit numbers each, row after row. The maps are nine tables of 65536
  bytes that give, for an area, its walking zone (table 0; zone 0 is where the player cannot
  walk), its object (table 1) and, in the other tables, its depth and its light.
- **Walking routes** (chunk 3 of a room archive): two tables for 32 zones. The first gives, for
  a zone and the one next to it, up to 20 points where the player can cross from one to the
  other (x and y as 32-bit numbers; the list ends at x = 65535): the original takes the nearest.
  The second gives, for any two zones, up to 30 bytes: the zones to go through, in order.
- **Animations**: a count of frames, a table of 14 bytes for each frame (offset, left, right,
  top, bottom, number of spans), then the spans: x, y, mode, count and the pixels. Mode 6 is
  BGR, 7 is BGR with alpha, 8 is a shadow without pixels, 4 a shadow with one byte of alpha.
- **Sprites of the player** (`RESOURCE.SP1`..., one for each chapter): four banks of nine
  chunks. A bank is a table of 8 directions by 123 frames, with 44 bytes for each frame (offset,
  spans of the body, spans of the shadow, the rectangle of the body and the one of the shadow),
  and one chunk of spans for each direction.
- **Rooms** (`RESOURCE.TAB`): a count, the ids, the offsets, and for each room its size, the
  limits of the scrolling and of the player, two tables for the height of the player, the
  lights, the objects (27 bytes each: id, kind, cursor, variant, direction, the points where the
  player walks to and where the name goes, the facing), what each verb on an object runs, and
  what each item used on an object runs. The functions are numbers: a scene installs its own
  from 201 on.
- **Texts** (`RESOURCE.003`): a count, the sorted ids, and one record of 403 bytes for each text:
  401 bytes of text, the speaker and the colour. Every byte of a text is xored with the byte
  before it; the first one with the low byte of the record number. An id is
  room × 100000 + group × 1000 + index × 10 + variant. The variants 1, 2... are the next parts
  of a long line: the original shows them one after the other. Group 99 holds the names of the
  objects, where a variant is another name for the same object, and the rooms 100, 200... hold
  the lines and the names of the inventory items of their chapter.
- **Voices and sounds** (`Dataa/DATAA0.000`..., `RESOURCE.S00`...): a count and entries of 49
  bytes: offset, size, kind (1 for MP3, 0 for WAV) and a name of 20 UTF-16 characters. A voice
  is named after the id of its text (`10102000.mp3`). The voices of chapter N are in `DATAAN.000`
  and its sounds in `RESOURCE.S0N`.
- **Mouths** (`RESOURCE.004`): a table of (offset, size) pairs, one for each record of
  `RESOURCE.003`, then one byte for each step of the mouth while the line is said.
- **Subtitles** (`Datav/*.001`, next to the video of the same name): text. For each line a
  comment with the Spanish words, `B` and the frame where it starts, `F` and the room, the group
  and the index of the text.
- **Items** (`Datav/VA00.000`..., one video for each chapter): the close-up of an item is a run
  of frames of the video, 49 for most items; the frames are counted from 1.
- **Pictures of the help** (`RESOURCE.G01`): JPEG pictures of 500 × 325. The original shows
  the picture "first of the chapter + number", and the chapters start at 0, 25, 137, 50, 72 and
  151.
- **Interface** (`RESOURCE.IFZ`): chunks 0 to 4 are the cursors, 16 in a row, in cells of 52,
  64, 72, 84 and 96 pixels; a font is two chunks, 7 bytes for each character and then the
  pixels. `tables/interface.txt` lists what is known of the others.
