# Syscall-to-Sound Mapping Reference

This document outlines the musical design and mapping rules of **Syscall Orchestra**.

## Sound Mapping Design

System calls are divided into categories, and each category maps to a deterministic sound. The audio generator synthesizes the waveforms on-the-fly using procedural sound techniques:

| Syscall | Category | Pitch / Frequency | Waveform / Style | Musical Purpose |
| :--- | :--- | :--- | :--- | :--- |
| **read** | FILE | 130.81 Hz (C3) | Short sine note (70ms) | Low rhythmic tick for read activity |
| **write** | FILE | 783.99 Hz (G5) | Short sine note (70ms) | High-pitched click indicating write output |
| **open / openat** | FILE | E5 (659.25 Hz) + B5 (987.77 Hz) | Soft chime / dual sine chime (120ms) | Ringing notification of file opening |
| **close** | FILE | 523.25 Hz (C5) down to 261.63 Hz (C4) | Descending pitch sweep (90ms) | Blip indicating file resource release |
| **clone / fork / vfork**| PROCESS | C4 (261.63 Hz) + E4 (329.63 Hz) + G4 (392.00 Hz) | Major triad chord (140ms) | Warm chord for process duplication |
| **execve** | PROCESS | 150 Hz up to 900 Hz | Linear rising sweep (140ms) | Sweeping rise for loading a new binary |
| **exit / exit_group** | PROCESS | 220 Hz (A3) | Exponential decay note (160ms) | Fading-out chime indicating process death |
| **mmap / munmap / brk / mprotect** | MEMORY | 65.41 Hz (C2) | Triangle/saw low bass (100ms) | Low deep bass pulse indicating memory changes |
| **socket / connect / bind / listen** | NETWORK | 440 Hz (A4) | Pure sustained tone (120ms) | Clean steady beep signaling link activity |
| **sendto / recvfrom** | NETWORK | F4 (349.23 Hz) / G5 | Mid neutral blip (50ms) | Short blip for data transport |
| **Other / Unknown** | OTHER | 293.66 Hz (D4) | Short neutral square wave (40ms) | Generic beep for untracked calls |

---

## Sonic Signature of Target Workloads

Because target applications run different patterns of system calls, they create distinct, recognizable acoustic signatures:

### 1. `file_activity` (Acoustic rhythm)
- **Pattern**: A sequence of:
  `openat` (chime) -> `write` (high note) -> `read` (low note) -> `close` (descending blip).
- **Sound Profile**: Periodic, chime-heavy, rhythmic file transactions.

### 2. `process_activity` (Symphonic movements)
- **Pattern**: A series of:
  `clone` (chord) -> `execve` (rising sweep) -> `wait4` (neutral blip) -> `exit` (fade-out).
- **Sound Profile**: Sudden chords followed by rapid sweep sweeps and ending in long decays.

### 3. `network_activity` (Sustained tones)
- **Pattern**:
  `socket` (tone) -> `bind` (tone) -> `listen` (tone) -> `sendto` (blip) -> `close` (descending blip).
- **Sound Profile**: Electronic, steady beeping tones broken up by rapid data transfer blips.

### 4. `mixed_activity` (Complex orchestra)
- **Pattern**:
  `mmap` (low bass) -> `open` (chime) -> `write` (high note) -> `fork` (chord) -> `munmap` (low bass).
- **Sound Profile**: A rich mix of deep bass pulses, chimes, high ticks, and process chords.
