"""Validate and pack independently appendable pedal assets from the studio scene."""
import bpy,json
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3];OUT=ROOT/'output/blender-lifeblood'
bpy.ops.wm.open_mainfile(filepath=str(OUT/'JediPalm-Lifeblood-Pedals.blend'))
s=bpy.context.scene
report=[]
expected={'TUNER':1,'PREAMP':4,'DYNAMICS':6,'EQ':3,'ECHO':4,'SPACE':2}
for coll in list(s.collection.children):
 if '/ editable pedal' not in coll.name:continue
 title=coll.name.split(' /')[0].split(' ',1)[1]
 roots=[o for o in coll.objects if o.type=='EMPTY' and 'pedal' in o]
 assert len(roots)==1
 root=roots[0];root.name=title+' / assembly';root['pedal']=title
 knobs=[o for o in coll.objects if '/ active light pipe' in o.name]
 assert len(knobs)==expected[title],(title,len(knobs))
 assert all(o.parent==root for o in coll.objects if o!=root)
 lcd=[o for o in coll.objects if ' / smoked glass' in o.name]
 lcd_info={'width':round(lcd[0].dimensions.x,4),'height':round(lcd[0].dimensions.y,4),'center_y':round(lcd[0].location.y,4)} if title not in ('EQ','TUNER') and len(lcd)==1 else None
 report.append({'lower_lcd':lcd_info,'pedal':title,'design_revision':root.get('design_revision','01'),'rotary_controls':len(knobs),'objects':len(coll.objects),'library':f'{coll.name[:2]}-{title.lower()}-asset.blend'})
for f in bpy.data.fonts:
 if f.filepath and f.filepath!='<builtin>' and not f.packed_file:f.pack()
bpy.ops.file.pack_all()
# Save the complete camera scene and individual appendable collections.
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'JediPalm-Lifeblood-Pedals.blend'))
for coll in s.collection.children:
 if '/ editable pedal' in coll.name:
  title=coll.name.split(' /')[0].split(' ',1)[1]
  bpy.data.libraries.write(str(OUT/f'{coll.name[:2]}-{title.lower()}-asset.blend'),{coll},path_remap='RELATIVE_ALL',fake_user=True,compress=True)
assert len(report)==6
(OUT/'asset-manifest.json').write_text(json.dumps({'product':'JediPalm Lifeblood','status':'Blender design study, native UI not changed','pedals':report,'fonts_packed':True},indent=2)+'\n')
print('PASS: six editable assemblies, correct control counts, packed fonts, five asset libraries')
