# 3D Importer (Geode mod)

Made by **misterlope**. Idea: **coopertoodum**.


Blender model -> Geometry Dash editor. Windows + Android.

## Which build do I install?
GitHub builds THREE versions on every push (Actions tab -> latest run -> Artifacts):

| Your game                    | Download this artifact | 
|------------------------------|------------------------|
| Geometry Dash **2.2081** (Geode 5.x) | **Mod for GD 2081** |
| Geometry Dash **2.2091** (Geode 6.0 or newer) | **Mod for GD 2091** (works on all Geode 6.x) |
| Geometry Dash **2.2091** with Geode **6.1+** | **Mod NEWEST** (same mod, built against the newest Geode) |

Each artifact is a .zip: **unzip it**, the real mod is the `.geode` inside. Same file for Windows and Android.
Installing the wrong one shows "not a valid Geode mod".

## Use it
1. Blender: File > Export > Wavefront (.obj), tick "Materials". Save to Downloads.
2. GD editor pause menu > **3D Import** > tap **R** > pick the file > **Import to Editor**.

## How it builds the model (gradient mode is the main mode)
- Every vertex becomes a **dot** with its own group ID.
- Every visible face becomes a **gradient trigger** (vertex mode) pointing at its corner dots. No limit on how many.
- Gradients are created far-to-near so nearer faces end up on top.
- **Wireframe** (on by default) adds thin lines so the shape is visible in the editor before you play.
- Faces fill in when you play the level from the left of the triggers.
- "Max objects" limits dots (and so group IDs, up to 9999); bigger models are auto-simplified to fit.
- Optional: turn on **Blocks only** to rebuild the model from plain blocks instead (no triggers needed).

## First time: check the gradient numbers (30 seconds)
GD's internal numbers for gradient triggers couldn't be confirmed, so tap **Test trigger** once.
It drops a tiny demo (4 dots + a gradient trigger). Play from the left of it: a red-to-blue square means
everything is right. If not, fix that trigger by hand, select it and tap **Learn keys**.

## Colors
Blender materials / vertex colors are read from the .obj/.mtl. No colors? Shading still gives a lit 3D look.
Colors use channels from "First color channel used" (default 600) upward; color triggers are placed left of the model.

## Learn keys
GD's internal numbers for gradient triggers can't be guessed safely. Place a gradient trigger by hand
(Vertex Mode ON, corners 1001/1002/1003/1004, colors = channels 701/702), select it, tap **Learn keys**.
The mod copies the real numbers from your game. Only needed for the gradient method.

## Files
Models are found in the mod's `models` folder, your Downloads folder, and an optional extra folder (mod settings).
