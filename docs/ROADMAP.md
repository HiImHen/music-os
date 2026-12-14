# Music OS on LMMS: roadmap

This fork of LMMS is Music OS: Henry's own studio for producing, mixing and mastering music on Windows, with
the workflow of a pattern-based DAW and an assistant that teaches rather than takes over.

This roadmap carries over the specs, decisions and feature ideas from the earlier custom Music OS DAW
(C++20, JUCE + Tracktion Engine) and maps each one onto LMMS. It covers the plans, not that project's engine code.

## Sources

| Source | What it contributed |
|---|---|
| `MusicOS/docs/FEATURE_LEDGER.md` (custom DAW, 151 rows + Chord Studio, last updated 3 Dec 2026) | Every requirement with its status (Verified / Partial / Planned / Parked) |
| `MusicOS/HANDOFF.md`, `docs/user-guide.md`, `docs/architecture.md`, `docs/adr/*` | What was built and how; design rules |
| `MusicOS/docs/superpowers/specs/2026-12-08-voice-to-midi-design.md` | Voice to MIDI design |
| `MusicOS/docs/ui-mockup-approved.md`, `docs/chord-studio-mockup.html` | Approved look and the Chord Studio layout |
| Notion: Music Studio OS Blueprint v1.2 (with the 7 Nov AI-first amendment, 26 Oct Expressive Instrument Engine, 8 Nov natural-input expansion) | The product vision the ledger was measured against |
| "Music OS DAW prototype" chat (repo `HiImHen/music-os-daw`) | Settled decisions, Create / Perform workspaces, built-in DSP list, and the Songwriting Coach plan. **That repository could not be read from here** (no access), so its `docs/NEXT_STEPS.md` is not reflected beyond what the chat screenshot shows. |

## Principles carried over

These were settled in the custom DAW and stay in force here.

1. **Analyze, Explain, Suggest, you choose.** Every assistant measures first, says what it measured in plain
   words ("this track is thin around 200 Hz, 3 dB under its mids"), proposes changes, and changes nothing until
   you press Apply. Apply is one undo step.
2. **Coach, don't auto-write.** The goal is for Henry to *become* a better producer and songwriter. Tools explain
   the theory and let you audition and accept; they do not compose the song for you.
3. **Local-first, no cost.** No cloud calls, no accounts, no language model required. Rules are deterministic
   and offline; words a tool does not understand are listed back, never guessed.
4. **No invented results.** Suggestions come from measured data. Limits are stated in the UI.
5. **Honest status.** Each feature is labelled Verified (an automated test proves it), Built/untested by hand,
   or Planned. "Heard by Henry" is its own label.
6. **Simple first.** Beginner-facing controls first (outcome words, macros), expert depth one click away.
7. **Look:** dark charcoal, one warm amber accent (`#f0a93b`), "simple, not minimal" (approved 11 Nov 2026).
   LMMS themes can carry this later; it is not a priority over function.

## What LMMS already gives you

Much of the custom DAW's first two months of work is already in LMMS. Use it rather than rebuild it.

| Custom DAW item (ledger ID) | In LMMS today | Notes |
|---|---|---|
| Real audio engine, import, play, offline render (CA1, CA2, CA5) | Yes | Song Editor, Sample tracks, File > Export |
| Mixer strips, sends, buses (MX1, MX2, ED12) | Yes | Mixer channels with sends; route tracks to channels |
| Per-track and master meters (CA4) | Yes | Peak meters in the Mixer |
| Metronome / count-in (CA14) | Metronome yes | Count-in: check by hand |
| Recording audio (CA13) | No | Audio recording is not implemented in this LMMS version (`Song::record()` is a TODO; Sample-track recording is disabled). MIDI recording in the Piano Roll works. Record vocals in another app and import, until roadmap item 5d |
| Loop playback (CA15) | Yes | Loop points in the timeline |
| Automation lanes (ED10) | Yes | Automation tracks and editor, any knob |
| Patterns with linked instances (ED13) | Yes | Pattern Editor (beat/bassline) clips |
| 16-step drum grid (MI9) | Yes | Pattern Editor |
| Piano roll, velocity, quantise (MI1-MI3, MI5 part) | Yes | Quantise yes; humanise and swing: check by hand |
| Scale highlight, chord names/stamping, ghost notes, arpeggio (MI10) | Mostly | "Mark current scale/chord", chord stamp, ghost notes, Arpeggio and Chord stacking per instrument |
| MIDI import / export (MI7) | Yes | MidiImport and MidiExport plugins |
| MIDI keyboard input (MI8) | Yes | Test with the Yamaha DGX-670 |
| 4-band EQ (MX15) | Yes | Native Equalizer plugin (more bands) |
| Compressor, reverb, delay (MX16) | Yes | Compressor, ReverbSC, Delay, Multitap Echo |
| Limiter, gate, de-esser, saturation, transient shaper, multiband (MX17, MX19) | Yes, via bundled Calf/LADSPA + LOMM | Calf Limiter, Gate, Deesser, Saturator, Transient Designer, Multiband Compressor; LOMM multiband |
| Sidechain (MX20) | Partial | Calf Sidechain Compressor/Gate; routing is clumsy |
| Spectrum analyser, stereo / phase view (MX18, MX8) | Yes | Spectrum Analyzer, Vectorscope |
| Vocoder (VO1, VO5) | Via plugins | VST/LV2 vocoder, or Calf if built; check the effect list |
| VST3 / plugins (PL1) | VST2 (VeSTige), LV2, LADSPA, Carla | VST3 through Carla where available; check on Windows |
| Built-in synths and drum kit (IN1) | Yes, many | TripleOscillator, ZynAddSubFX, Kicker, SF2 Player, AudioFileProcessor, SlicerT and more |
| Factory instrument library (IN4) | Partial | SF2 Player loads GeneralUser GS; SFZ (Salamander, Sonatina) needs an LV2 SFZ player such as sfizz |
| Save/reopen, autosave/recovery (PE1, PE3) | Yes | |
| WAV/FLAC/OGG/MP3 export, stems (MS7, MS8, MS9) | Yes | Export tracks = stems |
| Tooltips (UX11) | In progress | Separate branch adding hover tooltips |

## Roadmap, ordered by value for a learner

Ordered by how much each step helps Henry produce, mix and master well, weighed against effort in LMMS.
"Fit" says how each piece lands in LMMS: **Existing** (configure or document), **Plugin** (a new LMMS
plugin: Tool, Effect or Instrument, no core changes), or **Core** (changes to LMMS's own code).

### 1. Songwriting Coach (Chord Studio) — recommended first

Why first: it is the most-asked-for idea in both projects, it is the biggest learning payoff, it is the feature
LMMS is weakest at relative to what Henry wants, and the hard part is already written and tested. The custom
DAW's `MusicOS_Harmony` library is plain C++ (no JUCE, no Tracktion), passes 61 unit tests, and covers keys,
modes, chord building, voicings, roman numerals, chord function, substitutions, mood-to-progression and a melody
harmoniser. It can be ported almost as is.

| Slice | What you get | Fit | Reuse |
|---|---|---|---|
| 1a | **Chord-function labels in the piano roll.** Pick or detect the key; each chord under the playhead shows its name and roman numeral (I, vi, IV, V) and what it does (home, moving away, wants to resolve, colour) | Core (PianoRoll overlay) + Harmony lib | `Theory`, `Roman`, `Analysis`, `Melody` key detection |
| 1b | **"Try a substitution."** Right-click a chord: relative, borrowed, secondary dominant, tritone sub; audition through the track's instrument; Accept replaces the notes as one undo step | Core (PianoRoll menu) | `Analysis` substitutions, `Voicing` |
| 1c | **Chord Studio window.** Key palette coloured by function, progression blocks, tension curve, voice-leading, inversion/voicing/extension controls, Send to a new clip, Export MIDI | Plugin (Tool window) | Whole Harmony lib; layout from `chord-studio-mockup.html` |
| 1d | **Describe a mood** ("melancholic but warm") gives up to six progressions with a reason each | Plugin | `Suggest` |
| 1e | **Harmonise a melody**: select a clip, get Simple / Colourful / Slow / Busy harmonisations with how much of the melody each covers | Plugin | `Melody` |
| 1f | **Melody and structure feedback**: range, repetition, resolves to the tonic; "your chorus has the same chords and energy as the verse" | Plugin | New rules; from measured data only |
| 1g | **Lessons tied to your own project**: short explanation of the method and when to use it, then "now you try the next bar" | Plugin | New |

Acceptance for 1a: open a project with a C-Am-F-G clip, see I-vi-IV-V labels; change key, labels update; no
effect on audio or saving.

### 2. Mix assistant ("Mix this track" + "Check my mix")

Why second: mixing is where a learner most needs a second opinion, and LMMS has all the effects but no guidance.

| Piece | What you get | Fit | Reuse |
|---|---|---|---|
| 2a | **Check my mix**: render each track offline, measure peak/RMS, octave balance, crest factor, clipping; plain-language findings with evidence | Plugin (Tool) using LMMS's stem render | `Core/MixMetrics.h`, `Assist` rules |
| 2b | **Mix this track**: type or click words (warmer, less muddy, punchier, less harsh, up front...) and get EQ, fader, compressor and low-cut proposals, each with a "Why" line, Amount slider, level-matched A/B, Apply as one undo | Plugin + small Core hooks to add/set effects | `Assist` vocabulary, thresholds and limits (documented in the old user guide) |
| 2c | Confidence and limits shown with each suggestion; masking between tracks; width/phase advice | Plugin | Ledger MX5, MX6, MX8, MX10 |

### 3. Finish (mastering check)

| Piece | What you get | Fit | Reuse |
|---|---|---|---|
| 3a | **Loudness meter**: integrated / short-term LUFS, true peak, loudness range on the master | Plugin (Effect) | `Loudness` measurement code |
| 3b | **Master to target**: Streaming, Apple or Club targets; proposes limiter settings; Apply as one undo | Plugin (Tool) driving Calf Limiter or a native limiter | `MasterTools`, Finish rules |
| 3c | **Mono check** with numbers (level change in mono, correlation overall and below 150 Hz) | Plugin | Finish mono check |
| 3d | **Reference A/B** at matched loudness | Plugin | Planned in ledger (MS5) |

### 4. Learn-the-tools layer

| Piece | What you get | Fit |
|---|---|---|
| 4a | Hover tooltips everywhere | Core (in progress on its own branch) |
| 4b | Starter templates: "Beat", "Song with vocals", "Mix my stems" with routing and effects already set | Existing (template projects) |
| 4c | "What this effect does" panels for the bundled effects, written for a learner | Existing docs + Core links |
| 4d | Synth macros (Brightness, Warmth, Attack, Movement, Space, Character) on presets | Plugin or Core |

### 5. Vocals

| Piece | What you get | Fit | Reuse |
|---|---|---|---|
| 5a | Vocal chain template: gate, de-esser, compressor, EQ, saturation (all bundled) | Existing (preset chain) | |
| 5b | Pitch correction | Plugin (LV2 autotune or new native effect) | Ledger VO3 |
| 5c | **Hum to MIDI**: record a hum, convert to notes in a clip (offline first; live later) | Plugin | `MusicOS_Voice` (pitch tracker + note logic, 22 tests, std-only) |
| 5d | Audio recording into Sample tracks (missing in LMMS today) | Core, large | Ledger CA13 |
| 5e | Takes and comping, after 5d | Core, large | Ledger CA17 |

### 6. Performance and workspaces (later)

| Piece | Fit | Notes |
|---|---|---|
| Create / Arrange / Perform / Vocal Lab / Mix & Master workspaces | Core | LMMS's window layout can be saved per task first |
| Clip/scene launcher (Perform) | Core, large | LMMS has no session view |
| Smart instruments (GarageBand-style chord strips, scale-locked play) | Plugin (Instrument/MIDI) | Pairs with the Songwriting Coach |
| Expressive performance (articulations, expression lanes, MPE) | Core | After CC editing |

## Parked or dropped

| Item | Status | Reason |
|---|---|---|
| Webcam hand-tracked chords (VO8) | Parked | Henry's freeze |
| ASIO (CA11) | Check | LMMS on Windows supports its own drivers; ASIO depends on the build and SDK licence |
| Custom engine work (Tracktion adapters, atomic save, SQLite library) | Dropped | LMMS provides the engine |
| ARA, CLAP | Parked | Later, if ever |
| Phone companion | Parked | Desktop first |

## Open decisions for Henry

1. **Which Music OS is canonical.** This roadmap assumes the LMMS fork is now the main line and the custom DAW
   becomes a parts bin (Harmony, Voice, mix rules). The custom DAW's settled decision said "do not touch the LMMS fork";
   this roadmap reverses that direction, so the other chat should be told.
2. **Licence.** LMMS is GPL-2.0-or-later. Henry's own code from the custom DAW can be relicensed into it. JUCE and
   Tracktion code must not be copied in.
3. **Which LMMS plugins Henry actually has on Windows** (Calf set, LV2, Carla/VST3): check in the effect browser
   before relying on the table above.
