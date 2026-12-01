# PsyRate – psychoacoustic rating interfaces for VR (Unreal Engine 5.8)

Configurable rating interfaces, trial sequencing and data logging for listening experiments in VR.
A new study needs **a JSON config** (and optionally a level) – no new C++ or Blueprints.

- Headset: HTC **Vive Focus Vision** as PC-VR through **OpenXR** (no vendor SDK). Desktop mode for piloting at the desk.
- Audio: **external renderer over OSC** (Max/Pd, SuperCollider, SPARTA, the lab's engine…), or UE's own audio, or silent.
- Rating paradigms (v1): **slider/VAS**, **Likert/ACR**, **multi-attribute/semantic differential (e.g. SAQI)**, **MUSHRA**.
- Output: long-format CSV + events + head/controller pose + session JSON; Python package in `analysis/`.

## Quick start

1. Open/build `PsyRateLab.uproject` with UE 5.8 (Visual Studio 2022 with *.NET Framework 4.8 SDK* and the C++ game workload).
   ```powershell
   E:\UNREALENGINE\UE_5.8\Engine\Build\BatchFiles\Build.bat PsyRateLabEditor Win64 Development -project="$PWD\PsyRateLab.uproject" -WaitMutex
   ```
   The very first windowed/VR start compiles the engine shaders and can take a long time; later starts are fast.
   Alternatively use `tools\run_experiment.ps1` (see its header for examples).
2. **Desk pilot (no headset, no renderer):**
   ```powershell
   E:\UNREALENGINE\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe "$PWD\PsyRateLab.uproject" -game -windowed -ResX=1600 -ResY=900 -nohmd -PsyConfig=Experiments/demo_slider.json -Participant=P01
   ```
   Click the panel with the mouse.
3. **With the external renderer over OSC** – start your renderer (or the mock) first, then UE:
   ```powershell
   py -3 tools\mock_renderer.py --config Experiments\demo_osc.json
   ```
   ```powershell
   E:\UNREALENGINE\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe "$PWD\PsyRateLab.uproject" -game -PsyConfig=Experiments/demo_osc.json -Participant=P01 -Session=1
   ```
4. **In VR**: connect the Focus Vision (VIVE Hub/VIVE Streaming or SteamVR) and make sure that runtime is the
   *active OpenXR runtime*. The project starts in VR automatically when a headset is available (`bStartInVR`), otherwise
   it falls back to desktop mode. Point with either controller, pull the **trigger** to click, use the **thumbstick
   left/right** to fine-adjust the last touched slider.

### Command line

| Argument | Meaning |
|---|---|
| `-PsyConfig=<file>` | experiment config (relative to the project dir). Default `Experiments/demo_slider.json` |
| `-Participant=P07` `-Session=2` | written to every row and the file name; also seeds the randomization |
| `-PsySeed=1234` | override the seed |
| `-PsyAudio=null\|osc\|native` | override the backend (e.g. `null` to pilot an OSC study without the renderer) |
| `-PsyOutput=<dir>` | override the output directory |
| `-nohmd` | force desktop mode |
| `-PsyAutoRespond -PsyQuitOnEnd -PsyTimeScale=0.05` | scripted participant for pipeline tests (fast, headless with `-nullrhi`) |

### Operator

The desktop window title always shows the current state (`PsyRate | P07 | Trial 12/40 …`), even while the window mirrors
the headset. Keyboard (game window focused): **R** recenter (also resets head-tracking yaw), **F8** skip trial / continue,
**F10** abort (data so far is kept), **←/→** fine-adjust.

## Writing an experiment config

See `Experiments/` for complete examples. Structure:

```jsonc
{
  "experiment": "reverb_plausibility_pilot",        // used in file names
  "seed": "participant",                             // "participant", "participant_session" or an integer
  "audioBackend": { "type": "osc", "host": "127.0.0.1", "port": 9000, "listenPort": 9001,
                    "headPose": { "enabled": true, "rateHz": 90, "format": "ypr" } },
  "stimuli": { "room_A_hrtf1": { "duration": 4.0 } }, // optional table; required for native audio ("asset")
  "output": { "dir": "Saved/PsyRate", "logPose": true, "poseRateHz": 60, "logSliderMoves": true },
  "presentation": { "autoPlay": true, "mustListen": true, "maxPlays": -1, "pauseEvery": 10, "shuffleBlocks": false,
                    "hideUiDuringStimulus": false, "panelDistance": 120, "panelHeightOffset": -15,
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

Rules implemented (PLAN §7):
- Slider handle is invisible until first touched (`startUndefined`), every item must be touched (`requireAll`).
- Rating is locked until the stimulus (or, for MUSHRA, that letter) has been played (`mustListen`); `maxPlays` limits replays.
- MUSHRA: hidden reference + anchors via `role`, open **Reference** button, letters/positions reshuffled every trial.
- Training blocks are flagged in the data (`training` column, badge on the panel).
- Pause screen every N trials and between blocks. Seeded, reproducible order; the full order and MUSHRA letter
  mapping are stored in the session JSON.
- RT from stimulus onset (`rt_ms`) *and* from the end of the first presentation (`rt_offset_ms`). The "end" is the
  first `stim_off` of the trial, which can also be an interruption (Stop button, switching MUSHRA letters); check
  `_events.csv` (`stim_off ... completed|interrupted`) if you need complete presentations only.
- `mustListen` unlocks rating when playback *starts* (not when it ends).
- `hideUiDuringStimulus` for audiovisual studies.

The config is validated on start; errors name the exact JSON path (e.g. `blocks[1].trials[3] ("A2"): scale "saqi2" is
not defined`). The error is shown in the operator overlay/log and nothing is recorded.

## OSC protocol (external renderer)

All addresses are configurable in `audioBackend.addresses`. Defaults:

| Direction | Address | Arguments | When |
|---|---|---|---|
| UE → renderer | `/psy/trial` | `int trialIndex, string trialId` | a trial starts |
| UE → renderer | `/psy/prepare` | `string stimulusId` | for each stimulus of the coming trial (preload) |
| UE → renderer | `/psy/play` | `string stimulusId` | play (a renderer should stop whatever is playing) |
| UE → renderer | `/psy/stop` | – | stop / response submitted |
| UE → renderer | `/psy/param` | `string name, float value` | reserved for method of adjustment |
| UE → renderer | `/psy/listener/orientation` | `float yaw, pitch, roll` (deg) or `qw qx qy qz` | at `headPose.rateHz` |
| UE → renderer | `headPose.positionAddress` | `float x, y, z` (m) | optional |
| renderer → UE | `/psy/started` | `string stimulusId` | logged as `renderer_started` (latency check) |
| renderer → UE | `/psy/finished` | `string stimulusId` | **stimulus offset** (needed for `rt_offset_ms`) |

Coordinates are UE's (x forward, y right, z up, left-handed; yaw positive = turning right). Set
`headPose.invertYaw: true` if your renderer expects counter-clockwise azimuth. If a stimulus has a `duration`, a timer
ends it as a fallback when `/psy/finished` doesn't arrive (logged as `renderer_finished_timeout`).
`tools/mock_renderer.py` is a dependency-free reference implementation.

## Output

Files in `output.dir` (default `Saved/PsyRate/`), base name `<participant>_<experiment>_S<session>_<yyyymmdd-hhmmss>`:

- `_ratings.csv` – one row per rated value: `participant, session, block, training, trial_index, index_in_block,
  repetition, trial_id, stimulus, role, position, condition_<key>…, scale, scale_type, item, value, value_label, rt_ms,
  rt_offset_ms, n_plays, n_plays_total, t_trial_on, t_stim_on, t_stim_off, t_response`. Flushed after every trial.
- `_events.csv` – every event (`trial_start`, `play`, `stim_on`, `stim_off`, `first_touch`, `value`, `submit_refused`,
  `submit`, `renderer_started`, `renderer_finished`, …) with `t_ms`.
- `_pose.csv` – head/left/right position (cm) and orientation at `poseRateHz`.
- `_session.json` – config copy, seed, trial order, MUSHRA letter mapping, plugin/engine version, git hash, HMD, status.

All `t_*` are milliseconds since `experiment_start` (monotonic clock).

## Analysis (Python)

```powershell
py -3.13 -m venv analysis\.venv
analysis\.venv\Scripts\python.exe -m pip install -e "analysis[dev]"
```
```powershell
analysis\.venv\Scripts\python.exe -m psyrate check Saved\PsyRate
```
```powershell
analysis\.venv\Scripts\python.exe -m psyrate summary Saved\PsyRate
```

`check` verifies every session against its planned trial order and MUSHRA mapping; `summary` prints mean/SD/95 % CI per
scale × item × condition, listening behaviour and MUSHRA post-screening (BS.1534-3); `export` writes one combined CSV;
`plots` writes quick-look PNGs. In Python:

```python
import psyrate
from psyrate import stats
df = psyrate.combine_ratings(psyrate.load_sessions("Saved/PsyRate"))
stats.describe(df, ["scale", "item", "condition_room"])
stats.mushra_postscreen(df)
```

## Using PsyRate in another project (prebuilt plugin)

Build the ready-made binary once (takes ~10 min; output in `Build\PsyRate_UE5.8_Win64`, add `-Zip` for a zip file):
```powershell
.\tools\package_plugin.ps1
```
Then, in any UE 5.8 project (works for Blueprint-only projects, no Visual Studio needed):

1. Copy the package folder to `<YourProject>\Plugins\PsyRate` and enable *PsyRate* (Edit → Plugins, or add
   `{ "Name": "PsyRate", "Enabled": true }` to the `.uproject`). OSC, Enhanced Input, OpenXR and XRBase are enabled automatically.
2. Copy the two Enhanced Input lines from `Config/DefaultInput.ini` into the project's `Config/DefaultInput.ini`
   (otherwise the controllers and mouse do nothing).
3. Use the PsyRate game mode: either `GlobalDefaultGameMode=/Script/PsyRateVR.PsyGameMode` under
   `[/Script/EngineSettings.GameMapsSettings]` in `DefaultEngine.ini`, or set *PsyGameMode* in a level's World Settings.
   The neutral floor and lights are only spawned on the empty Entry map, so your own levels stay untouched.
4. Optional: the exposure/bloom/forward-shading block from `Config/DefaultEngine.ini`, and `bStartInVR=True` from `DefaultGame.ini`.
5. Put your configs into `<YourProject>\Experiments\` and start with `-PsyConfig=Experiments/<file>.json` (see Command line).

Projects with their own pawn/game mode can skip step 3 and use only the parts they need: `UPsyExperimentSubsystem`
(`StartExperiment`), the `APsyRatingPanel` actor, and a `UWidgetInteractionComponent` on their own controllers.
The binary only works with UE 5.8 on Win64; for other engine versions rebuild from source.

## Development

- Architecture and roadmap: `PLAN.md`; conventions and commands: `CLAUDE.md`.
- Automation tests (`PsyRate.*`): config loader, planner reproducibility, sequencer rules, CSV contract, OSC loopback.
- Python tests: `analysis\.venv\Scripts\python.exe -m pytest analysis` (includes real UE output in `analysis/tests/data`).
