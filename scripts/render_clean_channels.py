"""White and gold channel emitters from the approved interactive Blender scene."""
from pathlib import Path
import bpy
from mathutils import Vector
ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'native/art/Monolith-Interactive.blend'
OUT=ROOT/'native/assets'
for channel,colour in [('1',(.75,.9,1,1)),('15',(1,.65,.08,1)),('2',None),('3',(.95,.025,.35,1))]:
 bpy.ops.wm.open_mainfile(filepath=str(SOURCE))
 # 3.6 readability: the knob names on the control plate rendered about 7.5 px
 # on screen, in the smallest fifth of the plugins' lettering, which is drawn
 # 3 px larger (ui/Readable.h); 1.4x is that step.
 for o in bpy.data.objects:
  if o.name.startswith('Control legend'):o.data.size*=1.4
 s=bpy.context.scene;s.cycles.device='CPU';s.cycles.samples=64;s.render.threads_mode='FIXED';s.render.threads=4
 s.render.resolution_x=1800;s.render.resolution_y=900;s.render.resolution_percentage=100
 # Keep the original artwork/camera and modify only luminous trim, not leather or tube heaters.
 for m in bpy.data.materials:
  if colour is not None and m.use_nodes and any(w in m.name.lower() for w in ('led','neon','lime','cyan','ring','glow')) and 'lcd' not in m.name.lower() and 'heater' not in m.name.lower():
   for n in m.node_tree.nodes:
    if n.type=='BSDF_PRINCIPLED' and n.inputs['Emission Strength'].default_value>0:
     for key in ('Base Color','Emission Color'):
      for link in list(n.inputs[key].links):m.node_tree.links.remove(link)
      n.inputs[key].default_value=colour
     if channel=='3':n.inputs['Emission Strength'].default_value*=1.8
 # The live UI now draws the four independent switches.
 for o in bpy.data.objects:
  if o.name.startswith(('Interactive / channel','Interactive / power rim')):o.hide_render=True
 heaters=[[],[]];lamps=[[],[]]
 for o in bpy.data.objects:
  if o.name.startswith('Heater wire'):
   side=0 if sum((o.matrix_world@Vector(v)).x for v in o.bound_box)<0 else 1
   material=o.data.materials[0].copy();o.data.materials[0]=material
   heaters[side].append(material.node_tree.nodes.get('Principled BSDF'))
  if o.type=='LIGHT' and o.name.startswith('Tube heater / warm amber'):
   lamps[0 if o.matrix_world.translation.x<0 else 1].append((o,o.data.energy,o.location.copy()))
 s.render.use_border=False;s.render.use_crop_to_border=False
 s.render.filepath=str(OUT/('monolith-still.png' if channel=='2' else f'monolith-ch{channel}.png'));bpy.ops.render.render(write_still=True)
 for side,(name,region) in enumerate(zip(('drive','boost'),((79,116,542,386),(1179,116,542,386)))):
  for shader in heaters[side]:shader.inputs['Emission Strength'].default_value=54
  for lamp,energy,position in lamps[side]:lamp.data.energy=energy*64;lamp.location=position+Vector((0,-.035,.20))
  x,y,w,h=region;s.render.use_border=True;s.render.use_crop_to_border=True
  s.render.border_min_x=x/1800;s.render.border_max_x=(x+w)/1800
  s.render.border_min_y=(900-y-h)/900;s.render.border_max_y=(900-y)/900
  s.render.filepath=str(OUT/f'monolith-tubes-{name}-ch{channel}.png');bpy.ops.render.render(write_still=True)
  for shader in heaters[side]:shader.inputs['Emission Strength'].default_value=9
  for lamp,energy,position in lamps[side]:lamp.data.energy=energy;lamp.location=position
