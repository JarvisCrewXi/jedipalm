"""Shared physical hardware and screen printing for the native photographic UI."""
import bpy, math
from mathutils import Vector

ANGLE = math.radians(25)
SCALE = 312 / 3.4
CENTRES = [-8.5, -5.1, -1.7, 1.7, 5.1, 8.5]
CONTROLS = [
    ('Reference',0,0,-.62,.25),
    ('Input',1,-.60,.85,.235),('Warmth',1,.60,.85,.235),('Body',1,-.60,-.06,.235),('Air',1,.60,-.06,.235),
    ('Compression',2,-.77,.91,.29),('Sustain',2,.77,.91,.29),('Attack',2,-.75,.04,.218),('Release',2,.75,.04,.218),('Parallel',2,-.75,-.78,.218),('Makeup',2,.75,-.78,.218),
    ('Freq',3,-.91,-1.06,.208),('Gain',3,0,-1.06,.208),('Q / Slope',3,.91,-1.06,.208),
    ('Time',4,-.63,.89,.25),('Repeats',4,.63,.89,.25),('Echo',4,-.63,-.04,.25),('Tone',4,.63,-.04,.25),
    ('Reverb',5,0,.88,.48),('Ducking',5,0,-.27,.23)]

def materials():
    def metal(name,colour,rough,metallic):
        m=bpy.data.materials.new(name);m.use_nodes=True
        n=m.node_tree.nodes;l=m.node_tree.links;p=n.get('Principled BSDF')
        p.inputs['Base Color'].default_value=(*colour,1);p.inputs['Metallic'].default_value=metallic;p.inputs['Roughness'].default_value=rough
        return m
    body=metal('Premium / deep graphite anodised aluminium',(.011,.018,.020),.27,.88)
    face=metal('Premium / circular brushed graphite cap',(.014,.023,.026),.265,.86)
    n=face.node_tree.nodes;l=face.node_tree.links;p=n.get('Principled BSDF')
    anisotropy=p.inputs.get('Anisotropic IOR Level') or p.inputs.get('Anisotropic')
    if anisotropy is not None:anisotropy.default_value=.4
    tex=n.new('ShaderNodeTexCoord');sep=n.new('ShaderNodeSeparateXYZ');l.new(tex.outputs['Generated'],sep.inputs[0])
    noise=n.new('ShaderNodeTexNoise');noise.inputs['Scale'].default_value=340;noise.inputs['Detail'].default_value=2;l.new(tex.outputs['Generated'],noise.inputs['Vector'])
    bump=n.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.12;bump.inputs['Distance'].default_value=.00012;l.new(noise.outputs['Fac'],bump.inputs['Height']);l.new(bump.outputs[0],p.inputs['Normal'])
    rim=metal('Premium / diamond cut polished bevel',(.25,.30,.32),.20,.95)
    pointer=metal('Premium / recessed ivory enamel index',(.64,.78,.71),.32,.1)
    return body,face,rim,pointer

def knob(name,x,y,r,mats):
    """One-piece turned knob: fine axial grip, narrow polished bevel, dished cap."""
    body,face,rim,pointer=mats
    root=bpy.data.objects.new(name+' premium assembly',None);bpy.context.scene.collection.objects.link(root);root.location=(x,y,.715)
    objects=[]
    def lathe(label,profile,mat,fluted=False):
        verts=[];faces=[];steps=512
        for radius,z in profile:
            for j in range(steps):
                a=2*math.pi*j/steps
                rr=radius-(.0045*(r/.25)*(.5+.5*math.cos(a*96)) if fluted and .024<z<.143 else 0)
                verts.append((rr*math.cos(a),rr*math.sin(a),z))
        for k in range(len(profile)-1):
            for j in range(steps):faces.append((k*steps+j,k*steps+(j+1)%steps,(k+1)*steps+(j+1)%steps,(k+1)*steps+j))
        mesh=bpy.data.meshes.new(name+label);mesh.from_pydata(verts,[],faces);mesh.update()
        o=bpy.data.objects.new(name+label,mesh);bpy.context.scene.collection.objects.link(o);o.parent=root;o.data.materials.append(mat)
        for p in mesh.polygons:p.use_smooth=True
        objects.append(o);return o
    lathe(' / fine fluted barrel',[(0,.012),(r*.92,.012),(r*.97,.020),(r,.032),(r,.135),(r*.982,.150),(r*.947,.158)],body,True)
    lathe(' / polished shoulder',[(r*.982,.149),(r*.98,.153),(r*.944,.166),(r*.925,.168)],rim)
    # The top is shallow-dished, not a flat grey disc or a stack of washers.
    lathe(' / dished anodised crown',[(r*.925,.168),(r*.87,.169),(r*.77,.165),(r*.50,.162),(0,.162)],face)
    # Actual inlaid radial index with rounded ends, lit by the same studio as the body.
    curve=bpy.data.curves.new(name+' enamel index','CURVE');curve.dimensions='3D';curve.bevel_depth=.0045*(r/.25);curve.bevel_resolution=4
    sp=curve.splines.new('POLY');sp.points.add(1)
    for p,rr in zip(sp.points,[r*.62,r*.87]):p.co=(rr,0,.169,1)
    o=bpy.data.objects.new(name+' / enamel index',curve);bpy.context.scene.collection.objects.link(o);o.parent=root;o.data.materials.append(pointer);objects.append(o)
    return root,objects

def studio(scene):
    # Original photographic lighting, shared by enclosures and every rotary pose.
    for o in scene.objects:
        if o.type=='LIGHT':
            o.hide_render=False
            if o.data.type=='AREA':o.data.energy*=.85

def print_labels(root):
    regular=bpy.data.fonts.load(str(root/'website/public/fonts/oxanium-variable.ttf'))
    heading=bpy.data.fonts.load(str(root/'website/public/fonts/anton.ttf'))
    ink=bpy.data.materials.new('Native / warm silver silk screen');ink.use_nodes=True;p=ink.node_tree.nodes.get('Principled BSDF');p.inputs['Base Color'].default_value=(.65,.76,.73,1);p.inputs['Roughness'].default_value=.52;p.inputs['Metallic'].default_value=.10
    subdued=ink.copy();subdued.name='Native / secondary silver ink';subdued.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=(.30,.43,.41,1)
    def put(t,pedal,x,y,size,heavy=False,secondary=False):
        c=bpy.data.curves.new('Printed '+t,'FONT');c.body=t;c.font=heading if heavy else regular;c.align_x='CENTER';c.align_y='CENTER';c.size=size;c.extrude=.00008;c.resolution_u=12
        o=bpy.data.objects.new('Printed '+t,c);bpy.context.scene.collection.objects.link(o);o.location=(CENTRES[pedal]+x,y,.688);o.data.materials.append(subdued if secondary else ink)
    for i,name in enumerate(['TUNER','PREAMP','DYNAMICS','EQUALIZER','ECHO','SPACE']):
        put('J E D I P A L M',i,0,2.18,.118,secondary=True)
        put(name,i,0,1.81,.44,True)
    for name,i,x,y,r in CONTROLS:put(name.upper(),i,x,y+r+(.14 if i==2 and y<.5 else .19),.128)
    for i,name in enumerate(['IN','GR','OUT']):put(name,2,(i-1)*.24,1.225,.105,secondary=True)
