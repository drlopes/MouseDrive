# MouseDrive

A Cyberpunk 2077 mod for steering with the mouse. Hold the left mouse button and the car turns toward where you look. A and D still work as usual.

Working title. Made for game version 2.5.

## Requirements

redscript, RED4ext, Codeware and Mod Settings. The key can be changed in Mod Settings. Strength follows the game's own steering sensitivity slider.

## Build

On Linux or WSL, with mingw-w64 (GCC 13 or newer), patch and zip installed:

```
git clone --recurse-submodules https://github.com/drlopes/MouseDrive
cd MouseDrive
./build.sh
```

This writes `dist/MouseDrive-<version>.zip`, ready to install with Vortex.

`./test.sh` also needs 64-bit Wine. It drives the real plugin code with a simulated car and camera, then rehearses its startup. `sim/real.c` is the model used to tune the steering, based on a recorded drive.

## Layout

| Path | What it is |
|---|---|
| `src/look.h` | The steering math. Start here to change how it feels |
| `src/plugin.cpp` | RED4ext plugin: hooks the vehicle input and measures the car and camera |
| `mod/` | Game script and licenses, laid out as in the game folder |
| `deps/` | RED4ext SDK (submodule), and what it needs to compile with mingw |

## How it steers

1. The script sends the plugin the car's heading, where the camera points, and the mouse movement.
2. `look_steer` works out how fast the car must turn to face that way within `TURN_TIME`, looking `PREDICT` seconds ahead so it doesn't swing past.
3. It turns that into a wheel angle. The game's cars turn far less than their wheels suggest, so `slip_learn` measures how much each car loses while you drive.
4. While steering, the game's gradual wheel movement is sped up. The game's own steering limits stay in place.

Lower `TURN_TIME` is sharper. Too low and the car weaves at speed.

## Good to know

- The mod writes `MouseDrive.log`, `drive-log.csv` and `camera.txt` to `red4ext/plugins/MouseDrive`. The CSV is a recording of the drive, useful for tuning.
- The game never runs a `DelayCallbackNextFrame` requested inside another callback. Use `DelayCallback` there.
- The wheel angle inside the game is mirrored: left is positive.
- Field offsets in `plugin.cpp` are for game 2.5 (3.0.88.46235). Check them before supporting another version.

## Status

- **Cars:** 0.4 is waiting for its first drive in the real game.
- **Motorcycles:** a simpler version of the steering, not tuned yet.
- **First person:** the camera still has to be measured in the real game.

## New version

Update the version number in `src/plugin.cpp` (three places) and `MouseDrive.reds`, then commit and tag it (`git tag -a v0.5 -m "MouseDrive 0.5"`).

## License

MIT, see [LICENSE](LICENSE). Parts of this mod build on other MIT projects, and their licenses are in `mod/red4ext/plugins/MouseDrive/LICENSES.txt`.
