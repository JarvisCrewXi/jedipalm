"""Polished steel upper panels using Lifeblood's original machined material."""
from pathlib import Path
import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'output/monolith-premium-panels';OUT.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
with bpy.data.libraries.load(str(ROOT/'output/blender-lifeblood/JediPalm-Lifeblood-Pedals.blend'),link=False) as (source,target):
 target.materials=['Machined nickel / fine tool marks','Black oxide steel']
steel=bpy.data.materials['Machined nickel / fine tool marks']
dark=bpy.data.materials['Black oxide steel']
s=bpy.context.scene;s.render.engine='CYCLES';s.cycles.samples=192;s.cycles.use_denoising=True
try:
 prefs=bpy.context.preferences.addons['cycles'].preferences;prefs.compute_device_type='METAL';prefs.get_devices()
 for d in prefs.devices:d.use=d.type=='METAL'
 s.cycles.device='GPU'
except Exception:s.cycles.device='CPU'
s.world=bpy.data.worlds.new('Panel studio');s.world.use_nodes=True
s.world.node_tree.nodes['Background'].inputs[0].default_value=(.13,.17,.18,1)
s.world.node_tree.nodes['Background'].inputs[1].default_value=.35
s.view_settings.view_transform='AgX'
def box(name,loc,dim,material,bevel):
 bpy.ops.mesh.primitive_cube_add(size=1,location=loc);o=bpy.context.object;o.name=name;o.dimensions=dim
 bpy.ops.object.transform_apply(location=False,rotation=False,scale=True);o.data.materials.append(material)
 b=o.modifiers.new('Polished rounded edge','BEVEL');b.width=bevel;b.segments=6
 o.modifiers.new('Face normals','WEIGHTED_NORMAL');return o
for i in range(3):
 x=1.4+2.88*i
 box('Panel chassis '+str(i),(x,-.015,-.025),(2.80,2.03,.10),dark,.045)
 box('Polished steel cover '+str(i),(x,0,.026),(2.77,2.00,.055),steel,.036)
 for dx in (-1.29,1.29):
  for y in (-.90,.90):
   bpy.ops.mesh.primitive_cylinder_add(vertices=32,radius=.026,depth=.008,location=(x+dx,y,.058))
   o=bpy.context.object;o.name='Flush steel fastener';o.data.materials.append(steel)
   box('Fastener slot',(x+dx,y,.063),(.031,.006,.002),dark,.002)
for name,loc,colour,power,size in (
 ('Lime left',(-2,-1,3),(.58,1,.16),280,4),
 ('Teal right',(10,-1,3),(.045,.85,.74),320,4),
 ('Silver softbox',(4.28,3.5,5),(.85,.94,1),90,5)):
 light=bpy.data.lights.new(name,'AREA');light.energy=power*.5;light.color=colour;light.shape='RECTANGLE';light.size=size;light.size_y=2
 o=bpy.data.objects.new(name,light);s.collection.objects.link(o)
 o.location=Vector((4.28,0,0))+2*(Vector(loc)-Vector((4.28,0,0)))
 o.rotation_euler=(Vector((4.28,0,0))-o.location).to_track_quat('-Z','Y').to_euler()
camera=bpy.data.objects.new('Registered panel camera',bpy.data.cameras.new('Panel camera'));s.collection.objects.link(camera)
camera.location=(4.28,0,10);camera.data.type='ORTHO';camera.data.ortho_scale=8.68;s.camera=camera
s.render.resolution_x=1736;s.render.resolution_y=430;s.render.resolution_percentage=100
s.render.film_transparent=True;s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA'
s.render.filepath=str(ROOT/'native/assets/monolith-steel-panels.png')
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Monolith-Steel-Panels.blend'))
bpy.ops.render.render(write_still=True)

# A single steel deck surrounds both cabinet LCDs and the reverb row.
for o in list(s.objects):
 if o.type=='MESH':bpy.data.objects.remove(o,do_unlink=True)
box('Cabinet and reverb chassis',(4.28,-.015,-.025),(8.58,2.28,.10),dark,.045)
box('Cabinet and reverb steel cover',(4.28,0,.026),(8.55,2.25,.055),steel,.036)
s.render.resolution_x=1736;s.render.resolution_y=480
s.render.filepath=str(ROOT/'native/assets/monolith-cabinet-plate.png')
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Monolith-Cabinet-Reverb-Plate.blend'))
bpy.ops.render.render(write_still=True)

# Matching steel input/output rails, registered to the full-height side strips.
for o in list(s.objects):
 if o.type=='MESH':bpy.data.objects.remove(o,do_unlink=True)
for x in (.28,9.72):
 box('Steel meter rail',(x,0,.026),(.56,10.74,.08),steel,.025)
for name,loc,power in [('Lime left',(-2,-3,6),650),('Teal right',(12,-3,6),740),('Silver softbox',(5,7,8),180)]:
 o=bpy.data.objects[name];o.location=Vector((5,0,0))+2*(Vector(loc)-Vector((5,0,0)))
 o.data.energy=power*.5;o.data.size=9;o.data.size_y=9
 o.rotation_euler=(Vector((5,0,0))-o.location).to_track_quat('-Z','Y').to_euler()
# A soft gray reflection card keeps the lower rails near the adjacent deck's tone.
flagMaterial=bpy.data.materials.new('Soft gray studio reflection card');flagMaterial.use_nodes=True
shader=flagMaterial.node_tree.nodes.get('Principled BSDF')
shader.inputs['Base Color'].default_value=(.18,.21,.20,1);shader.inputs['Roughness'].default_value=1
nodes=flagMaterial.node_tree.nodes;links=flagMaterial.node_tree.links
coords=nodes.new('ShaderNodeTexCoord');axis=nodes.new('ShaderNodeSeparateXYZ');links.new(coords.outputs['Generated'],axis.inputs[0])
tint=nodes.new('ShaderNodeValToRGB');tint.color_ramp.elements[0].position=.16;tint.color_ramp.elements[0].color=(.17,.24,.10,1)
tint.color_ramp.elements[1].position=.84;tint.color_ramp.elements[1].color=(.085,.32,.285,1)
links.new(axis.outputs['X'],tint.inputs[0]);links.new(tint.outputs['Color'],shader.inputs['Emission Color']);shader.inputs['Emission Strength'].default_value=.5
flag=box('Lower rail reflection flag',(5,-8,4),(14,4,.015),flagMaterial,.005)
flag.visible_camera=False
camera.location=(5,0,15);camera.data.ortho_scale=10.74
s.render.resolution_x=2000;s.render.resolution_y=2148
s.render.filepath=str(ROOT/'native/assets/monolith-steel-rails.png')
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Monolith-Steel-Rails.blend'))
bpy.ops.render.render(write_still=True)
