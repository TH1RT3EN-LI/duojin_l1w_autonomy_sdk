"""Render the emergency-stop button artwork used by the QML console.

Run with:
    blender --background --python tools/render_emergency_stop.py
"""

import math
from pathlib import Path

import bpy
from mathutils import Vector


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "app/qml/assets/controls/emergency-stop.png"


def material(name, base_color, metallic=0.0, roughness=0.35, clearcoat=0.0,
             noise_strength=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    shader = next(node for node in nodes if node.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*base_color, 1.0)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Coat Weight"].default_value = clearcoat
    shader.inputs["Coat Roughness"].default_value = 0.18

    if noise_strength:
        noise = nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 82.0
        noise.inputs["Detail"].default_value = 3.0
        noise.inputs["Roughness"].default_value = 0.62
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = noise_strength
        bump.inputs["Distance"].default_value = 0.025
        links.new(noise.outputs["Fac"], bump.inputs["Height"])
        links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    return mat


def cylinder(name, radius, depth, z, bevel, mat, vertices=128):
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=vertices, radius=radius, depth=depth, location=(0, 0, z)
    )
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(mat)
    modifier = obj.modifiers.new("Soft machined edge", "BEVEL")
    modifier.width = bevel
    modifier.segments = 5
    bpy.ops.object.shade_smooth()
    return obj


def torus(name, major_radius, minor_radius, z, mat):
    bpy.ops.mesh.primitive_torus_add(
        major_radius=major_radius,
        minor_radius=minor_radius,
        major_segments=128,
        minor_segments=24,
        location=(0, 0, z),
    )
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return obj


def look_at(obj, target):
    direction = Vector(target) - obj.location
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def add_area_light(name, location, energy, size, color):
    data = bpy.data.lights.new(name, "AREA")
    data.energy = energy
    data.shape = "DISK"
    data.size = size
    data.color = color
    light = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(light)
    light.location = location
    look_at(light, (0, 0, 0.8))


def build_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    black_polymer = material(
        "Black powder-coated housing", (0.018, 0.022, 0.027),
        metallic=0.15, roughness=0.25, clearcoat=0.35, noise_strength=0.09
    )
    dark_metal = material(
        "Anodized metal edge", (0.055, 0.063, 0.072),
        metallic=0.8, roughness=0.2, clearcoat=0.25
    )
    yellow_polymer = material(
        "Safety yellow polymer", (1.0, 0.48, 0.012),
        roughness=0.27, clearcoat=0.42, noise_strength=0.045
    )
    yellow_edge = material(
        "Safety collar edge", (0.57, 0.20, 0.002),
        roughness=0.31, clearcoat=0.25
    )
    red_polymer = material(
        "Emergency red polymer", (0.72, 0.012, 0.014),
        roughness=0.2, clearcoat=0.58, noise_strength=0.035
    )
    red_edge = material(
        "Red cap underside", (0.29, 0.004, 0.006),
        roughness=0.3, clearcoat=0.24
    )

    cylinder("Housing", 2.82, 0.62, 0.31, 0.18, black_polymer)
    torus("Housing rim", 2.57, 0.11, 0.58, dark_metal)

    # Fine vertical grip ribs make the base read as a manufactured component.
    for index in range(40):
        angle = index * 2.0 * math.pi / 40.0
        bpy.ops.mesh.primitive_cube_add(
            location=(2.74 * math.cos(angle), 2.74 * math.sin(angle), 0.33),
            scale=(0.045, 0.16, 0.20),
        )
        rib = bpy.context.object
        rib.name = "Housing grip"
        rib.rotation_euler[2] = angle
        rib.data.materials.append(dark_metal)

    cylinder("Yellow safety flange", 2.55, 0.42, 0.72, 0.16, yellow_edge)
    cylinder("Yellow safety collar", 2.35, 0.46, 0.88, 0.16, yellow_polymer)
    torus("Collar highlight", 2.10, 0.12, 1.08, yellow_polymer)

    cylinder("Button neck", 1.63, 0.48, 1.20, 0.14, red_edge)
    cylinder("Mushroom lower cap", 2.18, 0.58, 1.48, 0.25, red_edge)
    cylinder("Mushroom cap", 2.28, 0.70, 1.75, 0.34, red_polymer)
    torus("Cap rolled edge", 1.98, 0.19, 1.93, red_polymer)

    # A shallow inset on top catches a broad, curved studio highlight.
    cylinder("Cap crown", 1.93, 0.16, 2.10, 0.08, red_polymer)

    world = bpy.context.scene.world
    world.use_nodes = True
    background = world.node_tree.nodes.get("Background")
    background.inputs["Color"].default_value = (0.012, 0.016, 0.022, 1.0)
    background.inputs["Strength"].default_value = 0.22

    add_area_light("Key softbox", (-4.8, -5.2, 8.5), 920, 5.2, (1.0, 0.83, 0.71))
    add_area_light("Cool rim", (5.5, 1.0, 5.8), 760, 4.2, (0.46, 0.68, 1.0))
    add_area_light("Front fill", (0.0, -6.2, 3.2), 360, 3.5, (1.0, 0.24, 0.16))

    camera_data = bpy.data.cameras.new("Camera")
    camera = bpy.data.objects.new("Camera", camera_data)
    bpy.context.collection.objects.link(camera)
    camera.location = (5.9, -7.4, 6.5)
    look_at(camera, (0, 0, 0.8))
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = 7.3
    camera_data.lens = 58
    bpy.context.scene.camera = camera

    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.film_transparent = True
    scene.render.filepath = str(OUTPUT)
    scene.render.image_settings.color_depth = "8"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.render.resolution_percentage = 100


OUTPUT.parent.mkdir(parents=True, exist_ok=True)
build_scene()
bpy.ops.render.render(write_still=True)
print(f"Rendered {OUTPUT}")
