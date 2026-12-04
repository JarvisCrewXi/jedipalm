"""Render a front-facing interactive amp plate; preserve the approved original scene."""
from pathlib import Path
import bpy,json,math,sys
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view
ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'output/blender-monolith/studio-jedipalm-logo/JediPalm-Monolith.blend'
cinematic='--cinematic' in sys.argv
OUT=ROOT/'output/interactive-amp'/('cinematic' if cinematic else '.');OUT.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(SOURCE))
s=bpy.context.scene
s.render.engine='CYCLES';s.cycles.samples=128;s.cycles.use_denoising=True;s.cycles.adaptive_threshold=.015
pref=bpy.context.preferences.addons['cycles'].preferences;pref.compute_device_type='METAL';pref.get_devices()
for d in pref.devices:d.use=d.type=='METAL'
s.cycles.device='GPU';s.render.threads_mode='FIXED';s.render.threads=2
s.render.resolution_x=1800;s.render.resolution_y=900;s.render.resolution_percentage=100
s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA';s.render.film_transparent=True
for o in bpy.data.objects:
 if o.name=='Reflective physical studio floor' or 'floor spill' in o.name:o.hide_render=True
 if o.name.startswith('Knob index') or o.name.startswith('Mini meter segment'):o.hide_render=True
for image in bpy.data.images:
 if image.source=='MOVIE':image.filepath=str(SOURCE.parent/'lcd-content.mp4')
s['LCD content']=1;s.frame_set(1)
# Keep every tube part behind the perforated sheet, including the wider sockets.
tubePrefixes=('Bakelite valve socket','Socket chrome rim','Vacuum glass envelope','Rounded tube dome','Valve anode','Anode cooling rib','Heater wire','Mica support disc')
for o in bpy.data.objects:
 if o.name.startswith(tubePrefixes):o.location.y+=.065
 if o.name.startswith('Interior steel chamber'):o.location.y+=.16
tubeGlass=bpy.data.materials['Real tube glass'];tubeShader=tubeGlass.node_tree.nodes.get('Principled BSDF')
tubeShader.inputs['Base Color'].default_value=(.98,.965,.94,1)
tubeShader.inputs['Transmission Weight'].default_value=1
tubeShader.inputs['Roughness'].default_value=.035;tubeShader.inputs['IOR'].default_value=1.47
# A continuous thin-walled envelope avoids the old solid cylinder/dome overlap.
for old in [o for o in bpy.data.objects if o.name.startswith('Vacuum glass envelope')]:
 old.hide_render=True
 profile=[(.087,.095),(.101,.108),(.105,.13),(.105,.54),(.103,.594),(.096,.628),(.076,.657),(.044,.677),(.008,.687)]
 verts=[];faces=[];segments=64
 for radius,z in profile:
  for i in range(segments):
   angle=2*math.pi*i/segments;verts.append((radius*math.cos(angle),radius*math.sin(angle),z))
 for j in range(len(profile)-1):
  for i in range(segments):
   k=(i+1)%segments;faces.append((j*segments+i,j*segments+k,(j+1)*segments+k,(j+1)*segments+i))
 faces.append(tuple(reversed(range(segments))));faces.append(tuple((len(profile)-1)*segments+i for i in range(segments)))
 mesh=bpy.data.meshes.new('Thin blown vacuum glass');mesh.from_pydata(verts,[],faces);mesh.update()
 envelope=bpy.data.objects.new('Recessed vacuum tube / glass envelope',mesh);s.collection.objects.link(envelope)
 envelope.parent=old.parent;envelope.location=(old.location.x,old.location.y,0);mesh.materials.append(tubeGlass)
 for face in mesh.polygons:face.use_smooth=True
 wall=envelope.modifiers.new('Physical glass wall','SOLIDIFY');wall.thickness=.0016;wall.offset=-1
for o in bpy.data.objects:
 if o.name.startswith('Rounded tube dome'):o.hide_render=True
anode=bpy.data.materials['Brushed nickel valve plates'].node_tree.nodes.get('Principled BSDF')
anode.inputs['Base Color'].default_value=(.075,.080,.074,1);anode.inputs['Roughness'].default_value=.42
heater=bpy.data.materials['Heater amber glow'].node_tree.nodes.get('Principled BSDF')
heater.inputs['Base Color'].default_value=(.45,.075,.008,1)
heater.inputs['Emission Color'].default_value=(1,.20,.025,1);heater.inputs['Emission Strength'].default_value=9
socketMetal=bpy.data.materials['03 | Aged gunmetal'].copy();socketMetal.name='Tube socket / softly aged nickel'
socketShader=socketMetal.node_tree.nodes.get('Principled BSDF');socketShader.inputs['Base Color'].default_value=(.15,.14,.12,1);socketShader.inputs['Roughness'].default_value=.40
for o in bpy.data.objects:
 if o.name.startswith('Socket chrome rim'):o.data.materials[0]=socketMetal
# Small amber sources inside each tube illuminate its glass and nearby metal.
for socket in [o for o in bpy.data.objects if o.name.startswith('Bakelite valve socket')]:
 data=bpy.data.lights.new('Tube heater / warm amber','POINT');data.energy=.8;data.color=(1,.24,.035);data.shadow_soft_size=.045
 light=bpy.data.objects.new('Tube heater / warm amber',data);s.collection.objects.link(light)
 light.parent=socket.parent;light.location=(socket.location.x,socket.location.y-.045,.19)
bpy.context.view_layer.update()
grilleBack=max((o.matrix_world@Vector(v)).y for o in bpy.data.objects if o.name.startswith('Tube grille sheet') for v in o.bound_box)
for o in bpy.data.objects:
 if o.name.startswith(tubePrefixes+('Recessed vacuum tube /',)) and not o.hide_render:
  nearest=min((o.matrix_world@Vector(v)).y for v in o.bound_box)
  assert nearest>grilleBack+.02, f'{o.name} intersects the tube grille'
# Keep the fitted cover glass, with only a trace of studio reflection.
glass=bpy.data.materials['Anti-reflective LCD glass'];nodes=glass.node_tree.nodes
mix=nodes.new('ShaderNodeMixShader');mix.inputs[0].default_value=.025
clear=nodes.new('ShaderNodeBsdfTransparent')
glass.node_tree.links.new(clear.outputs[0],mix.inputs[1])
glass.node_tree.links.new(nodes.get('Principled BSDF').outputs[0],mix.inputs[2])
glass.node_tree.links.new(mix.outputs[0],nodes.get('Material Output').inputs['Surface'])
# The display emits its own media instead of reflecting the large front softbox.
lcd=bpy.data.materials['LCD | Switchable gas logo and video'];nodes=lcd.node_tree.nodes
screen=nodes.get('Principled BSDF');emission=nodes.new('ShaderNodeEmission')
lcd.node_tree.links.new(screen.inputs['Emission Color'].links[0].from_socket,emission.inputs['Color'])
emission.inputs['Strength'].default_value=1.05
lcd.node_tree.links.new(emission.outputs[0],nodes.get('Material Output').inputs['Surface'])
# Keep the leather midnight blue-teal under the colored rim lights.
leather=bpy.data.materials['01 | Midnight teal leather']
leatherRamp=leather.node_tree.nodes.get('Color Ramp.002').color_ramp
leatherRamp.elements[0].color=(.007,.018,.024,1)
leatherRamp.elements[1].color=(.022,.046,.058,1)
leatherShader=leather.node_tree.nodes.get('Principled BSDF')
leatherShader.inputs['Roughness'].default_value=.64
leatherShader.inputs['Specular IOR Level'].default_value=.18
c=s.camera;c.data.type='ORTHO';c.data.ortho_scale=5.12;c.data.dof.use_dof=False
c.location=(0,-12,1.15);c.rotation_euler=(Vector((0,0,1.15))-c.location).to_track_quat('-Z','Y').to_euler()
if cinematic:
 for o in bpy.data.objects:
  if o.type=='LIGHT' and not o.hide_render:o.data.energy*=.23
 for name,location,colour,energy in (
  ('Cinematic / lime left',(-3.8,-1.4,3.3),(.58,1.0,.12),260),
  ('Cinematic / teal right',(3.8,-1.3,3.1),(.025,.85,.72),310),
  # Half the power, twice the distance from the aim point (0, 0, 1.2).
  ('Cinematic / cool front fill',(0,-8,6.4),(.72,.84,1.0),100)):
  data=bpy.data.lights.new(name,'AREA');data.energy=energy;data.color=colour;data.shape='DISK';data.size=3.0
  light=bpy.data.objects.new(name,data);s.collection.objects.link(light);light.location=location
  light.rotation_euler=(Vector((0,0,1.2))-light.location).to_track_quat('-Z','Y').to_euler()
labels=['DRIVE','BASS','MID','TREBLE','DEPTH','PRESENCE','BITE','BOOST']
knobs=sorted([o for o in bpy.data.objects if o.name.startswith('Recessed control knob')],key=lambda o:o.location.x)
legends=sorted([o for o in bpy.data.objects if o.name.startswith('Control legend')],key=lambda o:o.location.x)
for o,label in zip(legends,labels):o.data.body=label;o.data.size*=1.3
# Larger control faces retain the original material and stationary studio highlights.
for i,o in enumerate(knobs):
 factor=1.0 if i in (0,7) else 1.32
 o.scale.x*=factor;o.scale.y*=factor
for o in bpy.data.objects:
 if o.name.startswith('Control socket'):
  i=int(o.name.rsplit('.',1)[1]) if '.' in o.name else 0
  factor=1.0 if i in (0,7) else 1.32;o.scale.x*=factor;o.scale.y*=factor
 if o.name.startswith('Illuminated control ring'):
  points=[p for spline in o.data.splines for p in spline.points]
  centre=sum((p.co.xyz for p in points),Vector())/len(points)
  for p in points:
   p.co.x=centre.x+(p.co.x-centre.x)*.87
   p.co.z=centre.z+(p.co.z-centre.z)*.87
  o.data.bevel_depth*=.87
# The charcoal marble finish stays recessed behind the leather lip.
plate=bpy.data.objects['Front panel inset'];plate.dimensions=(4.27,.026,.505);plate.location.y=-.937
metal=bpy.data.materials.new('Interactive / satin inset control plate');metal.use_nodes=True
shader=metal.node_tree.nodes.get('Principled BSDF');shader.inputs['Base Color'].default_value=(.0015,.0025,.0035,1);shader.inputs['Metallic'].default_value=0;shader.inputs['Roughness'].default_value=.58;shader.inputs['Specular IOR Level'].default_value=.10
plate.data.materials.clear();plate.data.materials.append(metal)
marble=metal.copy();marble.name='Interactive / charcoal gray marble inset';plate.data.materials[0]=marble
nodes=marble.node_tree.nodes;links=marble.node_tree.links;shader=nodes.get('Principled BSDF')
shader.inputs['Roughness'].default_value=.56;shader.inputs['Specular IOR Level'].default_value=.18
coords=nodes.new('ShaderNodeTexCoord')
mapping=nodes.new('ShaderNodeVectorMath');mapping.operation='MULTIPLY';mapping.inputs[1].default_value=(8.45,.052,1)
links.new(coords.outputs['Generated'],mapping.inputs[0])
# Folded mineral bands give the dark marble flowing veins rather than cracks.
flow=nodes.new('ShaderNodeTexNoise');flow.inputs['Scale'].default_value=2.2;flow.inputs['Detail'].default_value=5;flow.inputs['Roughness'].default_value=.65
links.new(mapping.outputs['Vector'],flow.inputs['Vector'])
stone=nodes.new('ShaderNodeValToRGB');ramp=stone.color_ramp;ramp.interpolation='EASE'
ramp.elements[0].position=.20;ramp.elements[0].color=(.009,.011,.014,1)
ramp.elements[1].position=.80;ramp.elements[1].color=(.018,.022,.026,1)
for position,colour in [(.44,(.028,.033,.038,1)),(.54,(.042,.047,.052,1)),(.565,(.075,.080,.087,1)),(.59,(.027,.032,.037,1))]:
 ramp.elements.new(position).color=colour
links.new(flow.outputs['Fac'],stone.inputs[0]);links.new(stone.outputs['Color'],shader.inputs['Base Color'])
fine=nodes.new('ShaderNodeTexNoise');fine.inputs['Scale'].default_value=85;fine.inputs['Detail'].default_value=3
links.new(mapping.outputs['Vector'],fine.inputs['Vector'])
bump=nodes.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.08;bump.inputs['Distance'].default_value=.004
links.new(fine.outputs['Fac'],bump.inputs['Height']);links.new(bump.outputs['Normal'],shader.inputs['Normal'])

for o in bpy.data.objects:
 if o.name.startswith('Recessed control knob'):o.location.y-=.03
 elif o.name.startswith('Control socket'):o.location.y-=.11
 elif o.name.startswith('Illuminated control ring'):o.location.y-=.05
 elif o.name.startswith('Control legend'):o.location.y-=.15
 elif o.name.startswith(('Instrument jack','Polished socket')) and o.location.x<0:o.location.y-=.13
 if o.name.startswith(('Quarter-inch','Meter mini display','Mini meter segment')):o.hide_render=True
bpy.context.view_layer.update()
def project(p):
 q=world_to_camera_view(s,c,Vector(p));return [q.x*1800,(1-q.y)*900]
controls=[]
for i,o in enumerate(knobs):
 centre=o.matrix_world.translation.copy();centre.y=-1.016
 radius=.11 if i in (0,7) else .076*1.32
 controls.append(dict(name=labels[i],center=project(centre),right=project(centre+Vector((radius,0,0))),top=project(centre+Vector((0,0,radius)))))
# Compact round power switches with separate illuminated rims.
buttons=[];buttonMats=[]
for i,x in enumerate((1.62,1.90)):
 bpy.ops.mesh.primitive_cylinder_add(vertices=64,radius=.075,depth=.035,location=(x,-.986,.62),rotation=(math.pi/2,0,0))
 o=bpy.context.object;o.name='Interactive / channel '+str(i+2);o.data.materials.append(metal);buttons.append(o)
 bevel=o.modifiers.new('Soft machined button edges','BEVEL');bevel.width=.006;bevel.segments=4
 bpy.ops.mesh.primitive_torus_add(major_segments=64,minor_segments=12,major_radius=.079,minor_radius=.006,location=(x,-1.008,.62),rotation=(math.pi/2,0,0))
 rim=bpy.context.object;rim.name='Interactive / power rim '+str(i+2)
 mat=metal.copy();mat.name='Interactive / channel lamp '+str(i+2);rim.data.materials.append(mat);buttonMats.append(mat)
def setEmission(mat,colour,strength):
 for n in mat.node_tree.nodes:
  if n.type=='BSDF_PRINCIPLED':
   for key in ('Base Color','Emission Color'):
    for link in list(n.inputs[key].links):mat.node_tree.links.remove(link)
    n.inputs[key].default_value=colour
   n.inputs['Emission Strength'].default_value=strength
  elif n.type=='EMISSION':n.inputs['Color'].default_value=colour;n.inputs['Strength'].default_value=strength
setEmission(buttonMats[0],(.58,.95,.10,1),3.0)
setEmission(buttonMats[1],(.024,.032,.034,1),0)
bpy.context.view_layer.update()
# Measure the visible silhouette, rather than the scene's oversized curve bounds.
s.render.filepath=str(OUT/'amp-framing.png');bpy.ops.render.render(write_still=True)
import numpy as np
framing=bpy.data.images.load(s.render.filepath,check_existing=False)
pixels=np.empty(1800*900*4,dtype=np.float32);framing.pixels.foreach_get(pixels)
yy,xx=np.where(pixels.reshape(900,1800,4)[:,:,3]>.05)
assert len(xx)>0 and xx.min()>0 and xx.max()<1799 and yy.min()>0 and yy.max()<899,'Framing pass clips the amplifier'
units=c.data.ortho_scale/1800
c.location.x+=((xx.min()+xx.max()+1)/2-900)*units
c.location.z+=((yy.min()+yy.max()+1)/2-450)*units
c.data.ortho_scale=(xx.max()-xx.min()+5)*units
c.rotation_euler=(Vector((c.location.x,0,c.location.z))-c.location).to_track_quat('-Z','Y').to_euler()
bpy.context.view_layer.update()
controls=[]
for i,o in enumerate(knobs):
 centre=o.matrix_world.translation.copy();centre.y=-1.016
 radius=.11 if i in (0,7) else .076*1.32
 controls.append(dict(name=labels[i],center=project(centre),right=project(centre+Vector((radius,0,0))),top=project(centre+Vector((0,0,radius)))))
# Each hot window is registered to the same camera and cropped at the retaining frame.
frames=sorted([o for o in bpy.data.objects if o.name.startswith('Bolted tube grille retaining frame')],key=lambda o:o.matrix_world.translation.x)
glowRegions=[]
for frame in frames:
 points=[project(frame.matrix_world@Vector(v)) for v in frame.bound_box]
 x=max(0,math.floor(min(p[0] for p in points))-3);y=max(0,math.floor(min(p[1] for p in points))-3)
 right=min(1800,math.ceil(max(p[0] for p in points))+3);bottom=min(900,math.ceil(max(p[1] for p in points))+3)
 glowRegions.append([x,y,right-x,bottom-y])
assert len(glowRegions)==2
metadata=dict(width=1800,height=900,controls=controls,channels=[project(o.matrix_world.translation) for o in buttons],tubeGlowRegions=glowRegions)
(OUT/'controls.json').write_text(json.dumps(metadata,indent=2))
header='#pragma once\n#include <array>\nnamespace monolith {\nstruct AmpControlPosition { float x,y,rx,ry; };\ninline constexpr std::array<AmpControlPosition,8> ampControlPositions{{\n'
for control in controls:
 x,y=control['center'];rx=control['right'][0]-x;ry=y-control['top'][1]
 header+=' {'+','.join(f'{v:.8f}f' for v in (x/1800,y/900,rx/1800,ry/900))+'},\n'
header+='}};\ninline constexpr std::array<std::array<float,2>,2> ampChannelPositions{{\n'
for x,y in metadata['channels']:header+=' {'+f'{x/1800:.8f}f,{y/900:.8f}f'+'},\n'
header+='}};\ninline constexpr std::array<std::array<int,4>,2> ampTubeGlowRegions{{\n'
for region in glowRegions:header+=' {'+','.join(str(v) for v in region)+'},\n'
header+='}};\n}\n'
(ROOT/'native/InteractiveAmpLayout.h').write_text(header)
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Monolith-Interactive.blend'))
# Separate heater materials allow the two physical pairs to be lit independently.
heaters=[[],[]]
for o in bpy.data.objects:
 if o.name.startswith('Heater wire'):
  side=0 if sum((o.matrix_world@Vector(v)).x for v in o.bound_box)<0 else 1
  material=o.data.materials[0].copy();o.data.materials[0]=material
  heaters[side].append(material.node_tree.nodes.get('Principled BSDF'))
lamps=[[],[]]
for o in bpy.data.objects:
 if o.type=='LIGHT' and o.name.startswith('Tube heater / warm amber'):
  lamps[0 if o.matrix_world.translation.x<0 else 1].append((o,o.data.energy,o.location.copy()))
assert all(heaters) and all(lamps)
def renderChannel(channel):
 s.render.use_border=False;s.render.use_crop_to_border=False
 s.render.filepath=str(OUT/f'amp-ch{channel}.png');bpy.ops.render.render(write_still=True)
 for side,name in enumerate(('drive','boost')):
  # AgX compresses hot filament highlights: doubling emission alone was barely visible.
  # Increase local reflected warmth as well so the high setting reads at native UI size.
  for shader in heaters[side]:shader.inputs['Emission Strength'].default_value=54
  # Lift the high-setting warmth into the glass body; the baseline remains untouched.
  for lamp,energy,position in lamps[side]:
   lamp.data.energy=energy*64;lamp.location=position+Vector((0,-.035,.20))
  x,y,w,h=glowRegions[side]
  s.render.use_border=True;s.render.use_crop_to_border=True
  s.render.border_min_x=x/1800;s.render.border_max_x=(x+w)/1800
  s.render.border_min_y=(900-y-h)/900;s.render.border_max_y=(900-y)/900
  s.render.filepath=str(OUT/f'monolith-tubes-{name}-ch{channel}.png');bpy.ops.render.render(write_still=True)
  for shader in heaters[side]:shader.inputs['Emission Strength'].default_value=9
  for lamp,energy,position in lamps[side]:lamp.data.energy=energy;lamp.location=position
 s.render.use_border=False;s.render.use_crop_to_border=False
renderChannel(2)
pink=(.95,.025,.35,1)
for m in bpy.data.materials:
 if m.use_nodes and any(w in m.name.lower() for w in ('led','neon','lime','cyan','ring','glow')) and 'lcd' not in m.name.lower() and 'heater' not in m.name.lower():
  for n in m.node_tree.nodes:
   if n.type=='BSDF_PRINCIPLED' and n.inputs['Emission Strength'].default_value>0:setEmission(m,pink,n.inputs['Emission Strength'].default_value*1.8);break
setEmission(buttonMats[0],(.024,.032,.034,1),0)
setEmission(buttonMats[1],pink,3.0)
renderChannel(3)
print('INTERACTIVE AMP RENDERS COMPLETE')
