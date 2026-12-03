# GD 3D Importer (Geode mod)

Blender -> Geometry Dash editor. Each vertex becomes a dot with its own group ID; each face becomes a
vertex-mode Gradient trigger pointing at those groups.

## Use it
1. Blender: install `blender/export_gd3d.py` (Preferences > Add-ons > Install from Disk), select your mesh,
   File > Export > GD 3D (.gd3d). Keep "Max dots" low (default 200).
2. Copy the `.gd3d` into the mod's save folder under `models/`
   (Windows: `%LOCALAPPDATA%\GeometryDash\geode\mods\misterlope.gd3dimporter\models`;
   Android: `Android/media/com.geode.launcher/save/misterlope.gd3dimporter/models`).
   A `sample_cube.gd3d` is created automatically the first time you open the importer.
3. Editor pause menu > **3D Import**.

## Build
Push to GitHub; the Actions workflow builds Windows + Android32 + Android64 into one `.geode`.

## If something looks off
Open the mod's settings in Geode. The dot object ID and the gradient-trigger keys are editable there
(Dot object ID, Gradient vertex-mode key, and the four corner keys) so you can fix them without recompiling.

## Format
Plain text: `v x y z` per vertex, `f a b c [d]` per face, 0-based indices.

## Versions
Built for **Geode 6.x** and **Geometry Dash 2.2091**.
