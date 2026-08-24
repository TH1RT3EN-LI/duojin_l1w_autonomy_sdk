import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

INPUT = "/home/th1rt3en/dev/forge/duojin_l1w_autonomy_sdk/dog_robot_from_paw.blend"
OUTPUT = "/home/th1rt3en/dev/forge/duojin_l1w_autonomy_sdk/dog_robot_top_front_radar_mount.blend"


def material():
    m = bpy.data.materials.get("Radar Mount Bracket") or bpy.data.materials.new("Radar Mount Bracket")
    m.diffuse_color = (0.12, 0.15, 0.19, 1.0)
    m.metallic = 0.7
    m.roughness = 0.35
    return m


def rounded_mask(x, y, xmin, xmax, ymin, ymax, r):
    cx = min(max(x, xmin + r), xmax - r)
    cy = min(max(y, ymin + r), ymax - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def add_surface_grid(vertices, faces, bvh, mode, bounds, nx, ny):
    xmin, xmax, ymin, ymax = bounds
    local = {}
    for j in range(ny):
        a = ymin + (ymax - ymin) * j / (ny - 1)
        for i in range(nx):
            b = xmin + (xmax - xmin) * i / (nx - 1)
            if mode == "top":
                x, y = b, a
                if not rounded_mask(x, y, xmin, xmax, ymin, ymax, 0.014):
                    continue
                hit = bvh.ray_cast(Vector((x, y, 1.0)), Vector((0, 0, -1)), 2.0)
                if hit[0] is None:
                    continue
                p = hit[0] + Vector((0, 0, 0.0025))
            else:
                y, z = b, a
                hit = bvh.ray_cast(Vector((1.0, y, z)), Vector((-1, 0, 0)), 2.0)
                if hit[0] is None:
                    continue
                p = hit[0] + Vector((0.0025, 0, 0))
            local[(i, j)] = len(vertices)
            vertices.append(tuple(p))
    for j in range(ny - 1):
        for i in range(nx - 1):
            ids = [local.get((i, j)), local.get((i + 1, j)), local.get((i + 1, j + 1)), local.get((i, j + 1))]
            if None not in ids:
                a, b, c, d = ids
                if mode == "top":
                    faces.extend(((a, b, c), (a, c, d)))
                else:
                    faces.extend(((a, c, b), (a, d, c)))


def cut_hole(obj, location, radius, rotation):
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=radius, depth=0.08, location=location, rotation=rotation)
    cutter = bpy.context.object
    mod = obj.modifiers.new("Radar support clearance", "BOOLEAN")
    mod.operation = "DIFFERENCE"
    mod.solver = "EXACT"
    mod.object = cutter
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)


def main():
    bpy.ops.wm.open_mainfile(filepath=INPUT)
    for name in ("Thermal Camera Concept Mount", "Conformal Thermal Camera Mount"):
        collection = bpy.data.collections.get(name)
        if collection:
            bpy.data.collections.remove(collection)
    collection = bpy.data.collections.new("Top + Front Radar Mount")
    bpy.context.scene.collection.children.link(collection)

    target = bpy.data.objects["SSZ_UPER_LINK_visual"]
    bvh = BVHTree.FromObject(target, bpy.context.evaluated_depsgraph_get())
    vertices, faces = [], []

    # The two patches are sampled from the actual STL: top shell and forward shell.
    add_surface_grid(vertices, faces, bvh, "top", (0.135, 0.272, -0.050, 0.050), 37, 25)
    add_surface_grid(vertices, faces, bvh, "front", (0.085, 0.165, -0.050, 0.050), 25, 21)

    mesh = bpy.data.meshes.new("TopFrontRadarMountSurface")
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    bracket = bpy.data.objects.new("TopFrontRadarMount", mesh)
    collection.objects.link(bracket)
    bracket.data.materials.append(material())
    bpy.context.view_layer.objects.active = bracket
    bracket.select_set(True)

    solid = bracket.modifiers.new("Sheet thickness", "SOLIDIFY")
    solid.thickness = 0.004
    solid.offset = -1.0
    bevel = bracket.modifiers.new("Edge break", "BEVEL")
    bevel.width = 0.0015
    bevel.segments = 3
    bpy.ops.object.modifier_apply(modifier=solid.name)
    bpy.ops.object.modifier_apply(modifier=bevel.name)

    # Two holes on the forward face of the radar support, across the Y direction.
    # Replace these two measured centers before fabrication.
    for y in (-0.024, 0.024):
        cut_hole(bracket, (0.275, y, 0.140), 0.0018, (0.0, 1.5708, 0.0))

    bracket["design"] = "single top-and-front surface-following sheet"
    bracket["mounting_reference"] = "two forward radar-support holes"
    bracket["hole_centers_m"] = "x=0.275, y=+/-0.024, z=0.140"
    bracket["thickness_m"] = 0.004
    bracket["warning"] = "Concept geometry; verify hole centers and surface clearance with measured hardware."
    bpy.ops.wm.save_as_mainfile(filepath=OUTPUT)
    print("TOP_FRONT_MOUNT_SAVED=" + OUTPUT)
    print("SURFACE_VERTICES=%d SURFACE_FACES=%d" % (len(vertices), len(faces)))


if __name__ == "__main__":
    main()
