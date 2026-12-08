# Phase 6 Manual Checklist: waveform-position-ui

Covers tasks 6.1 (R-WD-3), 6.2 (R-WD-4), 6.3 (R-PS-6). Mark each item Pass or Fail and add Notes.

## Binaries (Release)

- Standalone: `H:\Proyectos\Juce\Plugins\Grains\build-plugin-release\Source\plugin\GrainsPlugin_artefacts\Release\Standalone\Grains.exe`
- VST3: `H:\Proyectos\Juce\Plugins\Grains\build-plugin-release\Source\plugin\GrainsPlugin_artefacts\Release\VST3\Grains.vst3`
- Install for the DAW: copy `Grains.vst3` to `C:\Program Files\Common Files\VST3` (needs admin), then rescan plugins.
- Test material: two different `.wav` files (A, B; B visibly different shape), one long file (e.g. 30 s+), one corrupt/non-audio file renamed `.wav`.

Result slot for every item: `Result: [ ] Pass  [ ] Fail   Notes:`

## Part 1: Standalone-only

### R-PS-6 (task 6.3)

- [ ] **S1 Editor lists 9 controls, load UI and waveform view**
  - Steps: launch Grains.exe.
  - Expected: waveform view above 9 parameter controls with the table display names, a Load button, and a file/status label.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S2 Parameter count unchanged**
  - Steps: count the generic editor controls; compare with R-PS-3 table IDs (also check the DAW parameter list in D-items).
  - Expected: exactly 9 parameters, no extra from the waveform view.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S3 Fixed window size (R-PS-6 and R-WD-4)**
  - Steps: drag window edges/corners; try maximize.
  - Expected: size does not change; window is taller than before and all existing elements are visible.
  - Result: [ ] Pass  [ ] Fail   Notes:

### R-WD-3 (task 6.1)

- [ ] **S4 Peaks arrive with the loaded sample**
  - Steps: start with no sample; click Load and pick file A.
  - Expected: waveform for A appears.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S5 Stale load does not replace peaks**
  - Steps: load the long file, then immediately load B before the first finishes.
  - Expected: only B's waveform is shown at the end; B is what plays.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S6 Failed later load keeps current waveform**
  - Steps: with A playing and shown, load the corrupt `.wav`.
  - Expected: load fails with a status message; A keeps playing and A's waveform stays.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S7 Late-opened editor shows waveform**
  - Steps: not reachable via window close in Standalone; verify in DAW (D-item D5). Mark N/A here.
  - Expected: see D5.
  - Result: [ ] Pass  [ ] Fail  [ ] N/A   Notes:

- [ ] **S8 Peaks failure still loads and plays**
  - Steps: cannot be forced without a fault-injection build; verify via the alloc-failure sweep (`GRAINS_ALLOC_SWEEPS`) in `grains_tests`. If skipped, mark N/A.
  - Expected: sample audible, view shows "no waveform".
  - Result: [ ] Pass  [ ] Fail  [ ] N/A   Notes:

- [ ] **S9 Audio output unchanged**
  - Steps: with identical parameters and file, compare a render/recording against a build from `main`; or rely on the test suite if bit-compare is not feasible.
  - Expected: bit-identical output (no `SourceExchange`/`processBlock` change).
  - Result: [ ] Pass  [ ] Fail  [ ] N/A   Notes:

- [ ] **S10 Editor open during load**
  - Steps: with the editor open, load A, then B, repeatedly, including while audio plays.
  - Expected: view updates each time; no crash, no stale waveform.
  - Result: [ ] Pass  [ ] Fail   Notes:

### R-WD-4 (task 6.2)

- [ ] **S11 Empty state hint**
  - Steps: launch with no sample (fresh settings).
  - Expected: view shows a "drop a sample" hint, no waveform.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S12 Click jumps position**
  - Steps: load a sample, set `position` to 0.1 in the slider, click at 75% of the view width.
  - Expected: `position` becomes 0.75; marker moves there immediately.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S13 Drag continues from click and clamps**
  - Steps: press in the view, drag past the left edge, then past the right edge, release.
  - Expected: `position` follows the pointer and clamps to 0.0 and 1.0.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S14 Jitter band is read-only and follows parameter**
  - Steps: drag the `positionJitter` slider; then click/drag inside the view at the band edges.
  - Expected: band width updates with the slider; dragging in the view changes only `position`, never `positionJitter`.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S15 Marker follows generic slider**
  - Steps: move the `position` generic slider.
  - Expected: marker moves with it, with no visible lag or flicker.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **S16 No timer**
  - Steps: `rg "Timer" Source/plugin` for WaveformView files; observe CPU idle with editor open.
  - Expected: no `Timer` in the view; no repaint while nothing changes.
  - Result: [ ] Pass  [ ] Fail   Notes:

## Part 2: DAW-required (VST3)

- [ ] **D1 Editor and parameter list in the host (R-PS-6)**
  - Steps: insert Grains on a track; open the editor and the host's parameter list.
  - Expected: waveform view, 9 controls, Load button, status label; exactly 9 host parameters.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D2 Gestures recorded for automation**
  - Steps: arm `position` automation write; press, drag, release in the view; stop and inspect the lane.
  - Expected: one begin and one end gesture bracket the move; the lane records one continuous move.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D3 Marker follows automation**
  - Steps: draw/play back an automation ramp on `position` with the editor open.
  - Expected: marker follows during playback with no timer-driven repaint.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D4 Restore with missing file clears waveform**
  - Steps: load A, save the project, close the DAW, rename/move A, reopen the project with the editor open.
  - Expected: waveform cleared, "drop a sample" hint shown, label reads "Missing: <name>".
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D5 Late-opened editor shows waveform**
  - Steps: load a sample, close the editor window, reopen it.
  - Expected: the current waveform is shown immediately.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D6 Rate change redelivers peaks**
  - Steps: with a sample loaded, change the project/audio device sample rate (e.g. 44.1k to 48k), wait for the reload.
  - Expected: waveform still shown and matches the sample; audio resumes.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D7 Editor open during state restore**
  - Steps: with the editor open, load another project state or preset containing a valid sample path.
  - Expected: view updates without a crash or stale waveform.
  - Result: [ ] Pass  [ ] Fail   Notes:

- [ ] **D8 Fixed window size in the host**
  - Steps: try to resize the plugin window in the DAW.
  - Expected: size does not change (or host shows no resize handle).
  - Result: [ ] Pass  [ ] Fail   Notes:
