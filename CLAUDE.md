# PsyRate – Unreal Engine plugin for psychoacoustic rating interfaces in VR

- Engine: Unreal Engine 5.8 (installed at `E:\UNREALENGINE\UE_5.8`), Windows, OpenXR only (no vendor SDKs).
  Headset: HTC Vive Focus Vision as PC-VR (VIVE Hub / SteamVR OpenXR runtime).
- Audio: preferably an external renderer controlled over OSC (`audioBackend.type = "osc"`); UE-native and silent `null` backends exist.
- Analysis: Python package in `analysis/` (pandas). Output CSV columns are a contract – see below.
- Read PLAN.md for architecture and roadmap. Implemented: phases 1–4 for slider, Likert, multi-attribute, MUSHRA, OSC.
  Not yet: n-AFC/ABX, staircase, method of adjustment, localization pointing, LSL, editor module.

## Layout
- `PsyRateLab.uproject` + `Source/PsyRateLab` – thin host project. `Config/` sets the game mode, Enhanced Input and Start-in-VR.
- `Plugins/PsyRate/Source/`
  - `PsyRateCore` – model, JSON loader/validation, planner (seeded randomization), sequencer state machine, CSV/JSON logger,
    stimulus-player interface + null player, auto-responder, `UPsyExperimentSubsystem`. No UI/XR/audio deps.
  - `PsyRateAudio` – `UPsyOscStimulusPlayer` (OSC), `UPsyNativeStimulusPlayer` (UE audio).
  - `PsyRateUI` – Slate panel (`SPsyPanel`) wrapped in `UPsyPanelWidget`, world-space `APsyRatingPanel`.
  - `PsyRateVR` – `APsyPawn` (OpenXR, laser pointers, runtime Enhanced Input), `APsyGameMode`, operator HUD.
- `Experiments/*.json` – example experiment configs. `tools/mock_renderer.py` – OSC renderer stand-in.
- `analysis/` – Python package `psyrate` + pytest tests (`tests/data` holds real UE output used as contract test).

## Conventions
- Prefer C++ over Blueprints; never require new .uasset files for logic. UI is Slate built in C++.
- PsyRateCore must not depend on UMG, Slate, XR or audio modules.
- Every core feature gets an Automation Spec test in `Source/*/Private/Tests`.
- Follow Unreal coding standard (U/A/F/I prefixes, UPROPERTY for GC-relevant pointers).
- UE 5.8 quirk: `FJsonObject::Values` keys are not `FString` – wrap with `FString(Pair.Key)`.
- OSC servers open their socket on a worker thread; packets sent in the same frame as `Listen()` are lost.
- `UPsyStimulusPlayer::BroadcastFinished` copies its id before resetting `CurrentStimulus` – callers pass
  `CurrentStimulus` itself (this aliasing bug once froze every OSC trial; regression test in PsyCoreSpec).
- First windowed/VR launch compiles all engine shaders (forward shading, SM6) – can take 30+ min on this machine.
  Headless runs with `-nullrhi` skip this.
- VR input: the pawn's Enhanced Input mapping context is created at runtime and maps raw XR keys. This only works
  because OpenXR then uses its *legacy* path (one OpenXR action per controller key, forwarded as key events). Do NOT
  add DefaultMappingContexts in project settings: OpenXR would switch to the enhanced path, which only binds contexts
  known before the session starts, and the controllers would go dead. (Log warning "No mapping context provided ..." is expected.)
- Head pose for OSC/logging is read in the pawn's Tick; it may lag the rendered pose by up to one frame.
- Never take full-desktop screenshots for visual checks; capture only the UE window (user has other apps open).

## Commands (PowerShell/bash, from repo root)
- Build: `E:\UNREALENGINE\UE_5.8\Engine\Build\BatchFiles\Build.bat PsyRateLabEditor Win64 Development -project=D:\UE5PsychoacousticRatingInterfaces\PsyRateLab.uproject -WaitMutex`
  (takes several minutes on this machine – run in background)
- Tests: `E:\UNREALENGINE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe D:\UE5PsychoacousticRatingInterfaces\PsyRateLab.uproject -ExecCmds="Automation RunTests PsyRate; Quit" -unattended -nullrhi -nosplash -nosound`
  → results in `Saved/Logs/PsyRateLab.log` (grep "Test Completed").
- Headless end-to-end run: `UnrealEditor-Cmd.exe <uproject> -game -nullrhi -nosound -unattended -PsyConfig=Experiments/demo_slider.json -Participant=AUTO01 -PsyAutoRespond -PsyQuitOnEnd -PsyTimeScale=0.05`
- Python: `analysis\.venv\Scripts\python.exe -m pytest analysis` ; CLI `python -m psyrate check|summary|export|plots <dir>`.
  `python` on this machine is the Store stub – use `py -3.13` or the venv.

## Output contract (don't change without updating analysis/psyrate/io.py and docs)
`<P>_<experiment>_S<session>_<timestamp>_ratings.csv` columns:
`participant, session, block, training, trial_index, index_in_block, repetition, trial_id, stimulus, role, position,
condition_<key>..., scale, scale_type, item, value, value_label, rt_ms, rt_offset_ms, n_plays, n_plays_total,
t_trial_on, t_stim_on, t_stim_off, t_response` (times in ms since experiment_start). Also `_events.csv`, `_pose.csv`, `_session.json`.
