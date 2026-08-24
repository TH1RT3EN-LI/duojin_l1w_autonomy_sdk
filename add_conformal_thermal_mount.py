import bpy
from math import radians
from mathutils import Vector
from mathutils.bvhtree import BVHTree

INPUT = "/home/th1rt3en/dev/forge/duojin_l1w_autonomy_sdk/dog_robot_from_paw.blend"
OUTPUT = "/home/th1rt3en/dev/forge/duojin_l1w_autonomy_sdk/dog_robot_with_conformal_thermal_mount.blend"


def make_mat(name, color, metallic=0.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1.0)
    m.metallic = metallic
    m.roughness = 0.35
    return m


def rounded_mask(x, y, xmin, xmax, ymin, ymax, radius):
    cx = min(max(x, xmin + radius), xmax - radius)
    cy = min(max(y, ymin + radius), ymax - radius)
    return (x - cx) ** 2 + (y - cy) ** 2 <= radius ** 2


def cut_cylinder(obj, location, radius, depth):
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=radius, depth=depth, location=location)
    cutter = bpy.context.object
    mod = obj.modifiers.new("Through hole", "BOOLEAN")
    mod.operation = "DIFFERENCE"
    mod.solver = "EXACT"
    mod.object = cutter
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)


def main():
    bpy.ops.wm.open_mainfile(filepath=INPUT)
    old = bpy.data.collections.get("Thermal Camera Concept Mount")
    if old:
        bpy.data.collections.remove(old)
    collection = bpy.data.collections.new("Conformal Thermal Camera Mount")
    bpy.context.scene.collection.children.link(collection)
    mount_mat = make_mat("Conformal Mount - Aluminum", (0.12, 0.15, 0.19), 0.7)
    camera_mat = make_mat("Thermal Camera Placeholder", (0.55, 0.08, 0.035), 0.15)
    lens_mat = make_mat("Thermal Lens", (0.01, 0.02, 0.03), 0.4)

    target = bpy.data.objects["SSZ_UPER_LINK_visual"]
    depsgraph = bpy.context.evaluated_depsgraph_get()
    bvh = BVHTree.FromObject(target, depsgraph)

    # A rounded footprint on the forward top shell. Coordinates are robot frame:
    # +X forward, +Z up. The mesh is sampled from the actual upper-body STL.
    xmin, xmax = 0.135, 0.278
    ymin, ymax = -0.050, 0.050
    radius = 0.016
    nx, ny = 37, 25
    vertices = []
    index = {}
    for j in range(ny):
        y = ymin + (ymax - ymin) * j / (ny - 1)
        for i in range(nx):
            x = xmin + (xmax - xmin) * i / (nx - 1)
            if not rounded_mask(x, y, xmin, xmax, ymin, ymax, radius):
                continue
            hit = bvh.ray_cast(Vector((x, y, 1.0)), Vector((0, 0, -1)), 2.0)
            if hit[0] is None:
                continue
            p = hit[0]
            index[(i, j)] = len(vertices)
            vertices.append((p.x, p.y, p.z + 0.0025))
    faces = []
    for j in range(ny - 1):
        for i in range(nx - 1):
            a, b, c, d = index.get((i, j)), index.get((i + 1, j)), index.get((i + 1, j + 1)), index.get((i, j + 1))
            if None not in (a, b, c, d):
                faces.extend(((a, b, c), (a, c, d)))
    mesh = bpy.data.meshes.new("ConformalThermalMountSurface")
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    plate = bpy.data.objects.new("ConformalThermalMount_Base", mesh)
    collection.objects.link(plate)
    plate.data.materials.append(mount_mat)
    bpy.context.view_layer.objects.active = plate
    plate.select_set(True)

    solid = plate.modifiers.new("4mm material thickness", "SOLIDIFY")
    solid.thickness = 0.004
    solid.offset = -1.0
    bevel = plate.modifiers.new("Rounded edges", "BEVEL")
    bevel.width = 0.002
    bevel.segments = 3
    bpy.ops.object.modifier_apply(modifier=solid.name)
    bpy.ops.object.modifier_apply(modifier=bevel.name)

    # Two radar-support mounting holes and four thermal-camera mounting holes.
    # These are concept datums and should be replaced by measured hole centers.
    radar_holes = [(0.210, -0.024), (0.210, 0.024)]
    camera_holes = [(0.168, -0.020), (0.168, 0.020), (0.238, -0.020), (0.238, 0.020)]
    for x, y in radar_holes + camera_holes:
        cut_cylinder(plate, (x, y, 0.15), 0.0018, 0.08)

    # Low-profile camera placeholder directly on the conformal plate.
    root = bpy.data.objects.new("ThermalCamera_Placeholder", None)
    collection.objects.link(root)
    root.location = (0.205, 0.0, 0.188)
    root.rotation_euler[1] = radians(8.0)
    bpy.ops.mesh.primitive_cube_add(location=(0.0, 0.0, 0.0), scale=(0.0325, 0.022, 0.0175))
    body = bpy.context.object
    body.name = "ThermalCamera_Body_Placeholder"
    body.parent = root
    body.data.materials.append(camera_mat)
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=0.010, depth=0.006, location=(0.034, 0.0, 0.0), rotation=(0.0, radians(90), 0.0))
    lens = bpy.context.object
    lens.name = "ThermalCamera_Lens_Placeholder"
    lens.parent = root
    lens.data.materials.append(lens_mat)

    plate["design_type"] = "surface-derived conformal shell"
    plate["radar_mount_hole_centers_m"] = str(radar_holes)
    plate["camera_mount_hole_centers_m"] = str(camera_holes)
    plate["camera_optical_axis"] = "+X forward, 8 degrees downward"
    plate["warning"] = "Concept geometry; verify all holes against measured hardware before fabrication."
    bpy.ops.wm.save_as_mainfile(filepath=OUTPUT)
    print("CONFORMAL_MOUNT_SAVED=" + OUTPUT)
    print("CONFORMAL_VERTICES=%d FACES=%d" % (len(vertices), len(faces)))


if __name__ == "__main__":
    main()
