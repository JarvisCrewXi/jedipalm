"""Actual rotating Blender knob assemblies, 64 poses in each camera-registered atlas."""
import bpy,math
from pathlib import Path
from mathutils import Vector,Matrix
ROOT=Path(__file__).resolve().parents[3];OUT=ROOT/'native/lifeblood/assets';OUT.mkdir(exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'output/blender-lifeblood/JediPalm-Lifeblood-Pedals.blend'))
s=bpy.context.scene;s.render.engine='CYCLES';s.cycles.samples=192;s.cycles.use_denoising=True;s.cycles.adaptive_threshold=.008
try:
 p=bpy.context.preferences.addons['cycles'].preferences;p.compute_device_type='METAL';p.get_devices()
 for d in p.devices:d.use=d.type=='METAL'
 s.cycles.device='GPU'
except Exception:s.cycles.device='CPU'
s.render.film_transparent=True;s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA';s.render.resolution_percentage=100;s.use_nodes=False;s.compositing_node_group=None
for o in s.objects:o.hide_render=True
# Directional illumination is identical in every atlas cell, so changing frames
# rotates the hardware, never the studio lighting or exposure.
world=bpy.data.worlds.new('Uniform photographic reflection environment');world.use_nodes=True;s.world=world
nodes=world.node_tree.nodes;links=world.node_tree.links;sky=nodes.new('ShaderNodeTexSky');sky.sky_type='SINGLE_SCATTERING';sky.sun_elevation=.6;sky.sun_rotation=-.7;sky.sun_size=.12;links.new(sky.outputs[0],nodes.get('Background').inputs[0]);nodes.get('Background').inputs[1].default_value=.22
for name,rot,power in [('Key',(.48,-.4,-.5),2.2),('Fill',(-.6,.5,1.5),.35)]:
 data=bpy.data.lights.new(name,'SUN');data.energy=power;data.angle=.15;o=bpy.data.objects.new(name,data);s.collection.objects.link(o);o.rotation_euler=rot
pointer=bpy.data.materials.new('Ivory etched pointer');pointer.use_nodes=True;p=pointer.node_tree.nodes.get('Principled BSDF');p.inputs['Base Color'].default_value=(.66,.76,.72,1);p.inputs['Metallic'].default_value=.28;p.inputs['Roughness'].default_value=.36
cam=bpy.data.objects.new('Atlas camera',bpy.data.cameras.new('Atlas camera'));s.collection.objects.link(cam);cam.data.type='ORTHO';s.camera=cam
angle=math.radians(25);frame_count=64
for label,cx,cy,r,side,res,name in [('Time',3.4-.63,.89,.25,.82,256,'knob'),('Reverb',6.8,.76,.48,1.35,384,'knob_large')]:
 source=[o for o in bpy.data.objects if o.name.startswith(label+' /') and any(k in o.name for k in ['knurled rim','machined knurl','black cap','cap insert','position marker'])]
 assert len(source)==5,(label,[o.name for o in source])
 pipe=next(o for o in bpy.data.objects if o.name.startswith(label+' / active light pipe'));initial=math.radians(-220+260*pipe['normalized_value'])
 objects=[];base=Vector((cx,cy,.715))
 for index in range(frame_count):
  # Cell origin is the recessed light-pipe plane, matching the native UI.
  xx=(index%8-3.5)*side;yy=(3.5-index//8)*side/math.cos(angle);target=Vector((xx,yy,.715));rotation=Matrix.Rotation(math.radians(220-260*index/63)-initial,4,'Z')
  transform=Matrix.Translation(target)@rotation@Matrix.Translation(-base)
  for original in source:
   copy=original.copy();copy.data=original.data.copy();copy.parent=None;copy.matrix_world=transform@original.matrix_world;copy.hide_render=False;s.collection.objects.link(copy);objects.append(copy)
   if 'position marker' in original.name:copy.data.materials.clear();copy.data.materials.append(pointer)
 cam.data.ortho_scale=side*8;target=Vector((0,0,.715));cam.location=target+Vector((0,-30*math.sin(angle),30*math.cos(angle)));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler()
 s.render.resolution_x=s.render.resolution_y=res*8;s.render.filepath=str(OUT/(name+'.png'));bpy.ops.render.render(write_still=True)
 for o in objects:bpy.data.objects.remove(o,do_unlink=True)
print('KNOB_ATLASES_COMPLETE',flush=True)
