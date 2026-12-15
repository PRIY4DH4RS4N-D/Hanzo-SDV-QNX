"""Bake a HANZO inspection turntable using Blender on the development PC."""
import math
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "build/blender"))
import bpy
from mathutils import Vector
from PIL import Image

out = root / "build/review/studio"
out.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 16
scene.cycles.max_bounces = 5
scene.cycles.use_denoising = True
scene.render.resolution_percentage = 100
scene.render.resolution_x = 768
scene.render.resolution_y = 352
scene.world = bpy.data.worlds.new("Midnight")
scene.world.color = (.04,.09,.14)

def finish(color, metal, rough, emit=0):
    mat = bpy.data.materials.new("Finish")
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF").inputs
    shader["Base Color"].default_value = (*color,1)
    shader["Metallic"].default_value = metal
    shader["Roughness"].default_value = rough
    shader["Emission Color"].default_value = (*color,1)
    shader["Emission Strength"].default_value = emit
    return mat

materials = [
    finish((.58,.009,.023),.65,.21), finish((.009,.01,.012),0,.55),
    finish((.012,.031,.051),.62,.12), finish((1,.008,.001),0,.2,5),
    finish((.65,.94,1),0,.2,5), finish((.29,.35,.39),.94,.24),
    finish((.011,.013,.018),.55,.38), finish((.025,.03,.04),.8,.24),
    finish((.98,.98,1),.1,.2,1)]
paint = materials[0].node_tree.nodes.get("Principled BSDF").inputs
paint["Coat Weight"].default_value = .58
paint["Coat Roughness"].default_value = .13
vertices, triangles, indices, normals = [], [], [], []
source = (root/"src/cockpit_coupe_mesh.inc").read_text().split("};")[0]
for line in source.splitlines()[1:]:
    data = list(map(int,re.findall(r"-?\d+",line)))
    if len(data)!=20:
        continue
    start = len(vertices)
    for i in (0,3,6):
        x,y,z = data[i:i+3]
        vertices.append((x/500,z/500,y/500))
        nx,ny,nz = data[9+i:12+i]
        normals.append(Vector((nx,nz,ny)).normalized())
    triangles.append((start,start+2,start+1))
    indices.append(data[-2])
mesh = bpy.data.meshes.new("Coupe")
mesh.from_pydata(vertices,[],triangles)
car = bpy.data.objects.new("HANZO SDV",mesh)
scene.collection.objects.link(car)
for mat in materials:
    mesh.materials.append(mat)
for face,index in zip(mesh.polygons,indices):
    face.material_index = index
    face.use_smooth = True
mesh.normals_split_custom_set_from_vertices(normals)
bpy.ops.mesh.primitive_plane_add(size=100,location=(0,0,min(v[2] for v in vertices)))
bpy.context.object.data.materials.append(finish((.008,.025,.042),.42,.28))
for position,color,power in [((2,-4,5),(1,.82,.73),600),((-3,2,4),(.27,.82,1),950),
                             ((4,3,2),(.4,.74,1),470),((-4,-2,2),(.9,.16,.09),280)]:
    bpy.ops.object.light_add(type="AREA",location=position)
    light = bpy.context.object
    light.data.energy,light.data.color = power,color
    light.data.shape = "RECTANGLE"
    light.data.size,light.data.size_y = 5,.7
    light.rotation_euler = (Vector((0,0,.6))-light.location).to_track_quat("-Z","Y").to_euler()
bpy.ops.object.camera_add()
cam = scene.camera = bpy.context.object
cam.data.lens = 43
scene.render.use_persistent_data = True
if "--intro" in sys.argv:
    # Native cockpit width. Bake the red light into reflections, not a pixel mask.
    scene.render.resolution_x, scene.render.resolution_y = 1024, 468
    scene.world.color = (.045,.012,.019)
    scene.cycles.samples = 12
    bpy.data.objects["Plane"].data.materials[0] = finish((.035,.005,.009),.53,.29)
    lights = [obj.data for obj in scene.objects if obj.type == "LIGHT"]
    lights[1].color = (1,.68,.63)
    lights[2].color = (1,.13,.1)
    for name,start,end in [("flank",64,72),("tail",95,100.52)]:
        with (root/"assets/studio"/(name+".rgb")).open("wb") as stream:
            for n in range(32):
                t = n/31
                angle = 1.02 + (start+(end-start)*t)*math.tau/120
                radius = 7.95-.37*t if name=="flank" else 7.15+.6*t
                cam.location = (radius*math.sin(angle),-radius*math.cos(angle),2.15+.5*t)
                cam.rotation_euler = (Vector((0,0,.53))-cam.location).to_track_quat("-Z","Y").to_euler()
                scene.render.filepath = str(out/f"{name}-{n:02}.png")
                bpy.ops.render.render(write_still=True)
                with Image.open(scene.render.filepath) as image:
                    stream.write(image.convert("RGB").tobytes())
    sys.exit(0)
if "--road" in sys.argv:
    scene.render.film_transparent = True
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.resolution_x = 520
    scene.render.resolution_y = 340
    for obj in scene.objects:
        if obj.type == "MESH" and obj != car:
            obj.visible_camera = False
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 3.45
    with (out/"road-coupe.rgba").open("wb") as stream:
        for n in range(25):
            angle = (n-12)*.006
            cam.location = (8*math.sin(angle),-8*math.cos(angle),2.24)
            cam.rotation_euler = (Vector((0,0,.59))-cam.location).to_track_quat("-Z","Y").to_euler()
            scene.render.filepath = str(out/f"road-{n:02}.png")
            bpy.ops.render.render(write_still=True)
            with Image.open(scene.render.filepath) as image:
                stream.write(image.convert("RGBA").resize((260,170),Image.Resampling.LANCZOS).tobytes())
    sys.exit(0)
with (out/"hanzo-hd.rgb").open("wb") as stream:
    for n in range(120):
        angle = 1.02 + n*math.tau/120
        cam.location = (7.75*math.sin(angle),-7.75*math.cos(angle),2.65)
        cam.rotation_euler = (Vector((0,0,.53))-cam.location).to_track_quat("-Z","Y").to_euler()
        cam.keyframe_insert(data_path="location",frame=n+1)
        cam.keyframe_insert(data_path="rotation_euler",frame=n+1)
        scene.frame_set(n+1)
        scene.render.filepath = str(out/f"{n:02}.png")
        bpy.ops.render.render(write_still=True)
        with Image.open(scene.render.filepath) as image:
            stream.write(image.convert("RGB").tobytes())
scene.frame_end = 120
bpy.ops.wm.save_as_mainfile(filepath=str(out/"HANZO.blend"))
