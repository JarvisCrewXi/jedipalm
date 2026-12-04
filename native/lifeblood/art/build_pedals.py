"""Editable Lifeblood pedal concepts. Blender 5.2; no changes to installed audio code.
Run: Blender --background --python build_pedals.py -- preview|final
"""
import bpy, math, random, sys
from pathlib import Path
from mathutils import Vector
ROOT=Path(__file__).resolve().parents[3]
OUT=ROOT/'output/blender-lifeblood';OUT.mkdir(exist_ok=True,parents=True)
MODE=sys.argv[sys.argv.index('--')+1] if '--' in sys.argv else 'preview'
random.seed(26)
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene
s.render.engine='CYCLES';s.cycles.samples=64 if MODE=='preview' else 256
s.cycles.use_denoising=True;s.cycles.adaptive_threshold=.025 if MODE=='preview' else .009
try:
 prefs=bpy.context.preferences.addons['cycles'].preferences;prefs.compute_device_type='METAL';prefs.get_devices()
 for d in prefs.devices:d.use=d.type=='METAL'
 s.cycles.device='GPU'
except Exception:s.cycles.device='CPU'
s.render.resolution_percentage=100;s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA'
s.render.image_settings.color_depth='8';s.render.film_transparent=False
s.world=bpy.data.worlds.new('Dark studio');s.world.use_nodes=True;s.world.node_tree.nodes['Background'].inputs[0].default_value=(.018,.03,.035,1);s.world.node_tree.nodes['Background'].inputs[1].default_value=.13
s.view_settings.view_transform='AgX'
s.render.fps=24
font=bpy.data.fonts.load(str(ROOT/'website/public/fonts/oxanium-variable.ttf'))
heavy=bpy.data.fonts.load(str(ROOT/'website/public/fonts/anton.ttf'))
font.pack();heavy.pack()
collection=None;origin=0;members=[]
def objfinish(o,name,mat):
 o.name=name
 if collection:
  for c in list(o.users_collection):c.objects.unlink(o)
  collection.objects.link(o);members.append(o)
 if mat:o.data.materials.append(mat)
 return o

def metal(name,col,rough=.3,metallic=.85,grain=True):
 m=bpy.data.materials.new(name);m.use_nodes=True;n=m.node_tree.nodes;l=m.node_tree.links;p=n.get('Principled BSDF');p.inputs['Base Color'].default_value=(*col,1);p.inputs['Metallic'].default_value=metallic;p.inputs['Roughness'].default_value=rough
 if grain:
  tc=n.new('ShaderNodeTexCoord');stretch=n.new('ShaderNodeVectorMath');stretch.operation='MULTIPLY';stretch.inputs[1].default_value=(5,190,12);l.new(tc.outputs['Object'],stretch.inputs[0]);noise=n.new('ShaderNodeTexNoise');noise.inputs['Scale'].default_value=13;noise.inputs['Detail'].default_value=2;l.new(stretch.outputs[0],noise.inputs['Vector']);b=n.new('ShaderNodeBump');b.inputs['Strength'].default_value=.14;b.inputs['Distance'].default_value=.0008;l.new(noise.outputs['Fac'],b.inputs['Height']);l.new(b.outputs[0],p.inputs['Normal']);r=n.new('ShaderNodeMapRange');r.inputs['To Min'].default_value=max(.1,rough-.07);r.inputs['To Max'].default_value=rough+.065;l.new(noise.outputs['Fac'],r.inputs['Value']);l.new(r.outputs['Result'],p.inputs['Roughness'])
 return m
steel=metal('Machined nickel / fine tool marks',(.38,.44,.45),.235)
darksteel=metal('Black oxide steel',(.022,.031,.036),.31)
black=metal('Soft black rubber',(.009,.012,.013),.62,.02,False)
face=metal('Fine blasted graphite face',(.009,.015,.017),.40,.48)
white=metal('Warm silver screen print',(.60,.70,.68),.44,.25,False)
mute=metal('Subdued screen print',(.19,.29,.29),.48,.3,False)
limeink=metal('Lime silk-screen',(.51,.72,.15),.42,.2,False)
tealink=metal('Teal silk-screen',(.12,.60,.53),.42,.2,False)
bodymats=[metal('TUNER / deep petrol anodised aluminium',(.010,.032,.038),.39,.48),metal('PREAMP / petrol anodised aluminium',(.011,.037,.040),.39,.48),metal('DYNAMICS / gunmetal anodised aluminium',(.022,.028,.028),.42,.5),metal('ECHO / dark teal anodised aluminium',(.012,.052,.055),.38,.48),metal('SPACE / midnight blue titanium',(.018,.030,.048),.36,.53),metal('EQ / smoked petrol titanium',(.013,.033,.036),.38,.48)]
def emit(name,col,strength):
 m=metal(name,col,.27,.12,False);p=m.node_tree.nodes.get('Principled BSDF');p.inputs['Emission Color'].default_value=(*col,1);p.inputs['Emission Strength'].default_value=strength;return m
lime=emit('Lime phosphor / recessed diffusers',(.42,1,.07),3)
teal=emit('Teal phosphor / recessed diffusers',(.025,.86,.64),3)
softlime=emit('Lime LCD graphics',(.49,.8,.15),1.3)
softteal=emit('Teal LCD graphics',(.045,.62,.48),1.3)
# Flat emissive pixels sit below the optical covers, not reflective wires above them.
for material,col in [(softlime,(.49,.8,.15,1)),(softteal,(.045,.62,.48,1))]:
 nodes=material.node_tree.nodes;links=material.node_tree.links;nodes.clear();output=nodes.new('ShaderNodeOutputMaterial');emission=nodes.new('ShaderNodeEmission');emission.inputs['Color'].default_value=col;emission.inputs['Strength'].default_value=1.3;links.new(emission.outputs[0],output.inputs['Surface'])
glass=metal('Optical smoked glass',(.002,.006,.007),.23,.0,False);p=glass.node_tree.nodes.get('Principled BSDF');p.inputs['Coat Weight'].default_value=.12;p.inputs['Coat Roughness'].default_value=.22;p.inputs['Specular IOR Level'].default_value=.25;p.inputs['Transmission Weight'].default_value=1;p.inputs['Base Color'].default_value=(.82,.94,.93,1);p.inputs['Roughness'].default_value=.12

def box(name,loc,dim,mat,bev=.025):
 bpy.ops.mesh.primitive_cube_add(size=1,location=(loc[0]+origin,loc[1],loc[2]));o=objfinish(bpy.context.object,name,mat);o.dimensions=dim;bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
 if bev:
  b=o.modifiers.new('Machined edge radius','BEVEL');b.width=bev;b.segments=4
  n=o.modifiers.new('Weighted corner normals','WEIGHTED_NORMAL')
 return o

def cyl(name,loc,r,depth,mat,verts=64,rot=None):
 bpy.ops.mesh.primitive_cylinder_add(vertices=verts,radius=r,depth=depth,location=(origin+loc[0],loc[1],loc[2]));o=objfinish(bpy.context.object,name,mat)
 if rot:o.rotation_euler=rot
 b=o.modifiers.new('Turned edge','BEVEL');b.width=min(.009,depth*.18);b.segments=3
 for f in o.data.polygons:f.use_smooth=len(f.vertices)==4
 o.modifiers.new('Weighted normals','WEIGHTED_NORMAL');return o

def line(name,pts,r,mat):
 c=bpy.data.curves.new(name,'CURVE');c.dimensions='3D';c.resolution_u=12;c.bevel_depth=r;c.bevel_resolution=3;sp=c.splines.new('POLY');sp.points.add(len(pts)-1)
 for p,co in zip(sp.points,pts):p.co=(*co,1)
 o=bpy.data.objects.new(name,c);bpy.context.collection.objects.link(o);o.location.x=origin;return objfinish(o,name,mat)

def arc(name,x,y,z,r,a,b,mat,width=.008):
 return line(name,[(x+r*math.cos(t),y+r*math.sin(t),z) for t in [a+(b-a)*i/100 for i in range(101)]],width,mat)

def txt(name,text,x,y,size=.11,mat=white,z=.687,heavyfont=False):
 c=bpy.data.curves.new(name,'FONT');c.body=text;c.font=heavy if heavyfont else font;c.size=size;c.align_x='CENTER';c.align_y='CENTER';c.extrude=.0001;c.resolution_u=8;o=bpy.data.objects.new(name,c);bpy.context.collection.objects.link(o);o.location=(origin+x,y,z);return objfinish(o,name,mat)

def screw(x,y,z=.71):
 cyl('Countersunk fastener / black washer',(x,y,z-.01),.064,.025,darksteel)
 cyl('Stainless countersunk screw',(x,y,z+.005),.045,.016,steel)
 a=box('Screw driver recess',(x,y,z+.014),(.056,.009,.002),black,.002);b=box('Cross recess',(x,y,z+.014),(.009,.044,.002),black,.002)

def knob(label,x,y,r=.25,value=.5,accent=lime):
 cyl(label+' / recessed socket',(x,y,.69),r+.061,.021,black)
 arc(label+' / dark light pipe',x,y,.709,r+.034,0,2*math.pi,darksteel,.016)
 # The model separates the lit segment from its unlit housing for a later UI export.
 o=arc(label+' / active light pipe',x,y,.715,r+.034,math.radians(-220),math.radians(-220+260*value),accent,.009);o['control']=label;o['normalized_value']=value
 cyl(label+' / knurled rim',(x,y,.78),r,.13,steel)
 vertices=[];faces=[]
 for j in range(40):
  t=2*math.pi*j/40;start=len(vertices)
  for zz in [-.042,.042]:
   for xx,yy in [(-.0065,-.010),(.0065,-.010),(.0065,.010),(-.0065,.010)]:vertices.append((x+math.cos(t)*(r+xx)-math.sin(t)*yy,y+math.sin(t)*(r+xx)+math.cos(t)*yy,.782+zz))
  for f in [(0,1,2,3),(4,7,6,5),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)]:faces.append(tuple(start+k for k in f))
 mesh=bpy.data.meshes.new(label+' knurl mesh');mesh.from_pydata(vertices,[],faces);o=bpy.data.objects.new(label+' / machined knurl',mesh);bpy.context.collection.objects.link(o);o.location.x=origin;objfinish(o,o.name,darksteel)
 bevel=o.modifiers.new('Micro chamfer','BEVEL');bevel.width=.002;bevel.segments=2
 cyl(label+' / black cap',(x,y,.844),r*.9,.05,darksteel)
 cyl(label+' / cap insert',(x,y,.871),r*.74,.007,face)
 a=math.radians(-220+260*value);line(label+' / position marker',[(x+math.cos(a)*r*.45,y+math.sin(a)*r*.45,.879),(x+math.cos(a)*r*.76,y+math.sin(a)*r*.76,.879)],.009,accent)
 txt(label+' legend',label.upper(),x,y+r+.155,.115,z=.687)

def fader(label,x,y,value=.5):
 box(label+' / slot',(x,y,.692),(.068,.52,.012),black,.022)
 for j in range(5):box(label+' / graduation',(x+.10,y-.22+j*.11,.702),(.048,.006,.004),mute,.001)
 yy=y+(value-.5)*.42
 box(label+' / brushed slider',(x,yy,.731),(.25,.105,.066),steel,.013)
 box(label+' / inset phosphor',(x,yy-.014,.767),(.14,.014,.006),softteal,.004)
 txt(label+' EQ label',label,x,y+.41,.10)
 txt(label+' zero reference','0',x+.18,y,.065,mute)

def foot(x=0,y=-1.90,accent=lime):
 cyl('Footswitch mounting washer',(x,y,.71),.25,.043,darksteel)
 arc('Footswitch recessed status ring',x,y,.744,.213,0,math.pi*2,accent,.012)
 cyl('Footswitch hex nut',(x,y,.754),.172,.07,steel,6)
 cyl('Footswitch steel barrel',(x,y,.837),.112,.13,steel)
 cyl('Footswitch stainless cap',(x,y,.913),.183,.065,steel)
 cyl('Footswitch brushed touch surface',(x,y,.948),.154,.011,steel)
 txt('Active footswitch legend','ENGAGE',x,y-.34,.085,mute)

def display(name,x,y,w,h):
 box(name+' / inset perimeter',(x,y,.69),(w+.065,h+.065,.025),black,.045)
 box(name+' / smoked glass',(x,y,.71),(w,h,.022),glass,.04)
 return .701

def lower_lcd(name):
 # Shared glass size, bezel, height and location for the four effects pedals.
 return display(name,0,-1.40,2.10,.42)

def brand():
 # Small engraved brand plaque: coherent type and capsule detail without a bitmap decal.
 txt('JediPalm laser engraving','J E D I P A L M',0,2.18,.105,white)
 line('Brand upper stroke',[(-.57,2.28,.697),(.57,2.28,.697)],.0025,mute)

def jacks(w):
 for x,sgn in [(-w/2,-1),(w/2,1)]:
  rot=(0,math.pi/2,0);cyl('Quarter inch jack flange',(x+sgn*.04,.91,.35),.15,.085,steel,rot=rot);cyl('Quarter inch dark bore',(x+sgn*.088,.91,.35),.096,.01,black,rot=rot);cyl('Jack interior contact',(x+sgn*.095,.91,.35),.063,.008,darksteel,rot=rot)
 cyl('9V power socket',(0,2.57,.34),.10,.06,darksteel,rot=(math.pi/2,0,0));cyl('DC socket interior',(0,2.606,.34),.057,.008,black,rot=(math.pi/2,0,0))

def housing(i,w=2.8):
 # Real layered housing, rubber bottom, recessed panel and independently modelled LED lenses.
 box('Anti-slip rubber sole',(0,0,.065),(w-.12,4.98,.10),black,.10)
 box('Lower cast aluminium tray',(0,0,.175),(w,5.10,.17),darksteel,.13)
 box('Anodised metal enclosure',(0,0,.42),(w,5.10,.44),bodymats[i],.14)
 box('Recessed gasket seam',(0,0,.628),(w-.105,4.97,.036),black,.105)
 box('Milled instrument face',(0,0,.65),(w-.15,4.92,.07),bodymats[i],.10)
 for x in [-w/2+.15,w/2-.15]:
  for y in [-2.32,2.32]:screw(x,y)
 # Straight diffuser bars end before the four corner protectors.
 col=[lime,lime,lime,teal,teal,teal][i]
 for side in [-1,1]:
  box('Recessed side light lens',(side*(w/2-.105),0,.658),(.021,3.98,.018),col,.008)
 box('Recessed front diffused light bar',(0,-2.548,.35),(w-.62,.022,.039),col,.008)
 box('Recessed top diffused light bar',(0,2.405,.694),(w-.74,.037,.018),col,.008)
 for y in [-2.47,2.47]:box('Protective brushed end rail',(0,y,.675),(w-.52,.036,.032),darksteel,.012)
 jacks(w);brand()
 txt('Series serial',f'JP / LB-0{SLOT[i]+1}',-.72,-2.18,.074,mute)
 txt('Collection', 'LIFEBLOOD',.70,-2.18,.074,mute)
 return col

pedals=[]
# Visual order is TUNER, PREAMP, DYNAMICS, EQ, ECHO, SPACE; SLOT maps each
# build index to that left-to-right position so serials match print_labels.
SLOT=[0,1,2,4,5,3]
for i,(name,x) in enumerate(zip(['TUNER','PREAMP','DYNAMICS','ECHO','SPACE','EQ'],[-8.5,-5.1,-1.7,5.1,8.5,1.7])):
 collection=bpy.data.collections.new(f'{SLOT[i]+1:02d} {name} / editable pedal');s.collection.children.link(collection);origin=x;members=[]
 col=housing(i,3.15 if i==5 else 2.9 if i==2 else 2.8)
 txt('Pedal name',name,0,1.81,.31,white,heavyfont=True)
 txt('Function subtitle',['CHROMATIC TUNER / DI','HARMONIC COLOUR / PREAMP','COMPRESSION / SUSTAIN','WARM ECHO / CLEAR DELAY','ROOM / PLATE / CHURCH','SCULPT / PARAMETRIC EQ'][i],0,1.51,.082,mute)
 if i==0:
  # First in the chain and the only stage that reads the raw DI. One large
  # needle screen, a reference knob, and a mute/thru rail.
  z=display('Tuner needle LCD',0,.74,2.30,1.44)
  txt('Tuner display title','CHROMATIC  /  28-1400 Hz',0,1.30,.065,mute,z+.004)
  txt('Tuner preview note','E2',0,.80,.42,softlime,z+.008)
  txt('Tuner preview cents','0.0 cents  /  82.4 Hz',0,.44,.062,mute,z+.006)
  line('Tuner needle rail',[(-.96,.10,z+.004),(.96,.10,z+.004)],.010,mute)
  line('Tuner needle centre tick',[(0,.02,z+.005),(0,.18,z+.005)],.005,mute)
  line('Tuner needle indicator',[(0,.03,z+.007),(0,.17,z+.007)],.010,softlime)
  txt('Tuner needle verdict','IN TUNE',0,-.12,.070,softlime,z+.006)
  knob('Reference',0,-.62,.25,.5,col)
  box('Tuner mute rail',(0,-1.42,.697),(2.06,.36,.035),face,.045)
  for label,mx,selected in [('MUTE',-.50,True),('THRU',.50,False)]:
   txt('Tuner mute '+label,label,mx,-1.42,.081,limeink if selected else mute,z=.719)
  box('Selected mute LED',(-.50,-1.55,.718),(.27,.009,.008),softlime,.003)
  foot(0,-2.05,col)
 elif i==1:
  # Four knobs mounted directly into the metal face, with open space above the LCD.
  for label,kx,ky,val in [('Input',-.60,.85,.5),('Warmth',.60,.85,.22),('Body',-.60,-.06,.57),('Air',.60,-.06,.53)]:knob(label,kx,ky,.235,val,col)
  z=lower_lcd('Harmonic colour LCD')
  txt('Colour display title','CLEAN / COLOURED',0,-1.27,.065,mute,z+.004)
  for row,mat in [(0,mute),(1,softlime)]:
   pts=[]
   for j in range(151):
    t=j/150*math.pi*4;v=math.sin(t)*.075 if row==0 else math.tanh(math.sin(t)*2.2)*.075;pts.append((-.96+j/150*1.92,-1.44-row*.025+v,z+.008))
   line('Colour curve '+str(row),pts,.005,mat)
  foot(0,-1.97,col)
 elif i==2:
  # Independent input/output peak meters and a downward gain-reduction meter.
  # Numbers are dBFS for IN/OUT and attenuation dB for GR; preview values only.
  green=emit('Dynamics peak green',(.20,.86,.17),1.8)
  amber=emit('Dynamics headroom amber',(1,.47,.035),1.8)
  red=emit('Dynamics full scale red',(.9,.055,.025),1.8)
  offgreen=metal('Unlit green meter lens',(.017,.045,.018),.32,.1,False)
  offamber=metal('Unlit amber meter lens',(.052,.026,.004),.32,.1,False)
  offred=metal('Unlit red meter lens',(.065,.007,.004),.32,.1,False)
  box('Dynamics long three meter recess',(0,.025,.695),(.66,2.24,.020),black,.035)
  for label,mx,level in [('IN',-.22,-5.5),('OUT',.22,-8.0)]:
   txt('Dynamics '+label+' label',label,mx,1.225,.070,white)
   for j in range(40):
    dbfs=-48+j*48/39;active=dbfs<=level
    color=(red if active else offred) if dbfs>=-3 else (amber if active else offamber) if dbfs>=-12 else (green if active else offgreen)
    box('Dynamics '+label+' peak segment '+str(j),(mx,-.99+j*.052,.714),(.094,.032,.009),color,.005)
   box('Dynamics '+label+' peak hold',(mx,-.99+(level+48)/48*39*.052,.724),(.115,.007,.006),softlime,.002)
   txt('Dynamics '+label+' scale units','dBFS',mx,-1.045,.045,mute,z=.718)
   for dbfs in [0,-12,-24,-48]:
    yy=-.99+(dbfs+48)/48*39*.052
    txt('Dynamics '+label+' tick '+str(dbfs),str(dbfs),mx+(-.090 if mx<0 else .090),yy,.044,mute,z=.718)
  txt('Dynamics GR label','GR',0,1.225,.070,limeink)
  for j in range(40):
   attenuation=j*24/39
   box('Dynamics GR reduction segment '+str(j),(0,1.038-j*.052,.714),(.076,.032,.009),amber if attenuation<=4.0 else offamber,.005)
  txt('Dynamics GR scale units','dB',0,-1.045,.045,mute,z=.718)
  # Readouts separate compression from makeup/sustain: these can change output independently.
  for label,mx,value in [('IN',-.22,'-5.5'),('GR',0,'4.0'),('OUT',.22,'-8.0')]:txt('Dynamics '+label+' readout',value,mx,-1.145,.060,softteal if label!='GR' else softlime,z=.720)
  knob('Compression',-.77,.91,.29,.42,col);knob('Sustain',.77,.91,.29,.56,col)
  for label,kx,ky,val in [('Attack',-.75,.04,.32),('Release',.75,.04,.40),('Parallel',-.75,-.78,.8),('Makeup',.75,-.78,.18)]:knob(label,kx,ky,.218,val,col)
  z=lower_lcd('Dynamics lower LCD')
  txt('Dynamics LCD title','PICK  /  TAIL',-.59,-1.27,.065,mute,z+.004)
  for raised,mat in [(False,mute),(True,softlime)]:
   pts=[]
   for j in range(150):
    t=j/149;v=.20*math.exp(-t*(2.1 if raised else 5.8))*(.45+.55*abs(math.sin(t*72)));pts.append((-.96+j/149*1.92,-1.56+v,z+.006))
   line('Dynamics envelope lift '+str(raised),pts,.005,mat)
  foot(0,-2.05,col)
 elif i==3:
  for label,kx,ky,val in [('Time',-.63,.89,.32),('Repeats',.63,.89,.34),('Echo',-.63,-.04,.38),('Echo tone',.63,-.04,.5)]:knob(label,kx,ky,.25,val,col)
  box('Echo selection rail',(0,-.94,.697),(2.06,.36,.035),face,.045)
  for label,mx,selected in [('WARM',-.50,True),('CLEAR',.50,False)]:
   txt('Echo mode '+label,label,mx,-.94,.081,tealink if selected else mute,z=.719)
  box('Selected warm LED',(-.50,-1.07,.718),(.27,.009,.008),softteal,.003)
  z=lower_lcd('Lower echo rebound LCD')
  txt('Echo time readout','320 ms / REPEATS',0,-1.27,.065,softteal,z+.004)
  for j in range(5):
   xx=-.85+j*.40;amp=.19*.65**j
   line('Repeat bounce '+str(j),[(xx-.09,-1.56,z+.005),(xx,-1.56+amp,z+.005),(xx+.09,-1.56,z+.005)],.008,softteal)
   line('Repeat timeline '+str(j),[(xx+.09,-1.56,z+.005),(min(.96,xx+.31),-1.56,z+.005)],.003,mute)
  foot(0,-2.02,col)
  for sy in [j*.16-.8 for j in range(11)]:
   for sx in [-1,1]:box('Side cooling fin',(sx*1.403,sy,.40),(.025,.065,.23),darksteel,.009)
 elif i==4:
  # A clean central control column leaves the lower decay LCD unobstructed.
  knob('Reverb',0,.76,.48,.35,col)
  box('Reverb selection rail',(0,-.94,.697),(2.06,.36,.035),face,.045)
  for j,mode in enumerate(['ROOM','PLATE','CHURCH']):
   txt('Reverb mode '+mode,mode,(j-1)*.64,-.94,.081,tealink if j==1 else mute,z=.719)
  box('Selected plate LED',(0,-1.07,.718),(.27,.009,.008),softteal,.003)
  knob('Ducking',0,-.40,.23,.4,col);foot(0,-2.06,col)
  z=lower_lcd('Lower reverb decay LCD')
  for j in range(30):
   xx=-.96+j*.065;v=.22*math.exp(-j/12)*(.6+.4*math.sin(j*1.7)**2)
   line('Diffuse reverb tail '+str(j),[(xx,-1.56,z+.005),(xx,-1.56+v,z+.005)],.012,softteal)
  txt('Reverb display legend','DECAY',.69,-1.27,.065,mute,z+.008)
 else:
  z=display('Large parametric EQ LCD',0,.50,2.64,1.83)
  for j in range(7):line('EQ frequency grid',[( -1.22+j*.40,-.24,z+.004),(-1.22+j*.40,1.22,z+.004)],.002,mute)
  for j in range(5):line('EQ gain grid',[(-1.24,-.22+j*.34,z+.004),(1.24,-.22+j*.34,z+.004)],.002,mute)
  txt('EQ display frequency scale','30   100   300   1k    3k    10k',0,-.30,.070,mute,z+.008)
  pts=[]
  for j in range(180):
   xx=-1.20+j/179*2.4;v=.10*math.sin(j*.55)**2+.09*math.sin(j*.213)**2
   line('EQ illustrative spectrum '+str(j),[(xx,-.18,z+.005),(xx,-.18+v+.49*math.exp(-((xx+.15)/.69)**2),z+.005)],.0035,mute)
   yy=.49-.37*math.exp(-((xx+.56)/.30)**2)+.28*math.exp(-((xx-.61)/.29)**2)-.10*math.exp(-((xx+1.18)/.18)**2);pts.append((xx,yy,z+.012))
  line('EQ combined response',pts,.005,softteal)
  for j,xx in enumerate([-1.09,-.56,0,.61,1.08]):
   yy=.49-.37*math.exp(-((xx+.56)/.30)**2)+.28*math.exp(-((xx-.61)/.29)**2)-.10*math.exp(-((xx+1.18)/.18)**2)
   cyl('EQ draggable node '+str(j+1),(xx,yy,z+.010),.034,.005,softlime if j%2==0 else softteal)
   txt('EQ band number '+str(j+1),str(j+1),xx,-.55,.095,tealink)
  for label,kx,val in [('Freq',-.91,.52),('Gain',0,.47),('Q',.91,.39)]:knob(label,kx,-1.06,.208,val,col)
  foot(0,-2.03,col)
 # Entire pedal can be moved as one object and each control keeps its own named mesh.
 bpy.ops.object.empty_add(type='PLAIN_AXES',location=(origin,0,0));root=bpy.context.object;root.name=name+' / assembly';
 for c in list(root.users_collection):c.objects.unlink(root)
 collection.objects.link(root)
 for o in members:
  matrix=o.matrix_world.copy();o.parent=root;o.matrix_world=matrix
 root['product']='JediPalm Lifeblood';root['pedal']=name;root['design_revision']='03' if name in ('PREAMP','DYNAMICS','ECHO') else '02' if name=='SPACE' else '01';root['lighting']='Separate recessed emission meshes; no UI animation baked in'
 pedals.append((collection,root,x))
 bpy.data.libraries.write(str(OUT/f'{SLOT[i]+1:02d}-{name.lower()}-asset.blend'),{collection},path_remap='RELATIVE_ALL',fake_user=True,compress=True)

# Studio: use the same actual procedural honed slate as the approved Monolith stage.
collection=None;origin=0
floor=box('Reflective physical studio floor',(0,0,-.095),(200,200,.14),black,.01)
exec((ROOT/'website/art/blender/slate_floor.py').read_text())
# Huge slabs of rough slate beyond the board echo the reference without hiding the controls.
rockmat=metal('Cleaved dark mineral',(.009,.026,.029),.60,.14)
for i in range(0):
 x=-12+i*3.3;box('Distant slate block',(x,6+random.random()*2,.3+random.random()),(2.8,1.5,1+random.random()*2),rockmat,.06).rotation_euler=(.13,-.15,random.uniform(-.3,.3))

def area(name,loc,power,col,size,target=(0,0,0),shape='DISK',sizey=1):
 d=bpy.data.lights.new(name,'AREA');d.energy=power;d.color=col;d.shape=shape;d.size=size
 if shape=='RECTANGLE':d.size_y=sizey
 o=bpy.data.objects.new(name,d);s.collection.objects.link(o);o.location=loc;o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler();return o
area('Large neutral photographic softbox',(-4,-3,11),950,(.78,.87,1),8)
area('Long front reflection strip',(1,-5,4),300,(.8,.91,1),9,shape='RECTANGLE',sizey=1.6)
area('Lime left edge light',(-8,2,4),600,(.53,1,.13),5)
area('Teal right edge light',(8,3,5),800,(.10,.85,1),5)
area('Top brushed metal kicker',(1,5,9),700,(.67,.88,.9),6,shape='RECTANGLE',sizey=2)
# Camera is kept in the saved file with all five visible and no motion or baked frames.
bpy.ops.object.camera_add(location=(1.4,-10,18));cam=bpy.context.object;cam.name='Camera / five pedal studio';s.camera=cam;cam.data.type='ORTHO';cam.data.ortho_scale=22.1;cam.data.lens=56
cam.rotation_euler=(Vector((0,0,.4))-cam.location).to_track_quat('-Z','Y').to_euler()
# Restrained optical bloom only from real emission materials.
s.use_nodes=True
nt=s.compositing_node_group if hasattr(s,'compositing_node_group') else None
if nt is None:
 nt=bpy.data.node_groups.new('Lifeblood optical finish','CompositorNodeTree');s.compositing_node_group=nt
 nt.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
n=nt.nodes;l=nt.links
rl=n.new('CompositorNodeRLayers');gl=n.new('CompositorNodeGlare');gl.inputs['Type'].default_value='Fog Glow';gl.inputs['Quality'].default_value='High';gl.inputs['Threshold'].default_value=2.2;gl.inputs['Strength'].default_value=.13
out=n.new('NodeGroupOutput');l.new(rl.outputs['Image'],gl.inputs['Image']);l.new(gl.outputs['Image'],out.inputs['Image'])
# Open to the camera composition rather than an arbitrary modelling grid.
for screen in bpy.data.screens:
 for a in screen.areas:
  if a.type=='VIEW_3D':
   a.spaces.active.region_3d.view_perspective='CAMERA';a.spaces.active.shading.type='MATERIAL'
s['Design']='Six distinct editable metal pedals for Lifeblood. Existing DSP controls; shared lime/teal family.'
s['Readme']='Native control mapping is in DESIGN.md next to this file. These are design assets, not a plugin UI replacement.'
s.render.resolution_x=1800 if MODE=='preview' else 3400;s.render.resolution_y=950 if MODE=='preview' else 1800
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'JediPalm-Lifeblood-Pedals.blend'))
s.render.filepath=str(OUT/('pedalboard-preview.png' if MODE=='preview' else 'pedalboard-hero.png'));bpy.ops.render.render(write_still=True)
print('BOARD_RENDER_COMPLETE',flush=True)
if MODE in ('final','space','dynamics','consistency'):
 # Front-facing board is a useful exact-layout reference for the native editor.
 cam.location=(0,-.01,19);cam.rotation_euler=(Vector((0,0,0))-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=21.6
 s.render.resolution_x=3400;s.render.resolution_y=1200;s.render.filepath=str(OUT/'pedalboard-top.png');bpy.ops.render.render(write_still=True)
 for i,(coll,root,x) in enumerate(pedals):
  if MODE=='space' and root['pedal']!='SPACE':continue
  if MODE=='dynamics' and root['pedal']!='DYNAMICS':continue
  if MODE=='consistency' and root['pedal'] not in ('PREAMP','DYNAMICS','ECHO'):continue
  for other,_,_ in pedals:other.hide_render=other!=coll
  cam.data.type='PERSP';cam.data.lens=62;cam.location=(x+4,-6.4,9.8);target=Vector((x,0,.38));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.dof.use_dof=True;cam.data.dof.focus_distance=(Vector((x,0,.71))-cam.location).length;cam.data.dof.aperture_fstop=2.8
  s.render.resolution_x=1700;s.render.resolution_y=2000;s.render.filepath=str(OUT/f'{i+1:02d}-{root["pedal"].lower()}.png');bpy.ops.render.render(write_still=True);print('PEDAL_RENDER_COMPLETE',root['pedal'],flush=True)
 for coll,_,_ in pedals:coll.hide_render=False
print('LIFEBLOOD_ASSETS_COMPLETE',flush=True)
