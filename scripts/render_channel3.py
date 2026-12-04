"""Render the approved Blender amp with pink channel-three emitters.

Uses the original camera and materials; no image tinting, animation or runtime 3D.
"""
from pathlib import Path
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'output/blender-monolith/studio-jedipalm-logo/JediPalm-Monolith.blend'
bpy.ops.wm.open_mainfile(filepath=str(SOURCE))
s = bpy.context.scene
pref = bpy.context.preferences.addons['cycles'].preferences
pref.compute_device_type = 'METAL'
pref.get_devices()
for d in pref.devices:
    d.use = d.type == 'METAL'
s.cycles.device = 'GPU'
s.cycles.samples = 256
s.cycles.adaptive_threshold = .012
s.cycles.seed = 17
s.render.resolution_x = 1200
s.render.resolution_y = 900
s.render.resolution_percentage = 100
s.render.image_settings.file_format = 'PNG'
s.render.image_settings.color_mode = 'RGBA'
s.render.film_transparent = True
bpy.data.objects['Reflective physical studio floor'].hide_render = True
for o in bpy.data.objects:
    if 'floor spill' in o.name:
        o.hide_render = True
for image in bpy.data.images:
    if image.source == 'MOVIE':
        image.filepath = str(SOURCE.parent / 'lcd-content.mp4')
s['LCD content'] = 1
s.frame_set(1)
c = s.camera
c.location = (1.3, -10.2, 3.55)
c.data.lens = 59
c.data.dof.use_dof = False
c.rotation_euler = (Vector((0, 0, 1.18)) - c.location).to_track_quat('-Z', 'Y').to_euler()
pink = (.95, .025, .35, 1)
changed = []
for m in bpy.data.materials:
    if not m.use_nodes or not any(word in m.name.lower() for word in ('led', 'neon', 'lime', 'cyan', 'ring', 'glow')) or 'lcd' in m.name.lower():
        continue
    for n in m.node_tree.nodes:
        if n.type == 'BSDF_PRINCIPLED' and n.inputs['Emission Strength'].default_value > 0:
            for name in ('Base Color', 'Emission Color'):
                sock = n.inputs[name]
                for link in list(sock.links):
                    m.node_tree.links.remove(link)
                sock.default_value = pink
            n.inputs['Emission Strength'].default_value *= 2.7
            changed.append(m.name)
        elif n.type == 'EMISSION':
            for link in list(n.inputs['Color'].links):
                m.node_tree.links.remove(link)
            n.inputs['Color'].default_value = pink
            n.inputs['Strength'].default_value *= 2.7
            changed.append(m.name)
assert len(changed) >= 5, changed
print('CH3 PINK EMITTERS:', changed, flush=True)
s.render.filepath = str(ROOT / 'native/assets/monolith-ch3.png')
bpy.ops.render.render(write_still=True)
