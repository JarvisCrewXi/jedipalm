"""Photograph rotary poses under the ORIGINAL pedal studio, then pack in Blender.

Six atlases preserve the lime-to-teal lighting at each pedal's actual location.
No image-editing library, invented shading, or runtime 3D renderer is involved.
"""
import bpy,math,sys
from pathlib import Path
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view
sys.path.insert(0,str(Path(__file__).resolve().parent))
from premium_hardware import materials,knob,studio,ANGLE,CENTRES
ROOT=Path(__file__).resolve().parents[3];OUT=ROOT/'native/lifeblood/assets';TMP=ROOT/'output/lifeblood-premium-poses';TMP.mkdir(exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(ROOT/'output/blender-lifeblood/JediPalm-Lifeblood-Pedals.blend'))
s=bpy.context.scene;s.render.engine='CYCLES';s.cycles.samples=128;s.cycles.use_denoising=True;s.cycles.adaptive_threshold=.008;s.render.use_persistent_data=True
try:
 p=bpy.context.preferences.addons['cycles'].preferences;p.compute_device_type='METAL';p.get_devices()
 for d in p.devices:d.use=d.type=='METAL'
 s.cycles.device='GPU'
except Exception:s.cycles.device='CPU'
# Keep the entire physical studio in reflection and shadow rays. Hiding it
# completely would make the isolated metallic caps brighter than the board.
for o in s.objects:
 o.visible_camera=False
 if any(k in o.name for k in ['/ knurled rim','/ machined knurl','/ black cap','/ cap insert','/ position marker','/ active light pipe']):o.hide_render=True
studio(s)
mats=materials();groups=[]
# One atlas per pedal, sampled at a real knob on that pedal so it carries that
# slot's share of the lime-to-teal side lighting. Offsets are taken from the
# board through CENTRES: hardcoding the world x is what let these fall a pedal
# out of step when the tuner was added at the head of the chain.
for i,dx,dy in [(0,0,-.62),(1,-.60,.85),(2,-.77,.91),(3,0,-1.06),(4,-.63,.89),(5,0,-.27)]:
 root,parts=knob('Pedal '+str(i),CENTRES[i]+dx,dy,.25,mats);groups.append((root,parts,'knob_'+str(i),.82))
root,parts=knob('Space large',CENTRES[5],.88,.48,mats);groups.append((root,parts,'knob_large',1.35))
# The frame has to reach the outermost pedal plus half a sprite: at ortho 16 it
# stopped at x=8, so the pedals at -8.5 and 8.5 rendered as empty sprites.
# Resolution tracks the scale so a sprite keeps PIXELS_PER_UNIT either way.
PIXELS_PER_UNIT=200;ORTHO=19;RES_X=round(ORTHO*PIXELS_PER_UNIT);RES_Y=900
assert max(abs(g[0].location.x) for g in groups)+max(g[3] for g in groups)/2<=ORTHO/2,'Pose camera is too narrow for the board'
cam=bpy.data.objects.new('Pose camera',bpy.data.cameras.new('Pose camera'));s.collection.objects.link(cam);s.camera=cam;cam.data.type='ORTHO';cam.data.ortho_scale=ORTHO
target=Vector((0,-.5,.715));cam.location=target+Vector((0,-25*math.sin(ANGLE),25*math.cos(ANGLE)));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler()
s.render.film_transparent=True;s.render.resolution_x=RES_X;s.render.resolution_y=RES_Y;s.render.resolution_percentage=100
s.use_nodes=True;nt=bpy.data.node_groups.new('Camera registered knob crops','CompositorNodeTree');s.compositing_node_group=nt
nt.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor');rl=nt.nodes.new('CompositorNodeRLayers');final=nt.nodes.new('NodeGroupOutput');nt.links.new(rl.outputs['Image'],final.inputs['Image'])
bpy.context.view_layer.update();cells={};outputs=[]
for root,parts,name,side in groups:
 uv=world_to_camera_view(s,cam,root.location);size=round(side*PIXELS_PER_UNIT);cells[name]=size
 c=nt.nodes.new('CompositorNodeCrop');nt.links.new(rl.outputs['Image'],c.inputs['Image']);c.inputs['X'].default_value=round(uv.x*RES_X-size/2);c.inputs['Y'].default_value=round(uv.y*RES_Y-size/2);c.inputs['Width'].default_value=size;c.inputs['Height'].default_value=size;c.inputs['Alpha Crop'].default_value=False
 f=nt.nodes.new('CompositorNodeOutputFile');f.directory=str(TMP);f.file_name=name+'_' ;item=f.file_output_items.new('RGBA','pose');item.override_node_format=True;item.format.file_format='OPEN_EXR';item.format.color_mode='RGBA';item.format.color_depth='16';nt.links.new(c.outputs['Image'],f.inputs['pose']);outputs.append((f,name))
for frame in range(64):
 s.frame_set(frame)
 for output,name in outputs:output.file_name=f'{name}_{frame:02d}'
 for root,parts,name,side in groups:root.rotation_euler.z=math.radians(220-260*frame/63)
 bpy.ops.render.render()
 print('POSE',frame,'COMPLETE',flush=True)
 if '--one' in sys.argv:break
if '--one' in sys.argv:sys.exit(0)

# Pack linear EXR crops with emissive, alpha-correct planes. Apply AgX once,
# matching the enclosure render exactly, and retain transparent sprite margins.
s.use_nodes=False;s.compositing_node_group=None
for o in list(s.objects):o.hide_render=True
s.render.engine='CYCLES';s.cycles.samples=1;s.cycles.use_denoising=False;s.cycles.adaptive_threshold=0
s.world=bpy.data.worlds.new('Atlas black world');s.world.use_nodes=True;s.world.node_tree.nodes.get('Background').inputs[1].default_value=0
cam.hide_render=False;cam.location=(0,0,15);cam.rotation_euler=(0,0,0);cam.data.ortho_scale=8;s.camera=cam
for name,size in cells.items():
 images=sorted(TMP.glob(name+'_??.exr'));assert len(images)==64,(name,len(images));planes=[]
 for index,path in enumerate(images):
  im=bpy.data.images.load(str(path),check_existing=False);im.alpha_mode='PREMUL'
  m=bpy.data.materials.new(name+' pose '+str(index));m.use_nodes=True;n=m.node_tree.nodes;l=m.node_tree.links;n.clear()
  tex=n.new('ShaderNodeTexImage');tex.image=im;tex.interpolation='Closest';em=n.new('ShaderNodeEmission');trans=n.new('ShaderNodeBsdfTransparent');mix=n.new('ShaderNodeMixShader');out=n.new('ShaderNodeOutputMaterial');l.new(tex.outputs['Color'],em.inputs['Color']);l.new(tex.outputs['Alpha'],mix.inputs[0]);l.new(trans.outputs[0],mix.inputs[1]);l.new(em.outputs[0],mix.inputs[2]);l.new(mix.outputs[0],out.inputs['Surface'])
  bpy.ops.mesh.primitive_plane_add(size=1,location=(index%8-3.5,3.5-index//8,0));plane=bpy.context.object;plane.data.materials.append(m);planes.append(plane)
 s.render.resolution_x=s.render.resolution_y=size*8;s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA';s.render.filepath=str(OUT/(name+'.png'));bpy.ops.render.render(write_still=True)
 for plane in planes:bpy.data.objects.remove(plane,do_unlink=True)
 print('ATLAS',name,'COMPLETE',flush=True)
print('PREMIUM_ATLASES_COMPLETE',flush=True)
