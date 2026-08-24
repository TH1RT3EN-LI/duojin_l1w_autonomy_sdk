"""Batch-decimate the L1W STL visual meshes inside Blender.

Run through import_l1w_model.sh. Blender owns this file; it is not intended to
be executed by the system Python interpreter.
"""

import argparse
import math
import sys
from pathlib import Path

import bpy


def parse_arguments() -> argparse.Namespace:
    arguments = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("source_dir", type=Path)
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("meshes", nargs="+")
    parser.add_argument("--target-faces", type=int, default=12000)
    return parser.parse_args(arguments)


def clear_scene() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)


def main() -> None:
    args = parse_arguments()
    args.output_dir.mkdir(parents=True, exist_ok=True)

    for mesh_name in args.meshes:
        clear_scene()
        source = args.source_dir / mesh_name
        output = args.output_dir / mesh_name
        if hasattr(bpy.ops.wm, "stl_import"):
            bpy.ops.wm.stl_import(filepath=str(source))
        else:
            bpy.ops.import_mesh.stl(filepath=str(source))
        mesh_object = bpy.context.selected_objects[0]
        face_count = len(mesh_object.data.polygons)

        if face_count > args.target_faces:
            modifier = mesh_object.modifiers.new(name="ConsoleDecimate", type="DECIMATE")
            modifier.ratio = max(0.01, args.target_faces / face_count)
            modifier.use_collapse_triangulate = True
            bpy.context.view_layer.objects.active = mesh_object
            bpy.ops.object.modifier_apply(modifier=modifier.name)

        bpy.ops.object.select_all(action="DESELECT")
        mesh_object.select_set(True)
        bpy.context.view_layer.objects.active = mesh_object
        if hasattr(bpy.ops.wm, "stl_export"):
            bpy.ops.wm.stl_export(
                filepath=str(output),
                export_selected_objects=True,
                ascii_format=False,
            )
        else:
            bpy.ops.export_mesh.stl(
                filepath=str(output),
                use_selection=True,
                ascii=False,
            )


if __name__ == "__main__":
    main()
