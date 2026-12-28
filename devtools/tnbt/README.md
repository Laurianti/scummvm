# Tools for The Next BIG Thing

Three scripts that take out of the game everything that can be taken out automatically, so that
writing the engine code starts from tables and drafts instead of a disassembly:

| Script      | Reads                         | Writes                                                       |
|-------------|-------------------------------|--------------------------------------------------------------|
| `lift.py`   | the program of the game       | a C++-like draft of every function, scene by scene           |
| `tables.py` | the drafts and the data files | tables and skeletons: what each scene loads, says and changes |
| `files.py`  | the data files                | rooms, texts, voices, sounds, subtitles, animations          |

They only work with The Next BIG Thing.

## What you need

- The game without copy protection (the GOG release). The program of the Steam release is encrypted.
- Windows and Python 3.
- `dumpbin.exe` and `undname.exe`, which come with the C++ tools of Visual Studio. Only `lift.py`
  uses them, and only the first time, to fill its `cache` folder.

Every script takes `--game FOLDER` (the default is `C:\GOG Games\The Next BIG Thing`) and
`-o FILE` to write to a file.

## The short way

```
python lift.py scene all          the drafts of the 46 scenes, in out/
python tables.py all -o tables    every table, in tables/
python files.py rooms --cpp       the rooms, as lines of C++
```

Each of them takes a few seconds.

The drafts, the tables and the `cache` folder contain the logic and the texts of the original
game: keep them on your disk, do not publish them. The `.gitignore` of this folder leaves
`cache`, `out` and `tables` out of git.

## lift.py

The game keeps the logic of its scenes inside the program, not in script files. The program was
built without optimizations, so its machine code is very regular: `lift.py` reads it and writes a
C++-like draft of every function, with `if`, `while`, `for` and `switch` in place of the jumps.

It reads `The Next Big Thing.exe`, `Resource\RESOURCE.003` (the texts) and `Resource\RESOURCE.TAB`
(the rooms). It looks for `dumpbin.exe` and `undname.exe` under `Program Files`.

### Commands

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

- `--game FOLDER` selects another copy of the game.
- `-o FILE` writes to a file what the command would show. With `scene all` it names the folder
  of the drafts, in place of `out`.
- `scene all` also writes `saved_names.txt`, the output of `names`, next to the drafts.
- `before_scenes.cpp` holds the engine and the code that the scenes share.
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

The object, the variable, the address and the lines of text in this example are invented.

- The first line tells what the player does to call the function: an action on an object, or an
  item of the inventory used with it. It comes from `RESOURCE.TAB`, where every object of a room
  has the number of a function for each action; the scene puts its functions in that table
  (`functions[202] = sub_401000`).
- `sub_401000` is the function at that address. `g_5A0000` would be the variable at that address.
- Names come from three places:
  - `symbols.txt`, written by hand: see below.
  - The code that saves a game, which gives 284 variables their original names: the scene and a
    name, as in the example, or `gameEngine.` and a name for the variables of the engine. An
    animation object takes the name of its saved frame.
  - The graphics and sound libraries of the game (`PS_GFXLib.dll`, `PS_SNDLib.dll`), whose
    function names are in the program: `SetFrame`, `DrawFrame`, `SND_Reproducir`...
- When the numbers of a call make the id of a text (room, group, index), the text is shown as a
  comment. Texts come from `RESOURCE.003`.
- `a1`, `a2` are the arguments, `local_8` a local variable, `r12` the result of a call that is
  used more than once.
- `asm(...)` marks an instruction that the tool does not understand; the header of the function
  says how many places are not understood.
- `B(...)`, `W(...)`, `D(...)` read a byte, a word or a double word at a computed address.

### symbols.txt

`symbols.txt` gives names to the addresses of the program. It is meant to grow by hand: add a
line when you understand what a function or a variable is, then run the tool again.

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

## tables.py

`python tables.py NAME` prints one table; `python tables.py all -o FOLDER` writes them all.
`--drafts FOLDER` tells where the drafts are (the default is `out`, next to the scripts).

| Table       | What it holds                                                                              |
|-------------|--------------------------------------------------------------------------------------------|
| `skeleton`  | One C++ file for each scene, in the layout of the Runaway 3 code: every function with a name and with the calls that could be translated. See below |
| `graphics`  | What each scene loads from the archive of its room: background, areas, maps, routes, alpha layers and animations, with the object that holds each animation and the condition, if any |
| `exits`     | Where each scene sends the player: the room and the way in                                 |
| `choices`   | The dialogue menus: every line the player can choose, the answer, and when it is offered   |
| `items`     | An enum of the inventory items of each chapter, and where the player gets and loses them   |
| `flags`     | Every variable of the scenes: the functions that change it and the ones that read it       |
| `state`     | The variables that the game saves, as a C++ structure                                      |
| `moves`     | Where the player walks and is placed, and how long the scenes wait                         |
| `frames`    | The frames that the scenes show of every animation, function by function                   |
| `gestures`  | The animations that take the place of the player                                           |
| `zones`     | When a scene changes a walking zone or an object of its room                               |
| `videos`    | The videos that each scene opens, and the frames it plays of them                          |
| `sounds`    | The sounds that each scene plays (kind 2) and its music (kind 1), with the name they have in the sound archive of the chapter |
| `statistics` | The counters of the game and the functions that change them                               |
| `interface` | The chunks of `RESOURCE.IFZ`: what they are and which function loads them                  |
| `tests`     | A sheet for the testers: every action of every room, with the lines it can say             |
| `lines`     | Every text that a function names, with the functions that say it                           |
| `unused`    | The texts that no function names: cut content, or lines said through a computed number     |
| `unvoiced`  | The lines that a function says but that have no voice                                      |
| `speakers`  | For every speaker number: how many texts, the colour of its lines, and the objects the player talks to when it speaks |
| `puzzles`   | What opens what, as a graph for Graphviz: an action changes a variable that another reads  |
| `calls`     | Every function of every scene: what it is for, who calls it and what it calls              |
| `engine`    | The functions of the original engine, object by object, with how often they are called     |
| `api`       | The functions of the original engine that the scenes call, as C++ declarations with the note of `symbols.txt`: what an engine needs for the scenes |
| `strings`   | The functions of the original engine that have no name yet, with the strings they use: hints for a name |
| `check`     | What the scenes do, compared with the files of the game. See below                         |

Three of them are guesses to check, not facts: `unused` (a line can be said in a way the table
does not see), `speakers` (the colours are matched to the speakers by their number) and the
purposes that `calls` gives to the functions without a player action.

A line of a table names the scene, the function and what the player does to run it:

```
A01      401000 look LAMP                             -> room 102 way in 1  if !A01_incid[3]
```

Conditions are written as in the drafts. `!A01_incid[3]` is a variable of scene A01 that is
still zero. (The names in this example are invented.)

### The skeleton

`python tables.py skeleton -o FOLDER` writes one file for each scene, in the layout of the
Runaway 3 code (`all` puts them in `tables/scenes`). A file holds:

- the `Room` line of each room of the scene;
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

The functions are drafts to rewrite with the calls of the engine, not code to compile. (This
example is invented too.)

**The names.** A function gets its name from what it is for, with the number of its room:

| The function                                  | Its name                          |
|-----------------------------------------------|-----------------------------------|
| runs an action of the player                  | `lookLamp101`, `talkToGuard101`, `goToHall101`, `useKeyWithDoor101` |
| is installed by the scene to draw the room    | `drawRoom101`                     |
| ... to move its animations on                 | `animateRoom101`                  |
| ... to show its objects in their state        | `showObjectsOfRoom101`            |
| opens the archive and loads the room          | `loadRoom101`, called by `enterRoom101` |
| installs the functions of the scene           | `installRoom101`                  |
| only sets the frame of one animation          | `setLampAnimFrame101`             |
| only waits for a variable                     | `waitForUcLampState101`           |
| starts the line of another character          | `otherLine101`                    |
| anything else                                 | `room101_401A30`: its address     |

A scene that shares its first room with another one takes the number of its next room.

**The calls.** The calls that always have the same shape in the original are written as calls
of the engine. Everything else is left as `lift.py` wrote it.

| In the drafts                                                      | In the skeleton               |
|--------------------------------------------------------------------|-------------------------------|
| `engine.say(101, 2, 0);` then `(*waitPlayerLine)(1, 1, 1, 1);`     | `say(2, 0);`                  |
| `engine.say(101, 2, 0);` as the last thing the function does       | `say(2, 0);`                  |
| `engine.say(101, 2, 0);` anywhere else                             | `startLine(2, 0);`            |
| `sub_401A80(101, 3, 0);` then `(*waitLine)(1, 1, 1, 1, &sub_401AC0);`, where the first only starts the line of another character | `say(3, 0);` |
| `(*sceneAnimate)();` `(*sceneDraw)(0, 1);` `engine.updateScreen();` | `nextFrame();`               |
| `engine.goToRoom(1021, 0);`                                        | `goToRoom(kRoom102, 1);`      |
| `engine.walkTo(camAct[3], camAct[5], 630, 890, 3, 0, 1);`          | `walkTo(630, 890, 3);`        |
| `(*wait)(160, 0);`                                                 | `wait(160);`                  |
| `chapter.addItem(5);`                                              | `addItem(kPigment);`          |
| `randomNumber() % 100`                                             | `_random.getRandomNumber(99)` |
| `A01_incid[6]`                                                     | `_state.A01_incid[6]`         |
| `engine.updateScreen()`, `(*sceneDraw)(0, 1)`                      | `updateScreen()`, `sceneDraw(0, 1)` |
| `sub_401000()`, a function of the scene                            | `lookLamp101()`               |

- `say` waits for the line; `startLine` does not. The speaker of a line is in its text, so the
  same `say` stands for the player and for the others; the function that the original passes
  to draw the mouth of the other character is dropped.
- A line of another room keeps the room: `say(0, 1, 0);`.
- The number of `goToRoom` is room × 10 + the way in. A second argument that is not 0 is kept.
- `walkTo` is only translated in this shape, which is 224 of the 231 calls of the game.
- The names of the items are the ones of the table `items`, and the saved variables are the
  fields of the table `state`.

In the Runaway 3 code the closest calls are `say(row, variant)`, `enter(room, position, facing)`
for `goToRoom`, `walkTo(x, y, facing)`, `take(item, speech)` and `removeItem(item)`,
`playMovie("DATAVB06.000")` for the videos, `choose(options)` for the menus of the table
`choices`, and `animate(chunk, first, last, ...)` for the frames of the tables `graphics` and
`frames`.

### The check

`python tables.py check` compares what the scenes do with the files of the game: every
animation that a scene loads must be an animation chunk, every alpha layer a DDS chunk, and
every room, line, item and sound that a scene names must exist. It prints how many it checked
of each kind, then what does not match.

What does not match is either a mistake of the tools or one of the original. A line whose text
does not exist is one of the original: the game shows nothing there. When the room of the line
is a number from 1 to 6, the check also shows the text of the same group under room 100,
200..., which is where the lines of that chapter are.

## files.py

| Command                 | What it prints                                                               |
|-------------------------|------------------------------------------------------------------------------|
| `rooms`                 | Every room of `RESOURCE.TAB`: its objects by name, and the function that each verb and each item runs |
| `rooms --cpp`           | The rooms as `Room` lines for the engine                                     |
| `texts [ROOM...]`       | The texts, with their id, speaker and colour                                 |
| `voices`                | The voice of every text: archive, offset and size                            |
| `mouths`                | The frames of the mouth for every spoken text                                |
| `sounds`                | The sounds of the `RESOURCE.S0x` archives, slot by slot                      |
| `subtitles`             | The lines of every video, with the frame where each one starts               |
| `animations [ARCHIVE...]` | The animations of the room archives: frames and the part of the room they cover |
| `frame ARCHIVE CHUNK FRAME` | Writes one frame of an animation of a room as a PNG picture                |
| `routes [ARCHIVE...]`   | The walking routes of the room archives: where the zones touch, and the way from each zone to the others |
| `sprites`               | The sprites of the player in the `RESOURCE.SPn` archives: banks and frames in each direction |
| `sprite ARCHIVE BANK DIRECTION FRAME` | Writes one frame of the player as a PNG picture, with its shadow  |
| `picture ROOM`          | Writes a see-through PNG of a room: every object in its colour, the walking zones in white. Put it over the background (`extract RESOURCE.A01 0`) |
| `chunks ARCHIVE`        | The chunks of an archive, with their kind                                    |
| `extract ARCHIVE CHUNK` | Writes one chunk to a file                                                   |

### The formats

- **Archives** (`RESOURCE.A01`, `RESOURCE.IFZ`...): the size of the table, the offsets, the
  sizes, then the chunks. A room archive starts with the background (JPEG), the areas, the maps
  and the routes.
- **Texts** (`RESOURCE.003`): a count, the sorted ids, and one record of 403 bytes for each text:
  401 bytes of text, the speaker and the colour. Every byte of a text is xored with the byte
  before it; the first one with the low byte of the record number. An id is
  room × 100000 + group × 1000 + index × 10 + variant. The variants 1, 2... are the next parts
  of a long line: the original shows them one after the other. Group 99 holds the names of the
  objects, where a variant is another name for the same object, and the rooms 100, 200... hold
  the lines and the names of the inventory items of their chapter.
- **Rooms** (`RESOURCE.TAB`): a count, the ids, the offsets, and for each room its size, the
  limits of the scrolling and of the player, two tables for the height of the player, the
  lights, the objects (27 bytes each: id, kind, cursor, variant, direction, the points where the
  player walks to and where the name goes, the facing), what each verb on an object runs, and
  what each item used on an object runs. The functions are numbers: a scene installs its own
  from 201 on.
- **Voices and sounds** (`Dataa/DATAA0.000`..., `RESOURCE.S00`...): a count and entries of 49
  bytes: offset, size, kind (1 for MP3, 0 for WAV) and a name of 20 UTF-16 characters. A voice
  is named after the id of its text (`10102000.mp3`). The voices of chapter N are in `DATAAN.000`
  and its sounds in `RESOURCE.S0N`.
- **Mouths** (`RESOURCE.004`): a table of (offset, size) pairs, one for each record of
  `RESOURCE.003`, then one byte for each step of the mouth while the line is said.
- **Subtitles** (`Datav/*.001`, next to the video of the same name): text. For each line a
  comment with the Spanish words, `B` and the frame where it starts, `F` and the room, the group
  and the index of the text.
- **Walking routes** (chunk 3 of a room archive): two tables for 32 zones. The first gives, for
  a zone and the one next to it, up to 20 points where the player can cross from one to the
  other (x and y as 32-bit numbers; the list ends at x = 65535): the original takes the nearest.
  The second gives, for any two zones, up to 30 bytes: the zones to go through, in order. Zone
  0 is where the player cannot walk.
- **Pictures of the help** (`RESOURCE.G01`): JPEG pictures of 500 × 325. The original shows
  the picture "first of the chapter + number", and the chapters start at 0, 25, 137, 50, 72 and
  151.
- **Sprites of the player** (`RESOURCE.SP1`..., one for each chapter): four banks of nine
  chunks. A bank is a table of 8 directions by 123 frames, with 44 bytes for each frame (offset,
  spans of the body, spans of the shadow and two rectangles), and one chunk of spans for each
  direction.
- **Animations**: a count of frames, a table of 14 bytes for each frame (offset, left, right,
  top, bottom, number of spans), then the spans: x, y, mode, count and the pixels. Mode 6 is
  BGR, 7 is BGR with alpha, 8 is a shadow without pixels, 4 a shadow with one byte of alpha.
