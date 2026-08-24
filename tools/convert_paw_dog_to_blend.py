import os
import xml.etree.ElementTree as ET
from math import radians

import bpy
from mathutils import Euler, Matrix, Vector


PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
URDF_PATH = "/home/th1rt3en/dev/forge/Paw/generated/paw_isaac/dog_for_isaac.urdf"
MESH_DIR = "/home/th1rt3en/dev/forge/Paw/L1-W/meshes"
OUTPUT_PATH = os.path.join(PROJECT_ROOT, "dog_robot_from_paw.blend")


def vec3(text, default=(0.0, 0.0, 0.0)):
    if not text:
        return Vector(default)
    return Vector(float(x) for x in text.split())


def origin_matrix(element):
    origin = element.find("origin")
    if origin is None:
        return Matrix.Identity(4)
    xyz = vec3(origin.get("xyz"))
    rpy = vec3(origin.get("rpy"))
    rotation = Euler(tuple(rpy), "XYZ").to_matrix().to_4x4()
    rotation.translation = xyz
    return rotation


def material_for(name, rgba):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    return mat


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    root = bpy.data.collections.new("PAW Dog Robot")
    bpy.context.scene.collection.children.link(root)

    tree = ET.parse(URDF_PATH)
    robot = tree.getroot()
    links = {link.get("name"): link for link in robot.findall("link")}
    joints = {}
    children = set()
    for joint in robot.findall("joint"):
        parent = joint.find("parent").get("link")
        child = joint.find("child").get("link")
        joints[child] = (parent, origin_matrix(joint))
        children.add(child)

    roots = [name for name in links if name not in children]
    link_world = {}

    def world_transform(name):
        if name in link_world:
            return link_world[name]
        if name in joints:
            parent, joint_transform = joints[name]
            transform = world_transform(parent) @ joint_transform
        else:
            transform = Matrix.Identity(4)
        link_world[name] = transform
        return transform

    link_objects = {}
    imported = 0
    missing = []
    for name, link in links.items():
        link_collection = bpy.data.collections.new(name)
        root.children.link(link_collection)
        link_transform = world_transform(name)
        link_empty = bpy.data.objects.new(name, None)
        link_empty.empty_display_type = "PLAIN_AXES"
        link_empty.empty_display_size = 0.08
        link_collection.objects.link(link_empty)
        link_empty.matrix_world = link_transform
        link_objects[name] = link_empty

        visual = link.find("visual")
        if visual is None:
            continue
        mesh = visual.find("geometry/mesh")
        if mesh is None or not mesh.get("filename"):
            continue
        filename = os.path.basename(mesh.get("filename"))
        mesh_path = os.path.join(MESH_DIR, filename)
        if not os.path.isfile(mesh_path):
            missing.append(mesh_path)
            continue
        before = set(bpy.context.scene.objects)
        bpy.ops.wm.stl_import(filepath=mesh_path)
        new_objects = [obj for obj in set(bpy.context.scene.objects) - before if obj.type == "MESH"]
        visual_transform = link_transform @ origin_matrix(visual)
        color = visual.find("material/color")
        rgba = tuple(float(x) for x in color.get("rgba").split()) if color is not None else (0.62, 0.60, 0.53, 1.0)
        material = material_for("Dog Robot Material", rgba)
        for obj in new_objects:
            obj.name = f"{name}_visual"
            for collection in list(obj.users_collection):
                collection.objects.unlink(obj)
            link_collection.objects.link(obj)
            obj.parent = link_empty
            obj.matrix_world = visual_transform @ obj.matrix_world
            obj.data.materials.append(material)
            imported += 1

    # A small groundless presentation setup makes the file immediately inspectable.
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.length_unit = "METERS"
    if bpy.context.scene.world is None:
        bpy.context.scene.world = bpy.data.worlds.new("Dog Robot World")
    bpy.context.scene.world.color = (0.035, 0.035, 0.035)
    for obj in bpy.context.scene.objects:
        obj.select_set(False)
    for obj in link_objects.values():
        obj.select_set(True)
    bpy.context.view_layer.objects.active = link_objects[roots[0]] if roots else None
    bpy.ops.wm.save_as_mainfile(filepath=OUTPUT_PATH)
    print(f"PAW_DOG_BLEND_SAVED={OUTPUT_PATH}")
    print(f"PAW_DOG_LINKS={len(links)} PAW_DOG_MESHES={imported} PAW_DOG_MISSING={len(missing)}")
    for path in missing:
        print(f"PAW_DOG_MISSING_FILE={path}")


if __name__ == "__main__":
    main()
