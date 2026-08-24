import bpy
from math import radians
from mathutils import Vector

INPUT = "/home/th1rt3en/dev/forge/duojin_l1w_autonomy_sdk/dog_robot_from_paw.blend"
OUTPUT = "/home/th1rt3en/dev/forge/duojin_l1w_autonomy_sdk/dog_robot_with_thermal_mount.blend"


def mat(name, color, metallic=0.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1.0)
    m.metallic = metallic
    m.roughness = 0.38
    return m


def cube(name, location, dimensions, material, parent=None):
    bpy.ops.mesh.primitive_cube_add(location=location)
    o = bpy.context.object
    o.name = name
    o.dimensions = dimensions
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    o.data.materials.append(material)
    if parent:
        o.parent = parent
    return o


def cylinder(name, location, radius, depth, rotation, material, parent=None):
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=radius, depth=depth, location=location, rotation=rotation)
    o = bpy.context.object
    o.name = name
    o.data.materials.append(material)
    if parent:
        o.parent = parent
    return o


def subtract_hole(plate, location, radius, depth):
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=radius, depth=depth, location=location)
    cutter = bpy.context.object
    modifier = plate.modifiers.new("M3 clearance hole", "BOOLEAN")
    modifier.operation = "DIFFERENCE"
    modifier.solver = "EXACT"
    modifier.object = cutter
    bpy.context.view_layer.objects.active = plate
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    bpy.data.objects.remove(cutter, do_unlink=True)


def main():
    bpy.ops.wm.open_mainfile(filepath=INPUT)
    collection = bpy.data.collections.new("Thermal Camera Concept Mount")
    bpy.context.scene.collection.children.link(collection)

    bracket_mat = mat("Thermal Mount - Aluminum", (0.16, 0.18, 0.21), 0.65)
    hole_mat = mat("Thermal Mount - Hole Edge", (0.015, 0.018, 0.022), 0.15)
    camera_mat = mat("Thermal Camera Placeholder", (0.55, 0.08, 0.035), 0.15)
    lens_mat = mat("Thermal Lens", (0.015, 0.025, 0.035), 0.4)

    # Concept datum: robot +X is forward. The radar support is around x=0.21.
    # These two hole centers are intentionally exposed as easy-to-edit values.
    base_x = 0.21
    base_z = 0.190
    hole_y = 0.024
    plate = cube("ThermalMount_BasePlate", (base_x, 0.0, base_z), (0.082, 0.070, 0.006), bracket_mat)
    plate.users_collection[0].objects.unlink(plate)
    collection.objects.link(plate)
    for y in (-hole_y, hole_y):
        subtract_hole(plate, (base_x, y, base_z), 0.0018, 0.012)
        ring = cylinder("RadarMount_Hole_Position", (base_x, y, base_z + 0.0032), 0.0030, 0.0008, (0.0, 0.0, 0.0), hole_mat)
        ring.users_collection[0].objects.unlink(ring)
        collection.objects.link(ring)

    # Upright and camera shelf. The camera looks along +X with an 8 degree downward pitch.
    upright = cube("ThermalMount_Upright", (base_x + 0.034, 0.0, 0.225), (0.006, 0.070, 0.066), bracket_mat)
    upright.users_collection[0].objects.unlink(upright)
    collection.objects.link(upright)
    shelf = cube("ThermalMount_CameraPlate", (base_x + 0.044, 0.0, 0.252), (0.060, 0.060, 0.005), bracket_mat)
    shelf.users_collection[0].objects.unlink(shelf)
    collection.objects.link(shelf)
    for y in (-0.020, 0.020):
        for x in (base_x + 0.030, base_x + 0.060):
            subtract_hole(shelf, (x, y, 0.252), 0.0018, 0.011)

    # Placeholder thermal camera body, pitched down 8 degrees about Y.
    cam_root = bpy.data.objects.new("ThermalCamera_Placeholder", None)
    collection.objects.link(cam_root)
    cam_root.location = (base_x + 0.060, 0.0, 0.278)
    cam_root.rotation_euler[1] = radians(8.0)
    body = cube("ThermalCamera_Body", (0.0, 0.0, 0.0), (0.065, 0.044, 0.035), camera_mat, cam_root)
    body.location = (0.0, 0.0, 0.0)
    lens = cylinder("ThermalCamera_Lens", (0.034, 0.0, 0.0), 0.010, 0.006, (0.0, radians(90.0), 0.0), lens_mat, cam_root)
    lens.location = (0.034, 0.0, 0.0)

    cam_root["concept_note"] = "Placeholder only; replace dimensions and hole pattern with actual thermal camera CAD."
    cam_root["optical_axis"] = "+X forward, 8 degrees downward"
    cam_root["radar_mount_hole_spacing"] = 0.048
    cam_root["base_plate_hole_diameter"] = 0.0036

    bpy.ops.wm.save_as_mainfile(filepath=OUTPUT)
    print("THERMAL_MOUNT_SAVED=" + OUTPUT)


if __name__ == "__main__":
    main()
