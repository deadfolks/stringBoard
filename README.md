# stringBoard

A cork board for your desktop. Pin notes and photos, tie them together with
red string, slap tape on them, and stand back like you've cracked the case.

![stringBoard: the cat case](docs/screenshot.jpg)

![a closer look: photos, tape and marker](docs/closeup.jpg)

Each board is a plain JSON file, and every save also writes a Markdown copy
beside it, so a board is easy to read anywhere and easy to edit by hand or
from a script. Change the JSON while the board is open and it reloads
(once the edit panel is closed). Keys the app doesn't know about are kept
when it saves, so you can add your own.

## Using it

| do this | to |
|---|---|
| double-click the cork (or press N) | pin a note |
| drag pictures in from Explorer (or right-click > add photo, or P) | pin them as photos |
| right-click a card > tape a label on (or right-click the cork, or T) | stick on a strip of tape and write on it |
| right-click a card > draw on it | circle things in marker (right-click while drawing for colours; Esc when done) |
| double-click a note (or pick it and press Enter) | edit it |
| drag a note's pin onto another note | tie a string |
| click a string | pick it (double-click to label it) |
| right-click a string | the tight / loose slider, colours, cut |
| right-click anything | colours, links, pictures, delete |
| Shift+drag on the cork (or Shift+click cards) | pick several, then drag one to move them all |
| drag the cork / mouse wheel | move / zoom |
| F | fit everything on screen |
| Delete or Backspace | unpin the picked notes or cut the string |
| Esc | close the edit panel and let go of what's picked |
| top bar: strings / sound | strings over the cards or tucked behind them; sounds on or off |
| **?** in the top bar (or F1) | this list, in the app |
| Ctrl+Z | undo |

Notes can carry links, one per line: web addresses open in the browser,
anything else is treated as a file or folder (relative paths start from the
board's folder). Links to programs or scripts are shown in Explorer rather
than run, since a board might come from someone else.

Any card can carry a picture. Dropped or picked pictures are copied into
`photos/<board name>/` beside the board file (a picture already inside the
board's folder is used where it is), so a board and its photos move together.
A card with a picture shows it like a pinned photograph, with the title and
text underneath as the caption; right-click it for small, medium or large,
or **no border** to pin just the picture (the caption is kept, only hidden).
Several pictures dropped at once land as a loose, overlapping pile, each a
little crooked. Files that aren't pictures become a note linking to them.

Tape is torn off the roll and stuck on crooked, written on in marker. Tape
that overlaps a card is stuck to it and moves with it; drag it off onto the
cork and it's loose. Unpinning a card takes its tape with it.

Things make small sounds, all real recordings (in `sounds/`, built into the
exe): a thud as a pin goes into the cork, a slide while a card is dragged
and a settle when it's put down, yarn pulled off a pin, a boing when it ties
(higher the tighter the string, and plucked as you pull it tight or let it
out), a snip, tape tearing and peeling, a marker squeak. Each has a few takes,
played a little higher or lower each time so nothing repeats exactly. The
audio engine sleeps whenever nothing is playing. **sound: on** in the top bar
(or right-click the cork > **sounds**) turns them off.

Any card can be drawn on with a marker: red, yellow (a highlighter),
green, blue, black or white, all a little see-through so the picture shows
under the ink. Each line is one undo; "wipe the drawing" clears the card.

## Where boards live

The first of these that applies:

1. `stringBoard.exe --boards "D:\somewhere\boards"`
2. a `boards` folder next to `stringBoard.exe`
3. `Documents\stringBoard`

There are two example boards in [examples/](examples/): **the cat case**
(the screenshots above, starring three real cats: Shamus O'Thaden, Clyde
"Biscuits" Thomas and Lunnette "80 toes" Jameson) and **the last biscuit**.

Boards can live anywhere else too: pick **open board...** at the bottom of the
board list, drop a board file onto the window, or open one from the command
line (`stringBoard.exe path\to\board.json`, which is also what Explorer's
**Open with** runs once you point it at `stringBoard.exe`). Boards opened from
other folders stay in the board list under a line, with their folder's name.
If stringBoard is already open, a second launch hands the board to the open
window. A JSON file that isn't a board opens read-only and is never written to.

## The file format

```json
{
  "board": "the last biscuit",
  "notes": [
    { "id": "dave", "title": "Dave", "text": "Crumbs in his beard.",
      "links": [], "colour": "red", "x": 80, "y": 430 },
    { "id": "crumbs", "title": "Exhibit A", "text": "",
      "links": [], "colour": "paper", "photo": "photos/crumbs.jpg", "x": 340, "y": 430 }
  ],
  "tapes": [
    { "id": "tape-dave", "text": "prime suspect", "colour": "red", "on": "dave", "x": 100, "y": 407 }
  ],
  "strings": [
    { "from": "biscuit", "to": "dave", "label": "motive?", "colour": "red" }
  ]
}
```

- **notes**: `id` must be unique (strings use it). Card colours are `paper`,
  `yellow`, `red`, `lavender` and `green`. Leave out `x`/`y` and the note gets
  dealt onto a grid. `photo` is optional: a picture file, relative to the
  board's folder (or a full path), and `photoSize` (`small`, `medium` or
  `large`) is how big it shows, small if left out; `"border": false` shows
  just the picture, no frame or caption. `tilt` (degrees) is how
  crooked it hangs; left out, each card gets a small tilt of its own. `ink` is what's been drawn
  on it: a list of `{ "colour": "red", "points": "x,y x,y ..." }`, the points
  as fractions of the picture (or of the card, without one).
- **tapes**: `text` is what's written on it. Colours are `masking` (the
  default), `white`, `yellow`, `red`, `lavender` and `green`. `on` is the id of
  the note it's stuck to (optional).
- **strings**: `from` and `to` are note ids. `slack` is optional: `0` pulls
  it straight, `1` is the usual droop (the default), up to `2.5` hangs loose. `label` and `colour` are optional.
  String colours are `red` (the default), `yellow`, `lavender`, `green`,
  `black` and `white`.

If the file has a mistake in it (or isn't a board at all), the app says so in
the top bar and leaves the file alone. Changes made in the app meanwhile aren't
saved. If something else edits the file while you're editing the same board,
their version is kept beside it as `name.json.bak`.

## Building

Windows 10 (1703) or later, Visual Studio 2022 (C++ desktop workload) and CMake.

```
cmake -S . -B build
cmake --build build --config Release
```

The exe lands in `build\Release\stringBoard.exe`. It uses only what ships with
Windows (Direct2D, DirectWrite, WIC), so there's nothing else to install.

To render a board to a PNG without opening a window:

```
stringBoard.exe --boards examples --board the-cat-case --shot board.png [--zoom 1.5] [--focus the-window,the-disguise]
```

## Fonts

[Varela Round](https://fonts.google.com/specimen/Varela+Round) and
[Fredoka](https://fonts.google.com/specimen/Fredoka), both under the SIL Open
Font License, and [Permanent Marker](https://fonts.google.com/specimen/Permanent+Marker)
under the Apache License 2.0 (see `fonts/`).

## Licence

MIT (see `LICENSE`).

---

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/deadfolks-logo-light.png">
    <img src="docs/deadfolks-logo-dark.png" alt="Dead Folks" width="180">
  </picture>
</p>
