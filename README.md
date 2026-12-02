# PsyRate – psychoacoustic rating interfaces for VR (Unreal Engine 5.8)

Configurable rating interfaces, trial sequencing and data logging for listening experiments in VR.
A new study needs **a JSON config** (and optionally a level with your room) – no new C++ or Blueprints.

- **Headset:** HTC Vive Focus Vision as PC-VR through **OpenXR** (no vendor SDK). Desktop mode for piloting at the desk.
- **Audio:** an **external renderer over OSC** (Max/Pd, SuperCollider, IEM/SPARTA plugins in a DAW, the lab's engine …),
  with continuous **head orientation** for head-tracked binaural/ambisonic rendering. UE's own audio or a silent backend also work.
- **Rating paradigms (v1):** slider/VAS, Likert/ACR, multi-attribute/semantic differential (e.g. SAQI), MUSHRA.
- **Output:** long-format CSV + event log + head/controller pose + session JSON; Python package `analysis/` to check and summarize.

### Contents

1. [How it fits together](#1-how-it-fits-together)
2. [Setup](#2-setup)
3. [Running a session](#3-running-a-session)
4. [Running a study, step by step](#4-running-a-study-step-by-step)
5. [Writing an experiment config](#5-writing-an-experiment-config)
6. [External renderer: OSC protocol](#6-external-renderer-osc-protocol)
7. [Head tracking for binaural / ambisonic rendering](#7-head-tracking-for-binaural--ambisonic-rendering)
8. [Rating panel inside your own room / environment](#8-rating-panel-inside-your-own-room--environment)
9. [Using PsyRate in another project (prebuilt plugin)](#9-using-psyrate-in-another-project-prebuilt-plugin)
10. [Output files](#10-output-files)
11. [Analysis (Python)](#11-analysis-python)
12. [Status and known limitations](#12-status-and-known-limitations)
13. [Development](#13-development)

---

## 1. How it fits together

```
   experiment.json ──► UE (PsyRate)                                  ──► Saved/PsyRate/*_ratings.csv, *_events.csv,
                        │  sequencer: intro → trials → pauses → end          *_pose.csv, *_session.json
                        │  rating panel in VR, laser pointers                      │
                        │                                                         ▼
                        │  /psy/play, /psy/stop, /psy/trial …  ─────►        analysis/ (python -m psyrate …)
                        │  /psy/listener/orientation (≈90 Hz)  ─────►  your renderer ──► headphones
                        ◄──────────────  /psy/started, /psy/finished ───────┘
```

- **UE never plays the stimuli itself** (with the OSC backend). It tells the renderer *what* to play and *where the
  listener's head points*; the renderer does the audio. UE logs everything with timestamps.
- The plugin `Plugins/PsyRate` has four modules: **Core** (config, randomization, sequencer, logging – no UI/VR/audio),
  **Audio** (OSC and native players), **UI** (the panel, built in C++/Slate), **VR** (pawn, controllers, game mode, operator HUD).
- `PsyRateLab.uproject` is a thin host project that runs the plugin; the plugin can also be dropped into other projects (§9).

## 2. Setup

1. **Unreal Engine 5.8** and **Visual Studio 2022** with the C++ game workload and the *.NET Framework 4.8 SDK* component
   (without it UE's build tool fails with "Could not find NetFxSDK").
2. Build (several minutes):
   ```powershell
   E:\UNREALENGINE\UE_5.8\Engine\Build\BatchFiles\Build.bat PsyRateLabEditor Win64 Development -project="$PWD\PsyRateLab.uproject" -WaitMutex
   ```
   The **first windowed/VR start compiles all engine shaders** and can take 10–30 minutes; later starts are fast.
3. **VR:** connect the Focus Vision (VIVE Hub / VIVE Streaming or SteamVR) and make that runtime the **active OpenXR
   runtime**. The project starts in VR automatically when a headset is available, otherwise in desktop mode.
4. **Python** (for analysis and the mock renderer):
   ```powershell
   py -3.13 -m venv analysis\.venv
   analysis\.venv\Scripts\python.exe -m pip install -e "analysis[dev]"
   ```

## 3. Running a session

The launch script wraps the long command lines:

```powershell
.\tools\run_experiment.ps1 -Config Experiments/demo_osc.json -Participant P07 -Session 1
```

| Script switch | Effect |
|---|---|
| `-Desktop` | no headset, windowed; click the panel with the mouse |
| `-Audio null` | silent backend – pilot an OSC study without the renderer |
| `-AutoTest` | scripted participant, headless and fast – checks the whole data pipeline |

Underlying command-line arguments (for `UnrealEditor.exe <project> [/Game/Maps/Level] -game …` or a packaged build):

| Argument | Meaning |
|---|---|
| `-PsyConfig=<file>` | experiment config, relative to the project dir (default `Experiments/demo_slider.json`) |
| `-Participant=P07` `-Session=2` | written to every row and the file name; also seeds the randomization |
| `-PsySeed=1234` | override the seed |
| `-PsyAudio=null\|osc\|native` | override the audio backend of the config |
| `-PsyOutput=<dir>` | override the output directory |
| `-nohmd` | force desktop mode |
| `-PsyAutoRespond -PsyQuitOnEnd -PsyTimeScale=0.05` | scripted participant for pipeline tests (add `-nullrhi` for headless) |

**Participant controls (VR):** point with either controller, **trigger** = click, **thumbstick left/right** = fine-adjust
the last touched slider.

**Operator:** the desktop window title always shows the state (`PsyRate | P07 | Trial 12/40 … [playing]`), even while the
window mirrors the headset; in desktop mode an overlay shows more. Keyboard (game window focused):
**R** recenter (panel + head-tracking yaw), **F8** skip trial / continue, **F10** abort (data so far is kept),
**←/→** fine-adjust.

## 4. Running a study, step by step

1. **Write the config** – copy `Experiments/demo_osc.json` to `Experiments/my_study.json` and adapt stimuli, scales,
   blocks and conditions (§5). Stimulus ids are the names your renderer knows. Every key under `conditions` becomes a
   `condition_<key>` column in the data, so encode your design factors there.
2. **Connect your renderer** (§6): play on `/psy/play <id>`, stop on `/psy/stop`, answer `/psy/finished <id>`.
   For head-tracked binaural rendering, route `/psy/listener/orientation` to your rotator (§7).
   Compare with `py -3 tools\mock_renderer.py --config Experiments\my_study.json`, which prints everything UE sends.
3. **Pilot at the desk:** `.\tools\run_experiment.ps1 -Config Experiments/my_study.json -Participant PILOT -Desktop`
   (add `-Audio null` without renderer). Config mistakes stop the start with the exact location, e.g.
   `blocks[1].trials[3] ("A2"): scale "saqi2" is not defined`.
4. **Check the data pipeline:** run `-AutoTest` once, then
   `analysis\.venv\Scripts\python.exe -m psyrate summary Saved\PsyRate --include-auto` – your conditions should show up as columns.
5. **Sessions:** start the renderer, then `.\tools\run_experiment.ps1 -Config Experiments/my_study.json -Participant P01 -Session 1`.
   Seat the participant, press **R** once they look straight ahead.
6. **Analysis** (§11): `python -m psyrate check Saved\PsyRate`, then `summary` / `export` or the Python API.

## 5. Writing an experiment config

See `Experiments/` for complete examples (`demo_slider.json` – silent desk demo, `demo_osc.json` – OSC + head tracking,
`demo_mushra.json` – MUSHRA). Structure:

```jsonc
{
  "experiment": "reverb_plausibility_pilot",        // used in file names
  "seed": "participant",                             // "participant", "participant_session" or an integer
  "audioBackend": { "type": "osc", "host": "127.0.0.1", "port": 9000, "listenPort": 9001,
                    "headPose": { "enabled": true, "rateHz": 90, "format": "ypr", "invertYaw": false } },
  "stimuli": { "room_A_hrtf1": { "duration": 4.0 } }, // optional table; required for native audio ("asset")
  "output": { "dir": "Saved/PsyRate", "logPose": true, "poseRateHz": 60, "logSliderMoves": true },
  "presentation": { "autoPlay": true, "mustListen": true, "maxPlays": -1, "pauseEvery": 10, "shuffleBlocks": false,
                    "hideUiDuringStimulus": false, "panelDistance": 120, "panelHeightOffset": -15, "panelFollowYaw": false,
                    "introText": "...", "pauseText": "...", "endText": "...", "submitLabel": "Next" },
  "scales": {
    "plaus": { "type": "slider", "min": 0, "max": 100, "step": 0, "labels": ["implausible", "plausible"],
               "showValue": false, "startUndefined": true, "requireAll": true, "prompt": "..." },
    "acr":   { "type": "likert", "labels": ["Bad", "Poor", "Fair", "Good", "Excellent"] },
    "saqi":  { "type": "multiAttribute", "min": -3, "max": 3,
               "attributes": [ { "id": "tone_color", "title": "Tone color", "left": "darker", "right": "brighter" } ] },
    "mu":    { "type": "mushra" }                     // 0..100, labels Bad..Excellent by default
  },
  "blocks": [
    { "id": "training", "trials": [ { "stimulus": "train_01", "scale": "plaus" } ] },   // id "training" => flagged
    { "id": "main", "randomize": true, "repetitions": 2, "pauseEvery": 0, "introText": "...",
      "trials": [
        { "id": "A1", "stimulus": "room_A_hrtf1", "scale": "saqi", "conditions": { "room": "A", "hrtf": 1 },
          "maxPlays": 3, "mustListen": true, "prompt": "per-trial question" },
        { "id": "castanets", "scale": "mu", "reference": "castanets_ref", "conditions": { "item": "castanets" },
          "stimuli": [ { "stimulus": "castanets_ref", "role": "reference" },
                       { "stimulus": "castanets_lp35", "role": "anchor" },
                       { "stimulus": "castanets_codecA", "conditions": { "codec": "A" } } ] }
      ] }
  ]
}
```

| Scale `type` | Panel | Data rows per trial |
|---|---|---|
| `slider` | one continuous slider, end labels (+ intermediate labels if more than two) | 1 |
| `likert` | one button per label/point | 1 (`value` = 1…N, `value_label` = text) |
| `multiAttribute` | one bipolar slider per attribute | one per attribute (`item` = attribute id) |
| `mushra` | Reference button + one vertical slider and play button per letter | one per stimulus (`item` = letter, `role`, `position`) |

Rules implemented:
- The slider handle is invisible until first touched (`startUndefined`, avoids anchoring); every item must be set (`requireAll`).
- Rating is locked until the stimulus (for MUSHRA: that letter) has been played (`mustListen`; unlocks when playback
  *starts*); `maxPlays` limits replays per stimulus.
- MUSHRA: hidden reference and anchors via `role`, open **Reference** button, letters/positions reshuffled every trial.
- Training blocks are flagged (`training` column, badge on the panel). Pause screen every N trials and between blocks.
- Seeded, reproducible order; the full order and MUSHRA letter mapping are stored in the session JSON.
- RT from stimulus onset (`rt_ms`) and from the end of the first presentation (`rt_offset_ms`). That "end" is the first
  `stim_off` of the trial and can be an interruption (Stop, switching MUSHRA letters) – `_events.csv` says
  `completed` or `interrupted`.
- `hideUiDuringStimulus` hides the panel while a stimulus plays (audiovisual studies).

## 6. External renderer: OSC protocol

UE sends to `audioBackend.host:port` (default `127.0.0.1:9000`) and listens on `listenPort` (default 9001).
All addresses are configurable in `audioBackend.addresses` (and `headPose.address`).

| Direction | Address (default) | Arguments | When |
|---|---|---|---|
| UE → renderer | `/psy/trial` | `int trialIndex, string trialId` | a trial starts |
| UE → renderer | `/psy/prepare` | `string stimulusId` | for each stimulus of the coming trial (preload) |
| UE → renderer | `/psy/play` | `string stimulusId` | play – a renderer should stop whatever is playing |
| UE → renderer | `/psy/stop` | – | Stop button / response submitted |
| UE → renderer | `/psy/param` | `string name, float value` | reserved for method of adjustment |
| UE → renderer | `/psy/listener/orientation` | `float yaw, pitch, roll` (deg) or `qw qx qy qz` | continuously, at `headPose.rateHz` (§7) |
| UE → renderer | `headPose.positionAddress` | `float x, y, z` (m) | optional, same rate |
| renderer → UE | `/psy/started` | `string stimulusId` | logged as `renderer_started` (latency check) |
| renderer → UE | `/psy/finished` | `string stimulusId` | **stimulus offset** – needed for correct offsets and `rt_offset_ms` |

A minimal renderer only needs `/psy/play`, `/psy/stop` and `/psy/finished`. If a stimulus has a `duration` in the
config, a timer ends it as a fallback when `/psy/finished` doesn't arrive (logged as `renderer_finished_timeout`).
The onset (`t_stim_on`) is the time UE *sent* `/psy/play`; the difference to `renderer_started` in the event log shows
the renderer latency. `tools/mock_renderer.py` is a dependency-free reference implementation of the renderer side.

## 7. Head tracking for binaural / ambisonic rendering

While the experiment runs (trials and pause screens), UE streams the **head orientation** to
`headPose.address` at `headPose.rateHz`:

```jsonc
"headPose": { "enabled": true, "rateHz": 90, "address": "/psy/listener/orientation",
              "format": "ypr",            // yaw pitch roll in degrees, or "quat" for qw qx qy qz
              "positionAddress": "",      // optional: x y z in metres
              "invertYaw": false }
```

For a **head-tracked binaural ambisonics** chain, feed it to a scene rotator before the binaural decoder:

```
stimulus (ambisonic) ──► rotator (e.g. IEM SceneRotator, SPARTA Rotator) ──► binaural decoder ──► headphones
                              ▲
UE /psy/listener/orientation ─┘
```

- **Address/format:** set `headPose.address` (and `format`) to what your rotator listens for (check the rotator's OSC
  documentation for the exact address; most accept yaw/pitch/roll in degrees, some quaternions).
  UE sends stimulus commands **and** head pose to the same `host:port`, so the receiving app (your renderer patch, or an
  OSC router in Max/Pd/the DAW) has to pass the orientation messages on to the rotator if it listens elsewhere.
- **Conventions:** values are in UE's frame – X forward, Y right, Z up; **yaw positive = turning right**, pitch positive =
  looking up. Ambisonics tools usually count yaw positive to the **left**, so you will most likely need
  `"invertYaw": true`. Pitch and roll signs can also differ between tools; per-axis flips are not configurable yet (§12).
- **Verify by ear:** with headphones on, play a frontal source and turn your head to the right – the source must move to
  your **left** (it stays fixed in the room). Then check nodding (pitch) and tilting (roll) the same way.
- **Forward direction:** yaw 0 = the virtual world's +X direction. Pressing **R** recenters, so the participant's current
  viewing direction becomes yaw 0. Seat the participant facing the intended front, then press R. For audiovisual
  studies the ambisonic scene's front must match the room's +X direction (§8).
- **Latency:** the pose is read once per frame, so it can lag the headset by up to one frame (≈11 ms at 90 Hz) plus the
  network and the renderer's own latency.
- **Logging:** independently of OSC, `output.logPose` writes head and controller poses to `_pose.csv` at `poseRateHz`.

## 8. Rating panel inside your own room / environment

The panel is not part of any level – the PsyRate game mode spawns it at runtime, so any level can host it:

1. Bring the room into a project that has PsyRate: copy its assets into `PsyRateLab/Content`, **or** put the prebuilt
   plugin into the room's own project (§9).
2. Open the level → **World Settings → GameMode Override → `PsyGameMode`**.
3. Start with that level: `UnrealEditor.exe <project> /Game/Maps/YourRoom -game -PsyConfig=Experiments/my_study.json -Participant P01`.

What happens then:
- The panel appears in front of the participant at `presentation.panelDistance` (cm) and `panelHeightOffset` (cm, relative
  to eye height), turned towards them; **R** re-places it. If it clips into furniture or walls, change those values.
  `panelFollowYaw: true` makes it follow the head slowly.
- The neutral grey floor and lights are only spawned on the empty default map, so your room stays as it is.
- The **participant starts at the world origin (0,0,0) facing +X**; a `PlayerStart` in the level is currently ignored.
  Place the room so that the listening position is at the origin and its "front" points along +X (this also keeps the
  ambisonic scene aligned, §7).
- Auto-exposure, bloom and motion blur are switched off project-wide (`Config/DefaultEngine.ini`). If a room was lit for
  auto-exposure, add a Post Process Volume with manual exposure to that level.
- For audiovisual studies, `hideUiDuringStimulus: true` hides the panel while a stimulus plays.

## 9. Using PsyRate in another project (prebuilt plugin)

Build the ready-made binary once (≈10 min; output in `Build\PsyRate_UE5.8_Win64`, `-Zip` also writes a zip):
```powershell
.\tools\package_plugin.ps1
```
Then, in any UE 5.8 Win64 project (also Blueprint-only projects – no Visual Studio needed):

1. Copy the package folder to `<YourProject>\Plugins\PsyRate` and enable *PsyRate* (Edit → Plugins, or add
   `{ "Name": "PsyRate", "Enabled": true }` to the `.uproject`). OSC, Enhanced Input, OpenXR and XRBase are enabled automatically.
2. Copy the two Enhanced Input lines from `Config/DefaultInput.ini` into the project's `Config/DefaultInput.ini`
   (otherwise the controllers and mouse do nothing). Do **not** add Default Mapping Contexts in the project's Enhanced
   Input settings – that switches OpenXR to a mode in which the PsyRate controllers stop working.
3. Use the PsyRate game mode: per level (World Settings, §8) or project-wide with
   `GlobalDefaultGameMode=/Script/PsyRateVR.PsyGameMode` under `[/Script/EngineSettings.GameMapsSettings]` in `DefaultEngine.ini`.
4. Optional: the exposure/bloom/forward-shading block from `Config/DefaultEngine.ini`, and `bStartInVR=True` from `DefaultGame.ini`.
5. Put configs into `<YourProject>\Experiments\` and start with `-PsyConfig=Experiments/<file>.json`.

Projects with their own pawn/game mode can use only the parts they need: `UPsyExperimentSubsystem` (`StartExperiment`),
the `APsyRatingPanel` actor, and a `UWidgetInteractionComponent` on their own controllers.
The binary only works with UE 5.8 on Win64; for other engine versions rebuild from source.

## 10. Output files

Files in `output.dir` (default `Saved/PsyRate/`), base name `<participant>_<experiment>_S<session>_<yyyymmdd-hhmmss>`:

- `_ratings.csv` – one row per rated value: `participant, session, block, training, trial_index, index_in_block,
  repetition, trial_id, stimulus, role, position, condition_<key>…, scale, scale_type, item, value, value_label, rt_ms,
  rt_offset_ms, n_plays, n_plays_total, t_trial_on, t_stim_on, t_stim_off, t_response`. Written after every trial,
  so a crash loses at most the current trial.
- `_events.csv` – every event (`trial_start`, `play`, `stim_on`, `stim_off`, `first_touch`, `value`, `submit_refused`,
  `submit`, `renderer_started`, `renderer_finished`, …) with `t_ms`.
- `_pose.csv` – head/left/right position (cm) and orientation (quaternion + yaw/pitch/roll) at `poseRateHz`.
- `_session.json` – config copy, seed, trial order, MUSHRA letter mapping, plugin/engine version, git hash, HMD, status
  (`completed` / `aborted`).

All `t_*` are milliseconds since `experiment_start` (monotonic clock). Column names are a contract with `analysis/`.

## 11. Analysis (Python)

```powershell
analysis\.venv\Scripts\python.exe -m psyrate check Saved\PsyRate
```
```powershell
analysis\.venv\Scripts\python.exe -m psyrate summary Saved\PsyRate
```

| Command | Does |
|---|---|
| `check <dir>` | verifies every session against its planned trial order and MUSHRA mapping |
| `summary <dir> [--by col …]` | mean/SD/95 % CI per scale × item × condition, listening behaviour, MUSHRA post-screening (ITU-R BS.1534-3) |
| `export <dir> <out.csv>` | all sessions combined into one long-format CSV |
| `plots <dir> <outdir>` | quick-look PNGs (condition means, MUSHRA boxplot, head yaw over time) |

Aborted sessions, training trials and `-PsyAutoRespond` test runs are excluded unless you add `--all`, `--training`,
`--include-auto`. In Python:

```python
import psyrate
from psyrate import stats
df = psyrate.combine_ratings(psyrate.load_sessions("Saved/PsyRate"))
stats.describe(df, ["scale", "item", "condition_room"])
stats.mushra_postscreen(df)          # ITU-R BS.1534-3 assessor exclusion
stats.zscore_within(df)              # per-participant normalization
stats.retest_reliability(df)         # repetition 1 vs 2
```

## 12. Status and known limitations

Verified: builds (editor, game, packaged plugin), 24 UE automation tests, 12 Python tests, complete headless sessions
over OSC against the mock renderer (incl. MUSHRA), the prebuilt plugin in a Blueprint-only project, the panel
rendering, and mouse interaction at the desk.

Not yet verified / not yet implemented:
- **In the headset:** controller interaction, frame rate and the Focus Vision button mapping. UE 5.8 has no Focus-specific
  controller profile; the controllers work only if the runtime (VIVE Hub / SteamVR) exposes them as a supported
  profile (Touch-, Index- or Vive-compatible).
- With the lab's real renderer and with the native UE audio backend.
- **Listener position:** always the world origin facing +X; `PlayerStart` is ignored.
- **Head-pose conventions:** only yaw can be inverted; per-axis flips, a yaw offset and presets for common rotators are missing.
- Rotation and stimulus commands go to the same OSC host:port.
- Not implemented from the plan: n-AFC/ABX, adaptive staircase, method of adjustment, localization pointing, LSL,
  editor validator / dry-run preview, example level.

## 13. Development

- Architecture and roadmap: `PLAN.md`; conventions, build/test commands and pitfalls: `CLAUDE.md`.
- Automation tests (`PsyRate.*`): config loader, planner reproducibility, sequencer rules, CSV contract, OSC loopback.
  ```powershell
  E:\UNREALENGINE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe "$PWD\PsyRateLab.uproject" -ExecCmds="Automation RunTests PsyRate; Quit" -unattended -nullrhi -nosplash -nosound
  ```
- Python tests (include real UE output in `analysis/tests/data` as contract test):
  ```powershell
  analysis\.venv\Scripts\python.exe -m pytest analysis
  ```
