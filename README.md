# MouseDrive

A Cyberpunk 2077 mod for steering with the mouse. The vehicle goes where you look, and holding a key lets you look around freely. A and D still work as usual.

Working title. Made for game version 2.5.

## Requirements

redscript, RED4ext, Codeware and Mod Settings. Strength follows the game's own steering sensitivity slider.

## Settings

In Mod Settings, under MouseDrive:

| Setting | Default | |
|---|---|---|
| Mouse steering | Always on | *Always on:* the mouse steers, and holding the free look key lets you look around. *Hold to steer:* the mouse only steers while the steering key is held |
| Free look key | Left mouse button | For Always on. Let go and the view returns to straight ahead |
| Steering key | Left mouse button | For Hold to steer |
| First-person sensitivity, cars | 60% | How hard a car turns when you look aside in first person |
| First-person sensitivity, motorcycles | 70% | The same for motorcycles |

While driving, the key to hold is shown in the game's own list of keys, next to Draw Weapon and Switch Camera. With a controller it isn't.

A and D always win over the mouse. With a weapon out, the mouse aims as usual.

## The game's camera auto-centering

The game turns the view back to the front after a while without mouse movement.

**If you drive in first person, turning that off is recommended.** Looking aside is what keeps the vehicle turning there, so a view that centers itself would straighten you out in the middle of a long curve. [No Camera Auto Centering](https://www.nexusmods.com/cyberpunk2077/mods/2169) by DJ_Kovrik does it. It isn't required.

In third person it matters much less. The game has its own setting for it: Settings, Controls, Vehicle, Camera Auto Reset Time.

MouseDrive doesn't depend on auto-centering, on or off. After free look it turns the view back by itself, through the cameras' own input. MouseDrive was developed with that mod installed, and hasn't been tested in the game without it.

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

### First person works like a stick

In third person the view stays put while the vehicle turns, so the vehicle arrives where you look. In first person the view turns along with the vehicle (measured in the game with 0.5). Looking aside is therefore a turn that lasts until you look ahead again. The first-person setting scales how far aside counts, in `aim`.

### Always on

`engage` decides when the mouse may take over. After free look the view is brought back first, so letting go never makes the vehicle swerve. After A or D, a menu, a weapon or standing still, it takes over at once unless the view is more than 20 degrees aside. If the view can't be brought back, steering waits until the player looks ahead.

The view is turned through two hooks, both found by their RED4ext address hash:

- **Third person** (`2468354322`): the camera adds its yaw input at `+0x350`, in degrees, to its yaw at `+0x404`.
- **First person** (`2531201123`): `FPPCameraComponent::Rotate`, whose second number is the yaw change.

`view_learn` measures which way and how far each view answers, from the player's own looking around.

### The key hint

`KeyHint.reds` adds a row to the game's list with an action the game already has a picture for (`mouse_left`), finds that row in the HUD through Codeware, and gives it the picture of the chosen key. Three things to know:

- The list isn't there yet right after loading a save. `InitializedInputHintManagerList` says when it is.
- A row gets one picture for each button bound to its action, so the action must have exactly one.
- The action has to be cleared before `SetInputKey`, or the game keeps drawing the action's own key.

### Motorcycles

Motorcycles use `bike_steer`, with `BIKE_TIME` and `BIKE_PREDICT`. `sim/bike.c` is the model they were tuned on. The steering input answers almost in proportion there (about 45 degrees per second at full steering), so no wheel angle is needed. The game leans the bike by itself:

- Target lean = input curve x speed curve x the bike's maximum lean, straight from the steering input.
- Roll speed = a PID on the lean error x the bike's tilt speed.
- Both are in the bike's physics object: the PID gains at `+0xE04`, the tilt speeds at `+0xE58` and the current lean at `+0xE28`. The mod only reads them, for the log.

## Good to know

- The mod writes `MouseDrive.log`, `drive-log.csv` and `view.txt` to `red4ext/plugins/MouseDrive`. The CSV is a recording of the drive, useful for tuning.
- The game never runs a `DelayCallbackNextFrame` requested inside another callback. Use `DelayCallback` there.
- The wheel angle inside the game is mirrored: left is positive.
- Field offsets in `plugin.cpp` are for game 2.5 (3.0.88.46235). Check them before supporting another version.

## Status

- **Cars and motorcycles:** done in third person, tested in the game with 0.5.
- **First person:** done, tested in the game with 0.6.
- **Always on and free look:** done, tested in the game with 0.7.
- **Key hint:** new in 0.8, reworked in 0.9 after its first look in the real game.

## New version

Update the version number in `src/plugin.cpp` (three places) and the two `.reds` files, then commit and tag it (`git tag -a v0.5 -m "MouseDrive 0.5"`).

## License

MIT, see [LICENSE](LICENSE). Parts of this mod build on other MIT projects, and their licenses are in `mod/red4ext/plugins/MouseDrive/LICENSES.txt`.
