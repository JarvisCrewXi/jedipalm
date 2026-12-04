"""Render Chain's two-row artwork using the original physical scenes and cameras.
Blender --background --python scripts/render_portrait_pedals.py -- lifeblood SOURCE.blend
Preserves UI registration: PortraitPedals::tile maps the original camera coordinates.
"""
import bpy, sys, math
from pathlib import Path
from mathutils import Vector
args=sys.argv[sys.argv.index('--')+1:];product=args[0];source=Path(args[1])
root=Path(__file__).resolve().parents[1]
bpy.ops.wm.open_mainfile(filepath=str(source));s=bpy.context.scene
# Revenant V3 draws its board as vector art (native/revenant/art/v3), so only
# Lifeblood's two-row board is still rendered here.
if product!='lifeblood':sys.exit('render_portrait_pedals.py only renders lifeblood')
# Interface scene saves the premium knobs visible for physical proofs; native
# rotary controls draw them live. Retain their shadows, hide them from camera.
for o in bpy.data.objects:
 if o.parent and 'premium assembly' in o.parent.name:o.visible_camera=False
angle=math.radians(25);factor=312/3.4;new_factor=factor*.95
# Use y=.685 as the registered face plane, with its original y=0 projection.
old_y=150+3.1*factor
first=3
centres=[-8.5,-5.1,-1.7,1.7,5.1,8.5]
total=len(centres)
# Render at the exact affine positions used by live controls.
for o in bpy.data.objects:
 if o.parent or o.type in {'CAMERA','LIGHT'} or 'floor' in o.name.lower():continue
 if o.type not in {'MESH','CURVE','FONT','EMPTY'}:continue
 i=min(range(total),key=lambda i:abs(o.location.x-centres[i]))
 top=i<first;count=first if top else total-first;col=i if top else i-first
 cell_x=(1000-(count*296.4+(count-1)*22))*.5+col*318.4
 desired_x=cell_x+156*.95
 desired_y=(150 if top else 635)+(old_y-205)*.95
 dx=(desired_x-500)/new_factor-centres[i]
 dy=(597-desired_y)/(new_factor*math.cos(angle))
 o.location.x+=dx;o.location.y+=dy
cam=s.camera
cam.data.type='ORTHO';cam.data.ortho_scale=1194/new_factor
# Blender's orthographic scale follows the larger image dimension.
target=Vector((0,0,.685));cam.location=target+Vector((0,-25*math.sin(angle),25*math.cos(angle)));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler()
for o in bpy.data.objects:
 if o.type=='LIGHT' and 'edge light' in o.name:o.location.x*=.70
s.use_nodes=False;s.compositing_node_group=None
s.render.engine='CYCLES';s.cycles.samples=96;s.cycles.use_denoising=True;s.cycles.adaptive_threshold=.015
s.cycles.device='CPU'
s.render.threads_mode='FIXED';s.render.threads=8
s.render.film_transparent=False;s.render.resolution_percentage=100;s.render.resolution_x=1600;s.render.resolution_y=1910
s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGB'
s.render.filepath=str(root/f'native/{product}/assets/portrait-board.png')
bpy.ops.render.render(write_still=True)
print('PORTRAIT_RENDER_COMPLETE',product,flush=True)
