# PsyRate – Rating Interfaces for Psychoacoustic Experiments in VR (Unreal Engine)

Working name: **PsyRate** (rename freely). Goal: a reusable Unreal Engine plugin that gives the lab
configurable rating interfaces, a trial sequencer and data logging for listening experiments in VR.
Each new study should only need a config file plus a level, with no new C++ code.

---

## 0. Decisions to make before coding (fill these in)

| Question | Options / notes | Decision |
|---|---|---|
| Unreal version | Whatever the lab already runs (5.x). Pin it in `.uplugin` and CLAUDE.md | **UE 5.8** (5.8.2) |
| Headset(s) | Quest (Link/Air Link), Vive/Index, Varjo… → use **OpenXR** only, no vendor SDKs | **HTC Vive Focus Vision** as PC-VR via OpenXR (VIVE Hub / SteamVR runtime) |
| Audio rendering | (a) inside UE (MetaSounds / native spatializer) or (b) **external renderer** (lab’s own virtual-acoustics engine, SSR, Max/Pd, etc.) controlled via OSC | **(b) external renderer over OSC** preferred; native UE player kept as fallback |
| First paradigms needed | see §2, pick 3–4 for v1 | *Proposed (please confirm):* Slider/VAS, Likert, multi-attribute (SAQI), MUSHRA |
| Analysis toolchain | R / Python / MATLAB → shapes the output format (long-format CSV recommended) | **Python** (`analysis/`, pandas), long-format CSV |
| Sync needs | Is Lab Streaming Layer (LSL) needed (EEG, physiology, motion capture)? | *Proposed (please confirm):* not for v1 |

---

## 1. Design principles

1. **Data-driven.** An experiment is defined in an external JSON (or YAML) file: blocks, trials, stimuli,
   rating scales, randomization. Experimenters edit configs, not Blueprints.
2. **C++ first, minimal binary assets.** `.uasset` files (Blueprints, UMG widgets) are binary, so Claude Code
   (and git diffs) can't really work with them. Build all logic, and as much UI as possible, in C++
   (UMG widget trees built in C++, or Slate). Keep Blueprint subclasses as thin "skins" (colors, fonts)
   that a human makes in the editor.
3. **Audio-backend agnostic.** Rating UIs never play audio directly. They talk to an `IStimulusPlayer`
   interface that has two implementations: UE audio and external renderer via OSC.
4. **Log everything, timestamped.** Each rating event, slider movement (optional), stimulus on/offset,
   and head/controller pose (optional, at a configurable rate) gets a monotonic timestamp.
5. **Interaction-method agnostic.** The same scale works with laser pointer, direct touch, thumbstick, or
   a desktop mouse (for piloting without a headset).

---

## 2. Rating paradigms (scale types)

Each is a `UPsyRatingScale` subclass with a matching widget. Priority suggestion in brackets.

| Scale | Description | Notes |
|---|---|---|
| **Continuous slider / VAS** [v1] | Single slider, configurable range, labels at ends/ticks, optional hidden numeric value | Base class for most others |
| **Categorical / Likert** [v1] | N discrete buttons or a snapped slider (e.g. ACR 5-point) | |
| **Semantic differential / multi-attribute** [v1] | Several sliders with bipolar labels on one panel, e.g. **SAQI** attributes | Attribute list from config |
| **MUSHRA-style multi-stimulus** [v1] | K stimuli with play buttons, one slider each, hidden reference + anchor, open reference button | ITU-R BS.1534 logic: shuffle conditions per trial, enforce "listened to all" rule |
| **n-AFC / ABX / paired comparison** [v2] | 2AFC, 3AFC, ABX, A/B preference with optional strength | Feeds adaptive procedures |
| **Adaptive staircase** [v2] | Transformed up-down (1u2d, 1u3d), configurable step sizes, reversals, stop rule | Logic as a pure C++ class (unit-testable) |
| **Method of adjustment** [v2] | Participant changes a parameter (level, delay, position) live until a criterion is met | Needs a live parameter channel to the audio backend |
| **Localization / direction pointing** [v2] | Participant points with controller or head gaze at the perceived source; logs azimuth/elevation (+ distance optional) | Very relevant for spatial audio; log the raw ray plus spherical coords in the listener frame |
| **Continuous rating over time** [v3] | Slider sampled at fixed rate while the stimulus plays | |
| **Magnitude estimation / free number** [v3] | VR number pad | |
| **Free text / questionnaire** [v3] | Pre/post questionnaires (demographics, SSQ, presence) | VR keyboard is painful, so keep text input optional |

---

## 3. Architecture

```
PsyRate/                         (plugin root, lives in <Project>/Plugins/PsyRate)
├── PsyRate.uplugin
├── Config/                      default settings
├── Content/                     minimal: materials, default fonts, thin BP skins
├── Resources/
├── Source/
│   ├── PsyRateCore/             Runtime – no UI, no rendering deps (testable)
│   │   ├── Experiment model     UPsyExperiment, Block, Trial, Condition, Stimulus refs
│   │   ├── Config loader        JSON → model, schema validation, clear errors
│   │   ├── Sequencer            state machine: Intro → Trial(Play → Rate → Confirm) → Pause → End
│   │   ├── Randomization        seeded RNG, shuffle, Latin square, blocking, counterbalancing
│   │   ├── Procedures           fixed list, adaptive staircase (pure logic)
│   │   ├── Logging              IPsyLogger: CSV (long format) + JSON session metadata
│   │   └── Interfaces           IStimulusPlayer, IPsyRatingResponder
│   ├── PsyRateAudio/            IStimulusPlayer implementations
│   │   ├── UE native player     SoundWave / MetaSound, spatialized or not
│   │   └── OSC player           sends /play, /stop, /param … to an external renderer
│   ├── PsyRateUI/               Rating widgets (UMG built in C++), world-space panel actor
│   ├── PsyRateVR/               OpenXR pawn, laser pointer (WidgetInteractionComponent),
│   │                            Enhanced Input mappings, head/controller pose sampler
│   ├── PsyRateLSL/  (optional)  LSL outlets for markers + ratings
│   └── PsyRateEditor/           Editor-only: config validator, "Dry run" sequencer preview
└── Tests/                       Automation Spec tests
```

**Key classes (sketch)**

- `UPsyExperimentSubsystem` (GameInstanceSubsystem): owns the session, loads config, drives the sequencer.
- `UPsyTrialSequencer`: explicit state machine, emits delegates (`OnTrialStarted`, `OnStimulusStarted`,
  `OnRatingSubmitted`, …). No UI code inside.
- `UPsyRatingScale` (abstract UObject): defines the response space, validation ("all sliders touched?"),
  serialization of the response. Subclasses per §2.
- `UPsyRatingWidget` (UUserWidget, C++): renders a scale; created from a factory based on scale type.
- `APsyRatingPanel`: world-space actor with `UWidgetComponent`; positions itself in front of the participant
  (configurable distance/height, optionally follows yaw only).
- `IStimulusPlayer`: `Prepare(StimulusId)`, `Play()`, `Stop()`, `SetParameter(Name, Value)`, `OnFinished`.
- `IPsyLogger`: `LogEvent(Type, Payload)`; one row per event, flushed after every trial (crash-safe).

---

## 4. Experiment config (example)

```json
{
  "experiment": "reverb_plausibility_pilot",
  "seed": "participant",
  "audioBackend": { "type": "osc", "host": "127.0.0.1", "port": 9000 },
  "output": { "dir": "Saved/PsyRate", "logPose": true, "poseRateHz": 60 },
  "scales": {
    "plaus": { "type": "slider", "min": 0, "max": 100, "labels": ["implausible", "plausible"], "showValue": false },
    "saqi":  { "type": "multiAttribute", "attributes": [
                 { "id": "tone_color", "left": "darker", "right": "brighter" },
                 { "id": "source_width", "left": "smaller", "right": "larger" } ] }
  },
  "blocks": [
    { "id": "training", "trials": [ { "stimulus": "train_01", "scale": "plaus" } ], "randomize": false },
    { "id": "main", "randomize": true, "repetitions": 2,
      "trials": [
        { "stimulus": "room_A_hrtf1", "scale": "saqi", "conditions": { "room": "A", "hrtf": 1 } },
        { "stimulus": "room_A_hrtf2", "scale": "saqi", "conditions": { "room": "A", "hrtf": 2 } }
      ] }
  ]
}
```

Participant ID, session number and seed are entered at startup (desktop operator UI or command line:
`-PsyConfig=... -Participant=P07`).

---

## 5. Output format

- `P07_<experiment>_<timestamp>_ratings.csv`: **long format**, one row per response value:
  `participant, session, block, trial_index, trial_id, stimulus, condition_*, scale, item, value, rt_ms,
  n_plays, t_stim_on, t_response`
- `..._events.csv`: every sequencer/audio/UI event with timestamp
- `..._pose.csv` (optional): head + controller pose at fixed rate
- `..._session.json`: config copy, plugin version, git hash, UE version, HMD info, seed, trial order
- Optional LSL streams for markers and ratings

---

## 6. Phased roadmap

**Phase 1: Skeleton & core (no VR needed)**
- Plugin scaffold, modules, `.uplugin`, build via `RunUAT BuildPlugin`
- Experiment model + JSON loader + validation with readable errors
- Sequencer state machine + randomization (seeded) + CSV/JSON logger
- Automation tests for loader, randomization reproducibility, sequencer transitions
- ✅ Done when a config runs headless/in desktop mode and produces correct CSVs

**Phase 2: First UI + desktop piloting**
- Slider, Likert, multi-attribute widgets (C++ UMG)
- World-space panel actor; mouse interaction for desktop testing
- UE-native stimulus player
- ✅ Done when a full study can be piloted at the desk

**Phase 3: VR**
- OpenXR pawn, laser pointer via `WidgetInteractionComponent`, Enhanced Input (trigger = click,
  thumbstick = fine slider adjustment)
- Panel placement/recentering, pose logging
- ✅ Done when it runs on the lab headset with stable frame rate

**Phase 4: External audio + advanced paradigms**
- OSC stimulus player (UE OSC plugin), parameter channel
- MUSHRA, n-AFC/ABX, adaptive staircase, localization pointing
- Optional LSL module

**Phase 5: Tooling & docs**
- Editor config validator, dry-run preview (prints trial order)
- Example level + example configs per paradigm
- README for experimenters (how to write a config), developer docs

---

## 7. Psychoacoustics-specific requirements (checklist)

- [ ] Slider starts with **no handle** / undefined value (avoid anchoring), configurable
- [ ] "Must listen before rating" and "must touch every slider" rules
- [ ] Replay limit (configurable, logged `n_plays`)
- [ ] MUSHRA: hidden reference + anchor, open reference, per-trial shuffling of letter/position mapping
- [ ] Training block that's flagged in the data
- [ ] Pause screens / break every N trials
- [ ] Reproducible order from seed; order saved in session JSON
- [ ] Response times measured from stimulus onset *and* from end of stimulus
- [ ] Silence/visual-only mode for audiovisual studies (UI hidden during stimulus if desired)
- [ ] Operator view on the desktop monitor (current trial, progress, abort/skip)

---

## 8. Notes for working with Claude Code

- Claude Code can write and refactor C++, configs, tests and docs. It **can't** open the Unreal Editor or
  edit `.uasset` files, so it can only compile and run tests if UE is installed on the machine where it runs.
  Otherwise, build locally and paste compiler errors back in.
- Commit a `CLAUDE.md` (below) so each session knows the conventions.
- Work phase by phase; ask for tests together with each core feature.
- `.gitignore`: `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`; use Git LFS for any `.uasset`.

### Suggested `CLAUDE.md`

```markdown
# PsyRate – Unreal Engine plugin for psychoacoustic rating interfaces in VR

- Engine: Unreal Engine <VERSION>, Windows, OpenXR only.
- Read PLAN.md for architecture and roadmap. Current phase: <N>.
- Prefer C++ over Blueprints; never require new .uasset files for logic.
- PsyRateCore must not depend on UMG, Slate, XR or audio modules.
- Every core feature gets an Automation Spec test in Source/*/Private/Tests.
- Follow Unreal coding standard (U/A/F/I prefixes, UPROPERTY for GC-relevant pointers).
- Build: <path>/Engine/Build/BatchFiles/RunUAT.bat BuildPlugin -Plugin=<abs>/PsyRate.uplugin -Package=<out>
- Tests: UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests PsyRate; Quit" -unattended -nullrhi
- Output data format is a contract with the analysis scripts – don't change column names without updating docs.
```
