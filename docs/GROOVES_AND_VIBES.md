# Groove Kits and Vibe Search

## Groove Kits (new drum sounds)

Six new drum kits live in the **My Samples** browser under `groove-kits/`:

| Kit | Feel | Sounds |
| --- | --- | --- |
| `boom-bap` | Dusty, knocking 90s hip-hop | 2 kicks, 3 snares (incl. ghost), rim, hats, shaker |
| `lofi` | Soft, warm, muffled | 2 kicks, soft + brush snares, rim, hats, shaker, 8 s vinyl crackle loop |
| `trap-808` | Hard and modern | 808s in C, D#, F, G and a distorted A#, punch kick, snare, clap, hats |
| `house` | Four-on-the-floor | 909-style and deep kicks, clap, snare, hats, ride, shaker, tambourine |
| `funk` | Tight, dry, live-feel | 2 kicks, crisp + ghost snares, sidestick, 3 hats, 2 toms, cowbell, tambourine |
| `afro-latin` | Bouncy hand percussion | congas, bongos, clave, cowbell, shaker, log drum, kick, rim |

`groove-loops/` has one swung, ready-to-drop loop per kit (BPM in the file name).

### Groove beat templates

**File > New from template** now lists six starter beats: *Groove - Boom Bap* (90 BPM),
*Lo-fi Chill* (78), *Trap Bounce* (140), *House Groove* (124), *Funk Pocket* (102) and
*Afro Bounce* (106). Each opens with a two-bar pattern in the Pattern Editor (F6) that
already has accents and quiet ghost notes, so it grooves before you change anything.

### Where the sounds come from

Every sound is synthesised by `tools/groove-kits/make_groove_kits.py` and released as
**CC0** (public domain), so there are no licence worries for your releases. Re-run the
script (needs Python with numpy and scipy, plus ffmpeg) to regenerate or tweak them.

## Vibe search

Under the search box in every browser tab there is a row of coloured **vibe chips**:
Warm, Dark, Bright, Lo-fi, Punchy, Groovy, Dreamy, Hard, Soft, Retro, Chill, Weird.

* Click a chip to show presets and samples with that feel. Click two to combine them
  (for example *Warm* + *Dreamy* finds warm pads).
* You can also type vibes into the search box, mixed with names: `dark pad`, `lofi kick`,
  `punchy 808`. Role words like pad, bass, lead, keys, pluck, kick, snare, hat, loop and fx
  work too.
* Hover a file to see its vibes.
* The small ✦ button next to the search box hides or shows the chips.

### Tag your own sounds

Right-click any file and choose **Tag vibes...**, then type words like `warm, dusty`.
Your tags are saved to `my.vibes` in your Music OS user folder (normally
`Documents\lmms\my.vibes`) and work in search straight away.

The built-in tags live in `data/vibes/factory.vibes`, one rule per line
(`presets/TripleOscillator/WarmStack.xpf = warm, pad, soft`). A path ending in `/` tags a
whole folder and `*` is a wildcard.
