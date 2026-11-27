# music/ - intro & outro sounds

Run the full demo (intro sound -> live syscall tones -> summary -> outro sound):

```bash
./syscall_orchestra --intro music/intro.wav --outro music/outro.wav ./targets/mixed_activity
```

| File | What it is |
|---|---|
| `intro.wav` | Cartoon jump sound (1.05 s). Plays before tracing starts. |
| `outro.wav` | Cat meow (0.74 s). Plays after the summary table. |
| `original/` | The untouched downloaded MP3s, kept so you can re-make the WAVs. |

## How the WAVs were made
Trailing/leading silence removed and both clips level-matched to a -3 dB peak
(the jump was much louder than the meow), then converted to 44.1 kHz 16-bit WAV:

```bash
ffmpeg -y -i original/dragon-studio-cartoon-jump-463196.mp3 -t 1.05 \
  -af "volume=-2.7dB,afade=t=out:st=0.95:d=0.1" -ar 44100 -ac 2 -c:a pcm_s16le intro.wav
ffmpeg -y -ss 0.12 -i original/sound_garage-cat-meow-8-fx-306184.mp3 \
  -af "volume=8dB" -ar 44100 -ac 2 -c:a pcm_s16le outro.wav
```

To use different sounds, just replace `intro.wav` / `outro.wav` (WAV is safest), or point
`--intro` / `--outro` at any other file. Add `--music-secs N` to cut a long clip short.

## No sound?
Test the player directly first - if this is silent, it's your audio setup, not the project:
```bash
paplay music/intro.wav     # or: aplay music/intro.wav
```
On WSL2: `sudo apt install pulseaudio-utils ffmpeg`.
