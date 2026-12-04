"""Angled photographic, registered artwork for native controls; source scene stays untouched."""
import bpy, math, sys
from pathlib import Path
from mathutils import Vector
sys.path.insert(0,str(Path(__file__).resolve().parent))
from premium_hardware import materials, knob, print_labels, CONTROLS, CENTRES
ROOT=Path(__file__).resolve().parents[3]
OUT=ROOT/'native/lifeblood/assets';OUT.mkdir(exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'output/blender-lifeblood/JediPalm-Lifeblood-Pedals.blend'))
s=bpy.context.scene
s.render.engine='CYCLES';s.cycles.samples=384;s.cycles.use_denoising=True;s.cycles.adaptive_threshold=.006
try:
 p=bpy.context.preferences.addons['cycles'].preferences;p.compute_device_type='METAL';p.get_devices()
 for d in p.devices:d.use=d.type=='METAL'
 s.cycles.device='GPU'
except Exception: s.cycles.device='CPU'
s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA';s.render.resolution_percentage=100
# Do not bake graphics, control indicators or text into the interface art.
for o in bpy.data.objects:
 n=o.name
 if any(k in n for k in ['/ knurled rim','/ machined knurl','/ black cap','/ cap insert']):o.hide_render=True
 if o.type=='FONT' or any(v in n for v in ['/ active light pipe','/ position marker','Footswitch recessed status ring','Colour curve','Dynamics envelope lift','Repeat bounce','Repeat timeline','Diffuse reverb tail','EQ frequency grid','EQ gain grid','EQ illustrative spectrum','EQ combined response','EQ draggable node','Selected warm LED','Selected plate LED','Tuner needle rail','Tuner needle centre tick','Tuner needle indicator','Selected mute LED']):o.hide_render=True
 if n.startswith(('Dynamics IN','Dynamics OUT','Dynamics GR')):o.hide_render=True
 if '/ smoked glass' in n:
  m=bpy.data.materials.new(n+' native blank');m.diffuse_color=(.002,.005,.006,1);m.use_nodes=True
  p=m.node_tree.nodes.get('Principled BSDF');p.inputs['Base Color'].default_value=(.002,.005,.006,1);p.inputs['Roughness'].default_value=.65;p.inputs['Specular IOR Level'].default_value=.08
  o.data.materials.clear();o.data.materials.append(m)
# A little more space for the live values below the two Space controls.
for o in bpy.data.objects:
 if o.name.startswith('Reverb /'):o.location.y+=.12
 if o.name.startswith('Ducking /'):o.location.y+=.13
# Physical screen printing is baked by the same camera as the metal face.
print_labels(ROOT)
mats=materials();hardware=[]
for name,i,x,y,r in CONTROLS:
 root,parts=knob(name,CENTRES[i]+x,y,r,mats);root.rotation_euler.z=math.radians(90)
 for part in parts:part.visible_camera=False
 hardware.extend(parts)
# Knobs still cast their real contact shadows and reflect in the face plate.
for o in bpy.data.objects:
 if o.type=='LIGHT':o.data.energy*=.85
s.use_nodes=False;s.compositing_node_group=None
cam=bpy.data.objects.new('Native orthographic registration camera',bpy.data.cameras.new('Native ortho'));s.collection.objects.link(cam);s.camera=cam
cam.data.type='ORTHO';cam.data.ortho_scale=6.2;cam.rotation_euler=(0,0,0);cam.data.lens=50
collections=[next(c for c in bpy.data.collections if key in c.name and 'editable pedal' in c.name) for key in ['TUNER','PREAMP','DYNAMICS','EQ /','ECHO','SPACE']]
floor=bpy.data.objects.get('Reflective physical studio floor')
for col in collections:col.hide_render=True
s.render.film_transparent=False;cam.location=(0,0,15);cam.data.ortho_scale=14.9
s.render.resolution_x=2400;s.render.resolution_y=1050;s.render.filepath=str(OUT/'slate.png');
if '--board-only' not in sys.argv:bpy.ops.render.render(write_still=True)
if floor:
 floor.hide_render=False;floor.is_shadow_catcher=True
s.render.film_transparent=True;s.render.resolution_x=1020;s.render.resolution_y=1860;cam.data.ortho_scale=6.2
for col,x,name in zip(collections,CENTRES,['tuner','preamp','dynamics','eq','echo','space']):
 col.hide_render=False;target=Vector((x,0,.685));cam.location=target+Vector((0,-15*math.sin(math.radians(25)),15*math.cos(math.radians(25))));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();s.render.filepath=str(OUT/(name+'.png'));
 if '--board-only' not in sys.argv:bpy.ops.render.render(write_still=True)
 col.hide_render=True
# One continuous photographic slate stage avoids seams between shadow catchers.
for col in collections:col.hide_render=False
if floor:floor.hide_render=False;floor.is_shadow_catcher=False
factor=312/3.4;angle=math.radians(25)
target=Vector((0,(150+3.1*factor-420)/(factor*math.cos(angle)),.685))
cam.location=target+Vector((0,-25*math.sin(angle),25*math.cos(angle)));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=1912/factor
s.render.film_transparent=False;s.render.resolution_x=3824;s.render.resolution_y=1680;s.render.filepath=str(OUT/'board.png');
if '--save-only' not in sys.argv:bpy.ops.render.render(write_still=True)
for part in hardware:part.visible_camera=True
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'output/blender-lifeblood/JediPalm-Lifeblood-Interface-v022.blend'))
if '--proof' in sys.argv:
 for part in hardware:part.visible_camera=True
 s.render.filepath=str(ROOT/'output/lifeblood-v022-physical-proof.png');bpy.ops.render.render(write_still=True)
print('NATIVE_ARTWORK_COMPLETE',flush=True)
