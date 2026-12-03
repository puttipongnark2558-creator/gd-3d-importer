bl_info = {
    "name": "GD 3D Importer Export (.gd3d)",
    "author": "misterlope",
    "version": (1, 0, 0),
    "blender": (3, 0, 0),
    "location": "File > Export > GD 3D (.gd3d)",
    "description": "Exports meshes for the Geometry Dash 3D Importer Geode mod",
    "category": "Import-Export",
}

import bpy
import bmesh
from bpy.props import BoolProperty, FloatProperty, IntProperty, StringProperty
from bpy_extras.io_utils import ExportHelper


def _decimate_to(context, bm, target):
    """Collapse-decimate a bmesh until it has <= target vertices."""
    if len(bm.verts) <= target:
        return bm
    me = bpy.data.meshes.new("gd3d_tmp")
    bm.to_mesh(me)
    ob = bpy.data.objects.new("gd3d_tmp", me)
    context.scene.collection.objects.link(ob)
    mod = ob.modifiers.new("gd3d_decimate", 'DECIMATE')
    mod.decimate_type = 'COLLAPSE'
    mod.use_collapse_triangulate = True

    ratio = target / len(bm.verts)
    result = None
    for _ in range(12):
        mod.ratio = max(0.001, min(1.0, ratio))
        context.view_layer.update()
        ev = ob.evaluated_get(context.evaluated_depsgraph_get())
        m2 = ev.to_mesh()
        n = len(m2.vertices)
        nb = bmesh.new()
        nb.from_mesh(m2)
        ev.to_mesh_clear()
        if result is not None:
            result.free()
        result = nb
        if n <= target:
            break
        ratio *= (target / max(n, 1)) * 0.95

    bpy.data.objects.remove(ob)
    bpy.data.meshes.remove(me)
    bm.free()
    return result


class EXPORT_OT_gd3d(bpy.types.Operator, ExportHelper):
    """Export meshes to the .gd3d format used by the GD 3D Importer mod"""
    bl_idname = "export_scene.gd3d"
    bl_label = "Export GD 3D (.gd3d)"
    filename_ext = ".gd3d"

    filter_glob: StringProperty(default="*.gd3d", options={'HIDDEN'})
    selected_only: BoolProperty(name="Selected only", default=True)
    apply_modifiers: BoolProperty(name="Apply modifiers", default=True)
    merge_dist: FloatProperty(name="Merge distance", default=0.001, min=0.0, soft_max=0.5)
    max_dots: IntProperty(
        name="Max dots", default=200, min=4, max=9000,
        description="Auto-decimate until the model has at most this many vertices "
                    "(every vertex becomes one GD object and one group ID)")
    join_quads: BoolProperty(
        name="Join triangles into quads", default=True,
        description="Fewer gradient triggers (one gradient = one quad)")

    def execute(self, context):
        objs = [o for o in (context.selected_objects if self.selected_only else context.scene.objects)
                if o.type == 'MESH']
        if not objs:
            self.report({'ERROR'}, "No mesh objects to export")
            return {'CANCELLED'}

        depsgraph = context.evaluated_depsgraph_get()
        bm = bmesh.new()
        for o in objs:
            src = o.evaluated_get(depsgraph) if self.apply_modifiers else o
            me = src.to_mesh()
            me.transform(o.matrix_world)
            bm.from_mesh(me)
            src.to_mesh_clear()

        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=self.merge_dist)
        big = [f for f in bm.faces if len(f.verts) > 4]
        if big:
            bmesh.ops.triangulate(bm, faces=big)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

        bm = _decimate_to(context, bm, self.max_dots)
        if self.join_quads:
            bmesh.ops.join_triangles(bm, faces=[f for f in bm.faces if len(f.verts) == 3],
                                     angle_face_threshold=0.6, angle_shape_threshold=0.7)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.verts.ensure_lookup_table()
        bm.verts.index_update()

        with open(self.filepath, "w", encoding="utf-8") as fh:
            fh.write("# GD 3D Importer model - exported from Blender\n")
            for v in bm.verts:
                # Blender Z-up -> GD Y-up (front of the model faces the viewer)
                fh.write("v %.5f %.5f %.5f\n" % (v.co.x, v.co.z, -v.co.y))
            for f in bm.faces:
                if len(f.verts) in (3, 4):
                    fh.write("f " + " ".join(str(v.index) for v in f.verts) + "\n")

        self.report({'INFO'}, "Exported %d dots, %d faces" % (len(bm.verts), len(bm.faces)))
        bm.free()
        return {'FINISHED'}


def _menu(self, context):
    self.layout.operator(EXPORT_OT_gd3d.bl_idname, text="GD 3D (.gd3d)")


def register():
    bpy.utils.register_class(EXPORT_OT_gd3d)
    bpy.types.TOPBAR_MT_file_export.append(_menu)


def unregister():
    bpy.types.TOPBAR_MT_file_export.remove(_menu)
    bpy.utils.unregister_class(EXPORT_OT_gd3d)


if __name__ == "__main__":
    register()
