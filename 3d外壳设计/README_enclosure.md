# Smart Tray Enclosure Design

This folder contains a parameterized OpenSCAD enclosure for the smart tray
prototype.

## Files

- `smart_tray_enclosure.scad`: parametric CAD source.

## Given module dimensions

- Weighing/HX711 assembly: `116.08 x 98.35 x 24.10 mm`
- Screen + buttons module: `44.40 x 27.40 mm`
- Camera module face: `70.20 x 19.20 mm`
- Heat-set inserts: `M3 x 4 x 4`

## Design layout

- Left/center bay: weighing module opening defaults to the measured
  `116.08 x 98.35 mm` size.
- Right/front bay: one rectangular screen/button opening.
- Rear support: vertical camera post mounted to the lid with M3 screws.
- Camera holder: top cradle for the `70.2 x 19.2 mm` camera module. The black
  component side is oriented upward in the assembly preview.
- Main case: bottom tub plus top lid. Six M3 insert points fasten the lid.

The top cutouts are no longer automatically oversized. If a printer produces
undersized holes, tune `load_clearance` or `screen_clearance` in the SCAD file
after printing a small fit test. The weighing structure still must not rub or
touch the measured load path, or the reading will drift.

## Heat-set insert assumptions

The OpenSCAD defaults are:

- Insert pilot hole diameter: `4.05 mm`
- Insert hole depth: `4.40 mm`
- Boss outside diameter: `8.00 mm`
- Lid screw clearance: `3.30 mm`

Print one small insert test coupon before printing the full case. If inserts are
loose, reduce `insert_hole_d` to `3.85-3.95`. If they split bosses, increase to
`4.10`.

## Export STL

Open `smart_tray_enclosure.scad` in OpenSCAD, then change `part` at the top or
use command-line defines:

```sh
openscad -o bottom_case.stl -D 'part="bottom_case"' smart_tray_enclosure.scad
openscad -o top_lid.stl -D 'part="top_lid"' smart_tray_enclosure.scad
openscad -o screen_clamp.stl -D 'part="screen_clamp"' smart_tray_enclosure.scad
openscad -o camera_post.stl -D 'part="camera_post"' smart_tray_enclosure.scad
openscad -o camera_cradle.stl -D 'part="camera_cradle"' smart_tray_enclosure.scad
```

Use `part="assembly"` for preview only.

## Suggested print setup

- Material: PETG preferred, PLA acceptable for indoor prototypes.
- Layer height: `0.20 mm`
- Wall/perimeters: `3+`
- Top/bottom layers: `4+`
- Infill: `20-35%`
- Camera post infill: `35-45%`
- Supports: normally not needed for these parts.

Recommended print orientation:

- `bottom_case`: open side up.
- `top_lid`: top surface on bed if you want a cleaner underside; top surface up
  if you want a cleaner visible face.
- `screen_clamp`: flat.
- `camera_post`: foot on bed.
- `camera_cradle`: flat base on bed, lips upward.

## Assembly order

1. Heat-set six inserts into the bottom case lid bosses.
2. Heat-set two inserts into the camera post foot from the bottom.
3. Heat-set two inserts into the camera post top face for the camera cradle.
4. Heat-set two inserts into the underside screen bosses on the top lid.
5. Place the weighing module in the bay and verify it does not contact the lid
   opening.
6. Mount the screen/button module through the rectangular opening and retain it
   with `screen_clamp`.
7. Screw the camera post to the lid from underneath.
8. Attach the camera cradle to the camera post.
9. Fasten the lid to the bottom case.

## Parameters to verify before final print

- Actual screen module thickness and bezel needs.
- Actual weighing assembly cable exit position.
- Whether the camera needs a fixed tilt later. The current holder places the
  camera module flat on top of the post with the black component side upward.
