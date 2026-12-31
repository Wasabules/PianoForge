<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->
# Moods for the 3D piano

A mood is what the 3D piano's notes are made of, what a strike throws up, how its waves go, the place behind the piano and the light on
the keys. Eighteen come with it. This folder is the gallery: moods that people made, which come with PianoForge too. This page says how
to make one, in three ways that go further and further, and how to share it.

![The four that are there: a rainy window, a forest of spirits, first snow, rain on the city](../docs/images/stage-gallery.jpg)

1. [In PianoForge, with the mouse](#1-in-pianoforge)
2. [With a picture of yours, or by writing its file](#2-its-file)
3. [With a place you program](#3-a-place-you-program)
4. [Sharing it](#4-sharing-it)

## 1. In PianoForge

Open the 3D piano (Ctrl+B), choose the mood nearest to what you have in mind, and press *Customise*. All it can be tuned by is there, and
the picture changes as you move a dial:

- **What flies**: petals instead of sparks, more of them, larger, further, slower, in a colour of their own;
- **What drifts in the air**: snow, bubbles, lanterns, or nothing;
- **Waves of the strikes**: their force, their thickness, how fast and how long they go, what leaps up where two of them meet;
- **The place behind**: that of another mood, none, a picture or a video of yours; darker, without colour, turned to other colours, still, out of
  focus so that the notes stand out;
- **Lights and colours**: the notes, the bloom, the polish of the keys, a colour for each hand, and up to three lamps.

What you change is kept, for that mood alone. A double click on a dial puts it back, *Original* all of them. *Save as...* makes a mood of
your own of it: it comes in the list, in the tour of the piano gestures and in *When loud*.

For a picture behind the piano: *Place > A picture of yours...* (JPEG or PNG). A copy goes with the mood, 2560 points wide at most,
written again so that nothing a telephone hides in its photographs, such as where they were taken, goes with it.

For a video: *Place > A video of yours...* (MP4, MOV, MKV, WebM...). It needs FFmpeg, a free program that PianoForge does not bring: *Player >
Make a video...* says whether it is there and how to have it. A short one, a wood fire or the rain, goes round and round by itself. One that
lasts as long as a song, from one to fifteen minutes, is taken for a clip: it is in step with the piece in the player, waits when it waits and
goes back when it goes back. *With the piece* chooses between the two, *Begins at* says which second of the clip the piece starts on, and
*Its speed* helps when the MIDI file is a little faster or slower than the clip; a file of another tempo altogether will not stay with it. It
comes at a third of its light, or the notes would be lost in front of it: *Brightness* is there for that. The video
stays where it is on your computer: the mood only says where, and it is not sent with the mood.

## 2. Its file

A mood is a folder: `mood.txt`, and `picture.jpg` (or `.png`) and `place.glsl` if it brings them. `video = /where/it/is.mp4` names a video of
your computer, for `place = video`. Yours are beside PianoForge's settings, in
`Moods` (*More... > Its folder*). A `.pfmood` file is that folder in a zip. `mood.txt` can be written by hand, with any text editor: each time it
is saved, the 3D piano shows it.

```
# what follows a # is for who reads
name = Rain on the city
author = Your name
licence = CC0-1.0
about = The neon city on a wet night
base = neon
shape = drop
air = 300
place-blur = 28
lamp = 62/42,0,205,40,-70,38,20,45,0
```

`base` is the mood it is made from: `glass`, `water`, `fire`, `nature`, `cosmos`, `storm`, `ice`, `gold`, `neon`, `blossom`, `summer`,
`festival`, `comet`, `tide`, `magic`, `aura`, `concert` or `tiles`. What the notes and the keys look like is always that one's. All the rest is
optional: what is not there stays as it is in that mood. Most numbers are hundredths of what it does: 200 is twice as much.

The shapes: `spark`, `drop`, `bubble`, `petal`, `leaf`, `star`, `glow`, `snowflake`, `splinter`, `heart`, `seed`, `paper`, `lantern`, `bird`,
`fish`, `jellyfish`, or `own`, the mood's.

`lamp` is easier made in PianoForge (*Lamps of this mood...*). It is how dark the shadows are (0 to 100), then for each lamp, after a `/`:
power (0 to 100), warmth (-100 a blue sky, 100 a candle), hue (degrees), how much of that colour (0 to 100), side (-100 to 100), height
(8 to 88 degrees), nearness, softness and flicker (0 to 100).

#### What flies

| Key | Goes | As made | What it does |
|---|---|---|---|
| `flies` | a mood | `own` | Whose movements they have: the embers of the fire, which rise and waver, the petals of the blossom, which fall turning, the stars of the comet, which hang there. |
| `shape` | a shape | `own` | What a strike throws up and the notes leave behind: sparks, petals, bubbles, stars... |
| `thrown` | 0 to 400 | 100 | How much of it each strike throws up. |
| `trail` | 0 to 400 | 100 | How much of it the notes leave behind on their way. |
| `size` | 25 to 400 | 100 | How large each is. |
| `reach` | 20 to 300 | 100 | How hard it is thrown: close to the key, or all over the picture. |
| `life` | 30 to 250 | 100 | How long it stays in the air: more, and it goes slowly. |
| `tint` | 0 to 100 | 0 | How much of a colour of its own it has, instead of the mood's and the notes'. |
| `tint-hue` | 0 to 360 | 45 | That colour. |
| `tint-pale` | 0 to 100 | 20 | From that colour at its deepest to white. |

#### What drifts in the air

| Key | Goes | As made | What it does |
|---|---|---|---|
| `air-shape` | a shape | `own` | What drifts through the picture by itself: snow, petals, bubbles, fireflies... |
| `air` | 0 to 400 | 100 | How much of it there is. At 0, none. |
| `air-size` | 25 to 400 | 100 | How large each is. |
| `air-pace` | 0 to 300 | 100 | How fast it goes. |

#### Waves of the strikes

| Key | Goes | As made | What it does |
|---|---|---|---|
| `wave-force` | 0 to 300 | 100 | How strong they are, and how much they bend what they go through. At 0, none. |
| `wave-wide` | 30 to 300 | 100 | How thick a front is. |
| `wave-speed` | 25 to 250 | 100 | How fast, and so how far they go. |
| `wave-life` | 30 to 250 | 100 | How long they last. |
| `wave-meet` | 0 to 400 | 100 | How much leaps up where two of them run into each other. |

#### The place behind

| Key | Goes | As made | What it does |
|---|---|---|---|
| `place` | a mood, `none`, `picture`, `video`, `shader` | `own` | What is seen behind the piano: the mood's own place, that of another one, a plain panel, a picture or a video of yours, or a place that you programmed. |
| `place-light` | 0 to 200 | 100 | How bright it is. |
| `place-colour` | 0 to 200 | 100 | How much colour it has: at 0 it is black and white. |
| `place-hue` | -180 to 180 | 0 | Turns all its colours: a red sea, a green sky. |
| `place-pace` | 0 to 300 | 100 | How fast all moves in it. At 0 it stands still. |
| `place-blur` | 0 to 100 | 0 | Out of focus, as behind somebody in a portrait: the notes stand out. |
| `eye` | 0 to 300 | 3 | In a place you programmed: how high one stands, in metres. |
| `horizon` | 0 to 100 | 30 | In a place you programmed: at what height of the picture its horizon is. |
| `seen` | 20 to 200 | 80 | In a place you programmed: how much of it is seen, from a long lens to a wide one. |
| `wander` | 0 to 300 | 100 | In a picture, a video or a place of yours: how much the camera wanders by itself. |
| `video-follows` | `yes`, `no` | `no` | Of a video of yours. No: it plays by itself, and begins again at its end. Yes: it follows the piece, waits when it waits, goes back when it goes back. |
| `video-start` | -600 to 3600 | 0 | Of a video of yours: which second of it the piece begins at. Under 0, the piece begins first. |
| `video-speed` | 25 to 400 | 100 | Of a video of yours: how fast it goes, to keep in step with a piece that is a little faster or slower. |

#### Lights and colours

| Key | Goes | As made | What it does |
|---|---|---|---|
| `light` | 0 to 250 | 100 | How bright the notes are in this mood. |
| `bloom` | 0 to 250 | 100 | How much the lights spill over what is around them. |
| `mirror` | 0 to 200 | 100 | How much the keys and the panel reflect. |
| `colours` | `yes`, `no` | `no` | No: the notes have the colours of the stream look, the same in every mood. Yes: a colour for each hand, in this one. |
| `left` | 0 to 360 | 217 | The left hand's colour. |
| `right` | 0 to 360 | 25 | The right hand's colour. |
| `saturation` | 0 to 100 | 90 | How deep these two are. |

## 3. A place you program

`place.glsl` is a program for the graphics card, in GLSL: a function that says what colour is seen at each point of the window behind the
piano. Choose *Place > Programmed (GLSL)...* in PianoForge: it writes a small one to begin with and shows you the file. Each time you save it,
it is shown; when something is wrong with it, the line under the picture says what and where, and the last one that was right stays.

```glsl
vec3 place()
{
	vec3 c = mix(vec3(0.10, 0.05, 0.20), vec3(0.01, 0.02, 0.06), q.y);  // a sky, from the foot of the window to its top
	for (int i = 0; i < kStrikes; i++) {                                // and a light for each of the last notes
		Strike s = strike(i);
		vec2 at = q - vec2(s.x, 0.15 * s.age);
		c += s.colour * s.force * exp(-1.2 * s.age) * 0.004 / (dot(at, at) + 0.004);
	}
	return c;
}
```

What it gives is light: 1 is a white, more than 1 glows, and 0 is black. [rainy-window/place.glsl](rainy-window/place.glsl) is a whole one, with
remarks: the lamps of a city out of focus, one for each note played, and the drops that run down the glass.

What it has at hand:

| | |
|---|---|
| `q` | Where the point is. `q.x` is 0 in the middle, `q.y` goes from 0 at the foot to 1 at the top |
| `wide()` | How wide the window is, its height being 1: `q.x` goes from `-0.5 * wide()` to `0.5 * wide()` |
| `time()` | Seconds, at the pace the mood gives it (`place-pace`). It goes from 0 to 3600, then again |
| `played()` | How much is being played: 0 nothing, 1 as hard as can be |
| `strike(i)` | The last eight notes, the newest first (`i` from 0 to `kStrikes - 1`): `.x` where, as `q.x`; `.age`, seconds; `.force`, about 1 for a hard one, 0 when there is none; `.colour`; `.lot`, drawn by lot from 0 to 1, the same as long as it lasts |
| `pictureAt(p)` | The picture the mood brings, covering the window, at a point as `q` |
| `noise(p)` | A cloud: four numbers from 0 to 1 at a point of space (`vec3`), each softer or finer; it repeats every 1 |
| `hash(p)`, `hash2(p)` | One number, or two, drawn by lot for a `vec2` |
| `from`, `way` | For a place in three dimensions: where the eye is (metres: x to the right, y up, z away) and the way that goes from it through this point. `eye`, `horizon` and `seen` in `mood.txt` say where it stands |
| `thin` | How wide a point of the picture is, a metre away |
| `turn(a)`, `boxWay`, `ballWay`, `pastPost`, `crestsAt`, `heapMet`... | What the stage's own places are made with: [place_common.glsl](../stage/shaders/place_common.glsl) |

A place whose far away is long to draw can give it apart: `vec4 beyond(vec3 d)`, under `#ifdef FAR`, is drawn a strip at a time and read with
`beyondAt(way)`. The places of the stage ([stage/shaders](../stage/shaders), `place_*.frag.glsl`) all do so, and are there to be read.

**It must stay light.** The picture is drawn sixty times a second, beside the notes, and often beside OBS. The status line says what a whole
picture takes. PianoForge times the place itself: over 12 milliseconds it draws it at half its size, then at a third, and puts it away if that
is still too much. One that stops the graphics card twice is not tried again before it is changed. A loop of a few dozen steps is fine; one
of thousands is not.

**To try it without PianoForge**, from a build of the repository:

```
pianoforge-stage --midi piece.mid --mood path/to/folder --from 20 --seconds 5 --bench          # what it takes
pianoforge-stage --midi piece.mid --mood path/to/folder --from 20 --seconds 5 --size 1280x720 --raw - \
  | ffmpeg -f rawvideo -pix_fmt bgra -s 1280x720 -r 60 -i - place.mp4                          # a film of it
pianoforge-stage --midi piece.mid --moods path/to/folders                                      # each drawn once, what is wrong said
```

(The program reads a picture only as `picture.ppm`, a binary PPM, which PianoForge makes of yours by itself.)

## 4. Sharing it

**With somebody**: *More... > Send this one* writes a `.pfmood` file. They drop it on the 3D piano's window, or open it with *More... > Open a
mood*. When it brings a place somebody programmed, PianoForge says so, and offers to take the mood without it.

**With everybody**: the moods of this folder come with each version of PianoForge.

- *Without Git*: [open an issue](https://github.com/Wasabules/PianoForge/issues/new?template=mood.yml) and attach the file (GitHub takes `.zip`: change the
  end of its name).
- *With a pull request*: add its folder here, its name in small letters with hyphens.

What is asked of it:

- `name`, `author` (a pseudonym will do), `about`, and a `licence` that lets it be passed on: `CC0-1.0`, `CC-BY-4.0` or `CC-BY-SA-4.0`;
- it is yours, or its author allows it: no picture found on the web, from a film or a game, and nobody recognisable who did not agree;
- nothing sexual, hateful or violent; no strong flashes, which are dangerous to some people;
- a picture under 1 MB, and a place that stays under 3 ms at 1080p on an ordinary card.

A place is a program that will run on everybody's graphics card: each is read before it is taken. The tests check the rest (that every line
is understood, that it says its licence, that it draws).

To see one before you make yours:

| | |
|---|---|
| [Rainy window](rainy-window) | A place programmed: a city behind a wet window, lit by the notes |
| [Rain on the city](rain-on-the-city) | Of the neon: another shape, more rain, turned colours, out of focus, two lamps |
| [Forest of spirits](forest-of-spirits) | Of nature: what flies goes as in another mood, lanterns drift |
| [First snow](first-snow) | Of the tide: nearly without colour, its own two hands |
