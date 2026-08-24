"""Build a compact articulated preview mesh from Paw's canonical L1-W STL assets.

Run with Blender, for example:
    blender --background --python tools/export_paw_mobile_mesh.py
"""

import os
import struct
import xml.etree.ElementTree as ET

import bpy
from mathutils import Euler, Matrix, Vector


PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
PAW_ROOT = os.path.abspath(os.path.join(PROJECT_ROOT, "..", "Paw"))
URDF_PATH = os.path.join(PAW_ROOT, "L1-W", "urdf", "xg_wheel_su.urdf")
MESH_DIR = os.path.join(PAW_ROOT, "L1-W", "meshes")
OUTPUT_PATH = os.path.join(
    PROJECT_ROOT,
    "src",
    "duojin_l1w_android_remote",
    "qml",
    "assets",
    "l1w",
    "paw_l1w_mobile.pmesh",
)


def vec3(text, default=(0.0, 0.0, 0.0)):
    if not text:
        return Vector(default)
    return Vector(float(value) for value in text.split())


def origin_matrix(element):
    origin = element.find("origin")
    if origin is None:
        return Matrix.Identity(4)
    rotation = Euler(tuple(vec3(origin.get("rpy"))), "XYZ").to_matrix().to_4x4()
    rotation.translation = vec3(origin.get("xyz"))
    return rotation


def triangle_budget(link_name):
    if link_name == "BASE_LINK":
        return 520
    if link_name == "SSZ_UPER_LINK":
        return 680
    if "LIDAR" in link_name:
        return 180
    if "RTK" in link_name:
        return 100
    if "FOOT" in link_name:
        return 110
    if "KNEE" in link_name:
        return 115
    if "ABAD" in link_name:
        return 90
    return 75


def import_visual(link_name, visual, visual_index):
    mesh = visual.find("geometry/mesh")
    if mesh is None or not mesh.get("filename"):
        return None
    source_path = os.path.join(MESH_DIR, os.path.basename(mesh.get("filename")))
    if not os.path.isfile(source_path):
        raise FileNotFoundError(source_path)

    before = set(bpy.context.scene.objects)
    bpy.ops.wm.stl_import(filepath=source_path)
    objects = [
        item
        for item in set(bpy.context.scene.objects) - before
        if item.type == "MESH"
    ]
    if len(objects) != 1:
        raise RuntimeError(f"Expected one STL object from {source_path}, got {len(objects)}")
    obj = objects[0]
    obj.name = f"{link_name}_{visual_index}"
    obj.data.transform(origin_matrix(visual))

    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    current = max(1, len(obj.data.polygons))
    target = triangle_budget(link_name)
    # CAD exports contain thousands of tiny disconnected panels which collapse
    # decimation must otherwise preserve. A moderate voxel modifier retains the
    # external Paw silhouette and turns those panels into one mobile-safe shell.
    if current > target * 8:
        remesh = obj.modifiers.new("MobileVoxelShell", "REMESH")
        remesh.mode = "VOXEL"
        remesh.voxel_size = max(obj.dimensions) / (
            56 if link_name == "SSZ_UPER_LINK" else 42
        )
        remesh.adaptivity = 0.18
        remesh.use_remove_disconnected = False
        remesh.use_smooth_shade = False
        bpy.ops.object.modifier_apply(modifier=remesh.name)
        current = max(1, len(obj.data.polygons))
    if current > target:
        modifier = obj.modifiers.new("MobileDecimate", "DECIMATE")
        modifier.decimate_type = "COLLAPSE"
        modifier.ratio = max(0.001, target / current)
        modifier.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    triangulate = obj.modifiers.new("MobileTriangulate", "TRIANGULATE")
    bpy.ops.object.modifier_apply(modifier=triangulate.name)

    color_element = visual.find("material/color")
    rgba = (0.62, 0.60, 0.53, 1.0)
    if color_element is not None:
        rgba = tuple(float(value) for value in color_element.get("rgba").split())
    color = tuple(max(0, min(255, round(value * 255))) for value in rgba)

    vertices = [tuple(vertex.co) for vertex in obj.data.vertices]
    triangles = [tuple(polygon.vertices) for polygon in obj.data.polygons]
    return obj.name, color, vertices, triangles


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    robot = ET.parse(URDF_PATH).getroot()
    parts = []
    for link in robot.findall("link"):
        link_name = link.get("name")
        for visual_index, visual in enumerate(link.findall("visual")):
            part = import_visual(link_name, visual, visual_index)
            if part:
                parts.append(part)

    os.makedirs(os.path.dirname(OUTPUT_PATH), exist_ok=True)
    with open(OUTPUT_PATH, "wb") as stream:
        stream.write(b"PAWMESH1")
        stream.write(struct.pack("<I", len(parts)))
        for name, color, vertices, triangles in parts:
            encoded_name = name.encode("utf-8")
            stream.write(struct.pack("<H", len(encoded_name)))
            stream.write(encoded_name)
            stream.write(struct.pack("<4BII", *color, len(vertices), len(triangles)))
            for vertex in vertices:
                stream.write(struct.pack("<3f", *vertex))
            for triangle in triangles:
                stream.write(struct.pack("<3I", *triangle))

    print(f"PAW_MOBILE_MESH={OUTPUT_PATH}")
    print(f"PAW_MOBILE_PARTS={len(parts)}")
    print(f"PAW_MOBILE_VERTICES={sum(len(part[2]) for part in parts)}")
    print(f"PAW_MOBILE_TRIANGLES={sum(len(part[3]) for part in parts)}")


if __name__ == "__main__":
    main()
