# 3D Importer

**Made by misterlope**  |  **Idea: coopertoodum**

Turn a 3D model from **Blender** into a real shape inside the Geometry Dash editor.

## How it works
1. In Blender, export your model as **.obj** (tick *Materials* to keep colors) and save it in Downloads.
2. In the editor, open the pause menu and tap **3D Import**, press **R**, pick your file, then **Import to Editor**.
3. The mod projects the model from the angle you choose, then builds it from:
   - a **dot** for every corner, each with its own **group ID**
   - a **gradient trigger** for every visible face (no limit)
   - optional **wireframe** lines so you can see the shape in the editor
   - **color triggers** and color channels made from your Blender materials, with simple lighting

Requires **Geometry Dash 2.2091** and **Geode 6**.

## Features
- Live preview with the real colors, plus size, yaw, pitch and perspective controls
- Auto-simplifies big models so they fit GD's 9999 group IDs
- **Blocks only** mode: rebuilds the model from plain blocks, no triggers needed
- **Test trigger** and **Learn keys** buttons to check the gradient numbers in your game
- Works on Windows and Android

## Credits
- Made by **misterlope**
- Idea by **coopertoodum**
- Thanks to coldsandgamer and toopter
