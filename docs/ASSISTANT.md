# Music OS Assistant

Type what you want done to your project in plain words, and the assistant does it.

Open it from the **Assistant** menu or press **Ctrl+K** (press it again to hide it).

## What it can do

| Say something like | What happens |
| --- | --- |
| `add a track called Vocals` | New instrument track named Vocals |
| `add a bass track with lb302` | New track named Bass using the LB302 synth |
| `add a vocal track` / `add an audio track` | New sample (audio) track |
| `put reverb on the vocals` | Gives the track its own mixer channel (if it has none) and adds ReverbSC to it |
| `add a compressor to the drums` | Adds Compressor to the Drums mixer channel |
| `add a limiter to the master` | Adds an effect to the master channel |
| `remove the reverb from vocals` / `remove all effects from the snare` | Removes effects |
| `set the vocals volume to 80%` / `set volume of drums to -6 dB` | Sets track volume |
| `turn the bass down by 2 dB` / `make the hats quieter` | Nudges volume (3 dB if no amount given) |
| `pan the guitar 30% right` / `pan hats hard left` / `center the bass` | Panning |
| `mute the drums` / `solo bass` / `unmute keys` | Mute and solo |
| `rename track 2 to Pads` | Renames a track |
| `set the tempo to 140` | Tempo |
| `play` / `stop` / `undo` | Transport, and undo of the last volume/pan/mute/tempo change |
| `what are my tracks` | Lists tracks, volume, pan, mixer channel and effects |
| `help` | Shows examples |

Chain steps with "and" or "then":
`add a track called Pad and put reverb on it, then pan it 20% left`.

Effect names it knows: reverb, delay/echo, compressor, limiter, eq, filter (low/high pass),
distortion/saturation, bitcrush/lofi, flanger, stereo widener, bass boost, OTT/multiband,
gate, amp, pitch shifter. You can also use any built-in LMMS effect by its own name.

Track names don't have to be exact: "vocal", "the vocals" and "vocals track" all find a
track called "Vocals".

## Two brains

1. **Built-in rules (always on, nothing to install).** Handles the phrasings above instantly,
   offline, at no cost.
2. **Local AI (optional).** Anything the rules don't understand, like
   `make the vocals sit better in the mix`, is sent to a language model running on your own PC
   through [Ollama](https://ollama.com). The model only picks from the same actions listed
   above, so it can't do anything the rules couldn't. Nothing leaves your computer.

### Setting up the local AI (Windows)

1. Install Ollama from https://ollama.com/download (free).
2. Open a terminal and run `ollama pull qwen3:4b` once (about 2.5 GB download).
3. In the Assistant window, make sure **Local AI (Ollama)** is ticked. The model box defaults
   to `qwen3:4b`; you can type another model name you have pulled.

Ollama needs to be running (it starts with Windows after install). If it isn't, the
assistant says so and the built-in commands keep working.

Settings are stored in the LMMS config file under `<assistant ai="1" model="..." url="..."/>`.
`url` defaults to `http://localhost:11434`.

## How it works (for development)

- `src/core/AssistantCommand.cpp`: the command list, the rule-based parser, and the JSON format
  the language model must answer in. Unit tested in `tests/src/core/AssistantCommandTest.cpp`.
- `src/gui/AssistantController.cpp`: runs commands through LMMS's own models (tracks, mixer
  channels, effect chains), so every change shows up in the UI and is saved with the project.
  Undo goes through LMMS's own undo history: knob-style changes (volume, pan, mute, solo, tempo)
  are recorded there, but adding tracks or effects is not, so remove those by hand for now. Talks to Ollama's `/api/chat` with a JSON schema so answers are
  always machine-readable.
- `src/gui/AssistantView.cpp`: the chat window, menu entry and Ctrl+K shortcut.

Adding a new command means: add an `Action`, teach `parseClause` a phrasing, add it to
`actionReference()` for the model, and handle it in `AssistantController::runOne`.

## Known limits (first version)

- Effects are added with default settings; it doesn't yet set effect knobs (e.g. reverb size).
- No note/pattern editing, sample import, or automation yet.
- If one step in a chained request fails, the steps after it are skipped (earlier ones stay).
- A Claude API option is planned for harder requests; it is not in this version.
