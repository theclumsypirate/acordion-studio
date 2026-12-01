"""Export key/button marker positions from the original .blend without changing it."""
import bpy, json, os

SRC = '/home/dani/Downloads/Accordion/accordion/accordion.blend'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'assets', 'markers.json')

bpy.ops.wm.open_mainfile(filepath=SRC)
markers = {"keys": [], "bass": []}

arm = bpy.data.objects.get('accordion.keyboard.armature')
if arm:
    for b in arm.data.bones:
        mid = (b.head_local + b.tail_local) * 0.5
        w = arm.matrix_world @ mid
        markers['keys'].append({"name": b.name, "pos": [w.x, w.y, w.z]})

src = bpy.data.objects.get('accordion.basses')
if src:
    # duplicate and apply the array modifiers to get the full button field
    tmp = src.copy()
    tmp.data = src.data.copy()
    bpy.context.scene.collection.objects.link(tmp)
    for m in list(tmp.modifiers):
        if m.type != 'ARRAY':
            tmp.modifiers.remove(m)
    bpy.ops.object.select_all(action='DESELECT')
    tmp.select_set(True)
    bpy.context.view_layer.objects.active = tmp
    for m in list(tmp.modifiers):
        bpy.ops.object.modifier_apply(modifier=m.name)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.separate(type='LOOSE')
    bpy.ops.object.mode_set(mode='OBJECT')
    parts = [o for o in bpy.context.selected_objects if o.type == 'MESH']
    def cx(o):
        return sum(v.co.x for v in o.data.vertices) / max(len(o.data.vertices), 1)
    for i, o in enumerate(sorted(parts, key=cx)):
        local = sum((v.co for v in o.data.vertices), o.data.vertices[0].co * 0) / max(len(o.data.vertices), 1)
        c = o.matrix_world @ local
        markers['bass'].append({"name": "bass_%03d" % i, "pos": [c.x, c.y, c.z]})

with open(OUT, 'w') as f:
    json.dump(markers, f, indent=1)
print('MARKERS', len(markers['keys']), len(markers['bass']), '->', OUT)
