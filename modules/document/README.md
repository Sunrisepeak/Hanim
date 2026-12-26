# hanim.document

An animation as a document: `<name>.animation.xdef.json` names its objects and its program; this package reads it, makes it in an engine and records any moment of it.

```cpp
import hanim.document;

auto document = hanim::document::read(text, {});              // or every problem, each at its JSON pointer
auto player   = hanim::document::Player::open(std::move(*document));
player->record(seconds(0.5), list);                          // the stage at 0.5 s, a display list
```

| It offers | What |
|---|---|
| Reading | Whole or refused whole, every problem at once, a syntax error at its line and column; `vary` reads with one value changed |
| One reading, two hosts | The studio and a page's player read documents through this package |
| Extensions | Formulas, graphs, combined outlines, relations, a 3D world and its characters are a host's; one that lacks them refuses at that place |
| Playback | `Player` records any moment in any order, a node an object, so a pixel says who drew it; `Cast` and `Recorder` drive an engine themselves |

The format, its parts and its limits: [docs/documents.md](../../docs/documents.md). The version is 1; an object's shapes are the plane's.

## Agent surface

A part of hanim ([the core](../../README.md)): its operations are the subject `document` of the command ([apps/hanim](../../apps/hanim)), which reads through this package.

`mcpp test -p sunrisepeak.hanim.document`
