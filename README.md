# Syscall Orchestra — Turning a Running Program into Music

A real-time Linux operating system project that traces target execution, decodes its system calls via `ptrace`, and transforms them into musical notes in real time.

---

## How It Works

1. **Process Launching**: The main binary forks a child process. The child sets up `ptrace(PTRACE_TRACEME)` and executes the target program via `execve()`.
2. **Ptrace State Machine**: The parent catches the child at every system call entry and exit using `ptrace(PTRACE_SYSCALL)`.
3. **Register Retrieval**: Using `ptrace(PTRACE_GETREGS)`, the x86-64 CPU registers are read to obtain the syscall number (`orig_rax`), arguments, and return values (`rax`).
4. **Syscall Decoding**: The syscall number is mapped against an x86-64 lookup table. Call arguments are parsed and converted into readable signatures.
5. **Real-time Audio Engine**: Events are dispatched to a thread-safe lock-free queue. A background audio worker thread pops events, limits sound rates (to prevent trace slowdown), and plays procedural synthesized 16-bit PCM waveforms through the soundcard.

---

## Architectural Layout

```
Target Program -> fork() & execve()
                      ↓
         ptrace(PTRACE_SYSCALL) loop
                      ↓
             waitpid() states
                      ↓
        ptrace(PTRACE_GETREGS) registry
                      ↓
               Syscall Decoder
                      ↓
             Event Queue (Thread-Safe)
                      ↓
             Sound Engine (Synth)
                      ↓
         Audio Device (ALSA) / fallback aplay
```

---

## Requirements

- **Operating System**: Linux (Ubuntu 20.04/22.04+ or compatible distribution).
- **Architecture**: x86-64 (register names and decoding are optimized for x86_64).
- **Libraries**: `libasound2-dev` (ALSA developer files) and `alsa-utils` (for fallback audio utility `aplay`).

---

## Installation & Setup

Install compiler, build tools, and ALSA audio libraries:

### On Ubuntu/Debian:
```bash
sudo apt-get update
sudo apt-get install -y build-essential libasound2-dev alsa-utils pkg-config
```

Alternatively, run our automated environment setup script:
```bash
sudo ./scripts/setup.sh
```

---

## Build Instructions

Compile the main executable and all target binaries:

```bash
# Build everything
make

# Build only main tracer binary
make syscall_orchestra

# Build only target programs
make targets

# Clean all build objects
make clean
```

---

## Run & Demo

### 1. File Activity Demo
Runs a target performing file open, read, write, seek, and close operations:
```bash
./syscall_orchestra ./targets/file_activity
```

### 2. Process Activity Demo
Runs a target creating child processes and running `/bin/true`:
```bash
./syscall_orchestra ./targets/process_activity
```

### 3. Mixed Activity Demo
Runs a complex target doing file I/O, process creations, and memory mapping:
```bash
./syscall_orchestra ./targets/mixed_activity
```

### 4. Running Without Audio
Run without launching the sound engine or opening audio output (highly useful for remote SSH connections or servers):
```bash
./syscall_orchestra --no-audio ./targets/mixed_activity
```

### 5. Advanced Flags
- `--verbose`: Shows entry and exit details for every system call.
- `--debug`: Peeks at instructions using `PTRACE_PEEKTEXT` at each stop.
- `--quiet`: Hides live logs, showing the final statistics table only.
- `--intro FILE`: Plays your own music file before tracing starts (see below).
- `--outro FILE`: Plays your own music file after tracing ends (see below).
- `--music-secs N`: Cuts intro/outro music off after N seconds (default: plays the whole file).

### 6. Your Own Intro & Outro Music
A whole song can't be mapped onto syscalls one-to-one (a program makes hundreds of
syscalls per second, while each note lasts 40-160 ms and the engine plays at most ~40
notes/sec), so the live tones stay short and your own music frames the performance:

```bash
./syscall_orchestra --intro music/intro.wav --outro music/outro.wav ./targets/mixed_activity
```
Order of events: **intro music -> live syscall tones + trace -> summary table -> outro music**.

- **Use WAV where possible** (works with `paplay`/`aplay` with nothing extra installed).
  MP3/OGG/FLAC work too if `ffmpeg` (ffplay) or `mpg123` is installed.
- Long song? Trim it: `ffmpeg -i song.mp3 -t 10 -af "afade=t=out:st=8:d=2" music/intro.wav`
  or just pass `--music-secs 10`.
- `Ctrl+C` during the intro quits before tracing; `Ctrl+C` during tracing skips the outro.
- `--no-audio` disables intro/outro as well. A missing file or missing player only prints a
  warning; tracing still runs.
- The project ships with `music/intro.wav` (cartoon jump) and `music/outro.wav` (cat meow),
  trimmed and level-matched from the originals in `music/original/`. See `music/README.md`.

---

## Troubleshooting

### Ptrace permission issues
If you receive permission denied or tracing errors, Yama security settings on your Linux kernel might be restricting ptrace:
```bash
# Temporarily allow tracing of non-child processes
sudo sysctl -w kernel.yama.ptrace_scope=1
```
Or run the program with `sudo`:
```bash
sudo ./syscall_orchestra ./targets/file_activity
```

### WSL (Windows Subsystem for Linux) considerations
- Standard WSL1 does not support complete `ptrace` system call registers or the state machine. Use **WSL2** (which runs a full Linux kernel).
- Audio devices under WSL2 may require installing pulse/system audio configurations (`wslg` or `pulseaudio`). If audio output fails to initialize, the app automatically falls back to silent tracing, preventing crashes.

### Intro/outro music is silent (WSL2)
The tracer itself is fine - there is just no sound device reachable. On Windows 11 / recent WSL2
(WSLg), install the PulseAudio client tools and try again:
```bash
sudo apt install pulseaudio-utils ffmpeg
paplay music/intro.wav      # should play through your Windows speakers
```

### Audio is stuttering or delayed
Syscall Orchestra has built-in queue throttling and rate limiting. If the target runs thousands of calls rapidly, some audio notes are dropped (`Dropped` in final statistics) to preserve real-time visual output and prevent stuttering. Use `--no-audio` to test performance at pure speed.
