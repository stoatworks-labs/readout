# readout

A CMOS rolling shutter as an FFGL **effect** for Resolume Arena/Avenue, and an OpenFX
plugin for Resolve/Vegas/Nuke/Natron that renders the same model on the CPU. C++/GLSL,
CMake MODULE → universal `.bundle` (macOS) + Windows `.dll`, and `Readout.ofx.bundle`
for macOS, Windows and Linux. MIT.

Read `AGENTS.md` before changing the sample window, the ring or the flash schedule.

## Commands (CMake)
- Configure: `cmake -B build -DCMAKE_BUILD_TYPE=Release`
- Fast dev build: add `-DCMAKE_OSX_ARCHITECTURES=arm64`
- Universal (what ships): `cmake -B build-universal -DCMAKE_BUILD_TYPE=Release`
- Build: `cmake --build build --parallel`
- Install into Arena: `cmake --install build` — **not run from a session**, it writes
  into `~/Documents/Resolume Arena/Extra Effects`
- OpenFX: built by default into `build/Readout.ofx.bundle`; `-DBUILD_OFX=OFF` skips it,
  `-DREADOUT_BUILD_FFGL=OFF` builds it alone (no FFGL SDK, no GLEW — the Linux job).
  It is never installed by CMake: `/Library/OFX/Plugins` is root-owned. Do not copy
  it there from a session either.
- Load and render it without a host:
  `../resolume-ofx-bridge/build/ofxprobe --dir build --render com.stoatworks.readout --size 640x360 --set mains=1 --out /tmp/o.bmp`
  — `--dir` ADDS a scan path and `/Library/OFX/Plugins` is scanned too; the first
  bundle with the identifier wins, so check `--json`'s `bundlePath`. Stock ofxprobe
  renders one still frame at t = 0, so at the defaults the output is the input.
- x64 Windows DLL: cross-compiled in the Parallels guest — `cmake -A x64`, MSVC 2022
  Build Tools, vcpkg triplet `x64-windows-static-md`. 374,272 B, exports `plugMain`.
  On win-lab, Arena must be started through the session-1 wrapper `C:\arena-lab\s1.ps1`
  (`AGENTS.md`); an ssh session there has no desktop.
- Render a frame offline: `./build/rotest --out /tmp/f.png --size 1920x1080`
- Set anything by name: `--set "Readout Time=0.9" --set "Mains=1"`
- List parameters, kinds, defaults and ranges: `./build/rotest --list`
- Other sources: `--source bar --speed 24`, `--source flat`
- Fire a flash 0.5 s in: `--fire 0.5`; feed a synthetic spectrum: `--audio 0.8`
- Footage through the real shaders — **`--pipe`**, raw RGBA frames in, raw RGBA frames
  out, with `--width`/`--height` (or `--size WxH`) and an optional `--script` of timed
  `frame Name Value` cues:
  `ffmpeg … -f rawvideo -pix_fmt rgba - | ./build/rotest --pipe --size 1920x1080 [--script cues.txt] | ffmpeg …`

## Commands (browser demo)
- Lives in `demo/`, served at <https://readout-demo.stoatworks-labs.com> by the Worker
  in `wrangler.toml`. No build step — what is committed is what is served.
- Run it locally: `python3 -m http.server 8795 --directory demo`
- Deploy: `.github/workflows/deploy.yml` ships it on every push to main that touches
  more than docs (before 2026-09-22 it was `cf-run npx wrangler deploy` from the repo
  root, by hand), then verify **by content**:
  `curl -s 'https://readout-demo.stoatworks-labs.com/?cb=1' | grep -o '<title>[^<]*'`
- Re-vendor the shared kit: `~/Projects/infrastructure/stoatworks-backend/resolume-demo/sync.sh readout`
  — naming the repo is required, its `repos` array does not list this one.
- The demo's shader copies must match `source/Shaders.cpp` character for character:
  `python3 demo/tools/check_shaders.py` (also run by `tools/verify.sh`).

## Verify
- Everything: `tools/verify.sh` (fresh universal build + every check + the sweep)
- A bar moving at v leans by v: `./build/rotest --skew`
- A flash bands `(E + L) / T_read` of the frame: `./build/rotest --band`
- Mains bands sit `T_light / T_read` apart: `./build/rotest --flicker`
- Global on returns the input bit-exactly: `./build/rotest --global`
- A shake at f wobbles at `1/f / T_read`: `./build/rotest --jello`
- The OpenFX build's CPU readout matches the GPU frame for frame: `./build/rotest --mirror`
- The audio follower releases by time, not by draw: `./build/rotest --release`
- A new ring depth keeps the history, and jitter does not reallocate it: `./build/rotest --depth`
- A jump in the host's clock is not a frame period: `./build/rotest --jump`
- Every draw hands the host's GL state back: `./build/rotest --glstate`
- A constructor takes microseconds and makes no folder: `./build/rotest --construct`
  (run it alone or first; it times the first construction in the process)
- Draw every frame N times at the same host time, as Resolume does: `--repeat N`
  (`./build/rotest --skew --repeat 3`); move each frame's time by up to MS either way:
  `--jitter MS`
- `verify.sh`'s physics step runs those eleven (global skew band flicker jello mirror
  release depth jump glstate construct), each with `READOUT_LOG_DIR` pointed at a fresh
  folder with a quote in its name; its "repeat" step runs `--skew` and `--mirror` at
  `--repeat 3` and checks six configurations render byte-identical drawn once and
  three times a frame
- Stricter than Resolve's Fusion page: `OFXHOST=<a test host with --quirks fusion> tools/verify.sh`
  — the step skips when no such host is found (the bridge's stock ofxprobe has none)
- No dead controls: `python3 tools/sweep.py` (`--size WxH`, `--jobs N`)
- Render cost: `./build/rotest --bench`
- What a host sees: `../oxbow/build/oxbow probe build-universal/Readout.bundle`

## Notes
- **Every pixel is a sample time.** `Sensor.cpp` converts controls into the shader's
  units and reduces phases, into one `sensor::Uniforms`; the sample window and
  everything evaluated at it live in `kReadoutShader`. A wrong band is a GLSL fix.
- **The readout shader exists twice**: `kReadoutShader`, and `sensor::readoutPixel` in
  `Sensor.h` for the OpenFX build (`//= mirrored`). Edit both; `rotest --mirror` fails
  if they drift. Nothing in `Sensor.*` or `Controls.*` may include the FFGL SDK or GL —
  the Linux OpenFX build has no GL loader.
- **OpenFX identity is permanent**: `com.stoatworks.readout`, label `Readout`, grouping
  `Stoatworks`, bundle `com.stoatworks.readout.ofx`, and the parameter script names in
  `ReadoutOFX.cpp`. The ring there is temporal clip access, `t` back to
  `t - sensor::oldestAge`, never more than 16 frames. No audio, Beat, Bar, Onset or
  Fire button; Trigger is Off/Once/Interval anchored at Fire At (seconds).
- **Never read a host property unguarded in `ReadoutOFX.cpp`.** Resolve's Fusion page
  has no frame rate on its clips, only on the effect (the Support library throws on the
  clips' read, the render fails). `frameRate()` tries the output clip, the source clip,
  then the effect, and falls back to 24 only where a host reports none; `clipStart()`
  treats a zero-length range as unknown.
- **Time in the shader is `tau`: seconds BEFORE this frame's timestamp**, never
  absolute. Resolume's clock has been seen at 499,217 s, where a float resolves to
  0.03 s — three whole readouts. Phases are reduced into 0..2π on the CPU, in double.
- **The ring is one `GL_TEXTURE_2D_ARRAY`**, not N textures: GLSL 4.10 indexes a
  sampler array only with a dynamically uniform expression, and a per-pixel frame age
  is not one. `Ring.cpp`.
- **The frame period is measured from the host's own deltas**, not assumed. It is what
  turns milliseconds of readout into frames of ring; assume 60 and every skew is wrong
  at 50. A step longer than `kMaxFrameDelta` (0.25 s) is a stall, not a period, and is
  not averaged in.
- **Resolume draws each instant two or three times** (preview, output, thumbnails)
  with the same `SetTime`. A draw whose host time has not moved is a repeat: it reads
  out the ring it has and advances nothing (ring, frame period, audio follower, flash
  schedule). More than `kMaxRepeats` (8) in a row is a stopped clock and counts as
  frames again. Before 0.2.1 every draw was a frame, and a one-frame readout showed no
  skew at all in Resolume.
- **The ring grows at once and shrinks only after 60 new frames** that did not need
  the depth, and a new depth at the same size keeps the frames it holds (`Ring::Ensure`
  copies them across). Only a new picture size empties it.
- **A constructor must take microseconds**: Arena 7.29 deinitialises one instance on
  another thread while it constructs the next. No `diag::init()`, no shell and no disk
  work there; the log is opened in `InitGL`. The one exception is the preset
  installer below, which runs once per process at Arena's plugin scan.
- **`FFGLShader::Set` has no array overload.** `ShakeHz`, `ShakePhase`, `ShakeAmp`,
  `FlashPulse` and `FlashRGB` go through `glUniform*fv` directly.
- **Parameter names must be unique** — `--set` and the sweep find them by name.
- `SetParamInfo` clamps a STANDARD default into 0..1 before `SetParamRange` can widen
  it, so every ranged control is 0..1 and `Controls.cpp` holds the units. Every mapping
  has an inverse, so the harness can ask for exactly one frame of readout.
- Override `SetTextParameter` to return FF_SUCCESS for the About block, or no host can
  instantiate the plugin at all.
- `readout_core` is an OBJECT library, not STATIC — the plugin registers itself from a
  file-scope constructor nothing references by name. `readout_model` (Controls,
  Sensor — no GL) is a second OBJECT library and must be named on every final target:
  an OBJECT library's objects do not travel through another one.
- macOS build must be universal. Verify with `lipo`, never the build log.
- FFGL id is `RO01`, display name `SW Readout` (16 characters, the host's limit).

## Presets (Resolume's own menu)
- Six Arena-native presets, written on first load into
  `Documents/Resolume Arena/Presets/Video Effects/SW Readout/` (`Resolume Avenue` in
  Avenue) by `source/ArenaPresets.{h,cpp}`, under a ledger in
  `~/Library/Application Support/Stoatworks/arena-presets/RO01-arena.txt`
  (`%APPDATA%\Stoatworks\arena-presets\` on Windows). It replaces only a preset it wrote
  and nobody edited; a deleted one stays deleted; deleting the folder brings them all
  back; `STOATWORKS_ARENA_PRESETS=off` stops it writing anything. Nothing outside Arena
  and Avenue.
- `source/ArenaPresets.{h,cpp}` and `cmake/ArenaPresets.cmake` are **vendored** from
  `stoatworks-backend/resolume-presets`: fix the master and re-run its `sync.sh`, never
  the copy here.
- To change a preset: edit `presets/arena.json` (what it leaves alone is its `keep`
  list: Mix, Audio, Audio Drive, Audio Band, Opacity), then
  `python3 <stoatworks-backend>/resolume-presets/arena_presets.py build .` to regenerate
  `presets/arena/**.xml`, commit both, and **reconfigure** CMake: the XML is read at
  configure time. `presets/arena-schema.json` is Arena's own names and ranges, from the
  kit's `harvest`; do not hand-edit it.
- `tools/verify.sh`'s "Arena presets" step runs `arena_presets.py build . --check`
  (kit at `ARENA_PRESETS_KIT`, default
  `~/Projects/infrastructure/stoatworks-backend/resolume-presets/arena_presets.py`) and
  fails if the XML is stale. With no kit there it prints "skipped" and the XML is
  unchecked.
- In a running Arena, `arena_presets.py check <worktree>` lists the presets over REST
  and recalls each one. Keep preset names stable once shipped: the installer never
  deletes a preset a release drops.

## Not done yet
- **Arena 7.29 on macOS, 2026-11-28, v0.2.1**: instantiated on an Apple M4 Max on a local
  build, driven through Arena's REST API; all six presets listed and recalled exactly,
  and `tools/verify.sh` passed. On Windows, v0.2.1 loads, draws, stays up and recalls all 6 presets exactly in Resolume Arena 7.27.1 on software rendering. The fleet's gate sees every control it can test on its one still change the picture except three that can't show there: Opacity and Mix (at its defaults Readout leaves a still picture unchanged) and Trigger (a flash lasts a frame or two, and the gate grabs one frame). Earlier, it was registered, loaded and
  instantiated in Arena 7.27.1 on Windows on 2026-09-21, on Mesa llvmpipe, with the
  shaders compiling: no GPU, and nothing timed there. Everything numeric about the FFGL
  build is still measured offline on macOS, plus an `oxbow` load. Resolume's own audio
  has never reached it. No user guide.
- **Known, not fixed**: the ring is RGBA8, so a 16-bit or float composition is held at
  8 bits a channel; and on a semi-transparent pixel Mains (light above 1) and the flash
  can push colour above alpha, which is not valid premultiplied output.
- **The OpenFX build has been in one real host: Resolve 21.1's Fusion page on macOS.**
  The first build failed there (no frame rate on its clips); the fixed one renders there
  byte-identical to the test host at 24 fps (2026-10-04, frames 0–5, earlier frames
  fetched). Never on Resolve's Edit or Color page, never loaded in Vegas, Nuke or
  Natron; the Windows and Linux builds have never rendered in a host. Released from
  v0.2.0.
- The **project video** is up (`1dYEzeCZF1Y`). Its scripts live in
  `stoatworks-backend/video/projects/readout` and its footage is `rotest --pipe` on
  Resolume's demo clips — nothing in it was recorded off a screen, and nothing in it
  is evidence about Resolume either.
- The **browser demo** is live but it is a port, not evidence: WebGL2 rather than
  desktop GL 4.1, no audio path at all, and Trigger's Beat, Bar and Onset never fire
  there. `AGENTS.md` records every decision behind it.
- `ATTRIBUTIONS.md` is still a provisional hand copy — `sync-attributions.py` does not
  know this repo. `source/StoatworksAbout.h` is generated by `sync-about.py` now, with
  `guide=""`; do not hand-edit it.

## Diagnostics

`source/Diag.{h,cpp}` — log file only, no crash handler (this runs inside Resolume).

    ~/Library/Logs/readout/readout.YYYY-MM-DD.log        (macOS)
    %LOCALAPPDATA%\readout\logs\readout.YYYY-MM-DD.log   (Windows)

`READOUT_LOG_DIR` overrides the folder. The first `diag::init()` in a process makes it
(with `mkdir(2)`, not a shell) and writes `plugin loaded build=<stamp>`. That is
`InitGL`, not the constructor, since 0.2.1, except in Resolume when the preset
installer has something to log: its one line comes from the first constructor and opens
the log early.
