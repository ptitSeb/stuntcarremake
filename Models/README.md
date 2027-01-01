# The hi-res picture's car and cockpit

`car.glb` and `cockpit.glb` are what the game loads, with `--renderer=hires`. Both cars use the same
model; the Super League's blue is made from the red as it loads. If a file is missing, the simple car
or the classic cockpit is drawn instead.

`src/` has what they are made from: a Python script for each, which builds the model in Blender, and
the Blender file it saves. To make them again, from this folder (`blender` is
`/Applications/Blender.app/Contents/MacOS/Blender` on macOS):

```sh
blender -b --factory-startup -P src/build_car.py
blender -b --factory-startup -P src/build_cockpit.py
python3 src/verify_glb.py && python3 src/verify_cockpit_glb.py
```

The scripts also render test pictures, into `previews/`. A model can be changed by hand in Blender
too, and exported as glTF Binary with +Y up and the custom properties. Running its script again
would undo that.

## What the game expects

In Blender: metres, +Z up, the front along -Y. In the game's units that is centimetres.

- **Objects** are found by name. In the car: `wheel_front` and `wheel_rear`, the right-hand wheels,
  each with its origin at its centre. In the cockpit, seen from the driver's eye at the origin:
  `cockpit_wheel`, `cockpit_arms`, `display` and `frame_top`, and the parts that turn about their own
  +Z: `steering_wheel`, `speed_needle`, `revs_needle` and `height_needle`. Everything else is drawn as
  one body.
- **Materials** say what a surface is by the start of their name: `paint`, `chrome`, `brushed`, `cast`,
  `tyre`, `carbon`, `padding`, `rubber`, `glow`, `visor`, `display`, `exhaust`, `frame_top` or `plain`.
  The detail on it is made in `shaders/model.frag`; there are no textures.
- **Empties** named `flame_1`, `flame_2` and so on are where the boost's flames come out, along their +Z.
