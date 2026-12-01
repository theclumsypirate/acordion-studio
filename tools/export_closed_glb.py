import bpy, os, mathutils
OUT = "/home/dani/Downloads/Accordion/accordion/accordion_closed.glb"

# close the bellows by moving the right-hand end block toward the keyboard;
# the driver empties / spline-IK then compress the folds automatically
END_X = 1.2
end = bpy.data.objects['accordion.end']
end.location.x = END_X
bpy.context.view_layer.update()
bpy.context.scene.frame_set(0)

# hide the leather straps / lock tabs; they are not part of the instrument body
for name in ('accordion.belt', 'accordion.lock.top', 'accordion.lock.bottom'):
    bpy.data.objects[name].hide_render = True

# subdivision levels: keep render look, trim the heaviest meshes
level_override = {'accordion': 2, 'accordion.basses': 1,
                  'accordion.lock.top': 2, 'accordion.lock.bottom': 2}
for obj in bpy.data.objects:
    for mod in obj.modifiers:
        if mod.type == 'SUBSURF':
            mod.levels = level_override.get(obj.name, mod.render_levels)
bpy.context.view_layer.update()
dg = bpy.context.evaluated_depsgraph_get()

def bake(obj):
    ev = obj.evaluated_get(dg)
    nm = bpy.data.meshes.new_from_object(ev, preserve_all_data_layers=True, depsgraph=dg)
    nm.transform(ev.matrix_world)
    obj.modifiers.clear()
    obj.parent = None
    obj.matrix_world = mathutils.Matrix.Identity(4)
    obj.animation_data_clear()
    obj.data = nm
    print("BAKED", obj.name, len(nm.vertices))

for obj in list(bpy.data.objects):
    if obj.type in {'MESH','CURVE','SURFACE','FONT'} and not obj.hide_render:
        try:
            bake(obj)
        except Exception as e:
            print("BAKE FAIL", obj.name, e)

for obj in list(bpy.data.objects):
    if obj.type != 'MESH' or obj.hide_render:
        bpy.data.objects.remove(obj, do_unlink=True)

def load_img(path):
    return bpy.data.images.load(path, check_existing=True)

img_bell = load_img('/tmp/bellows_base.png')
img_rim  = load_img('/tmp/rim_base.png')
img_belt = load_img('/tmp/belt_base.png')

def set_mat(name, color=(0.5,0.5,0.5,1), metallic=0.0, rough=0.5, img=None, bump=0.0, emit=0.0):
    m = bpy.data.materials.get(name)
    if not m:
        m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    bs = nt.nodes.new('ShaderNodeBsdfPrincipled')
    bs.inputs['Base Color'].default_value = color
    bs.inputs['Metallic'].default_value = metallic
    bs.inputs['Roughness'].default_value = rough
    if emit:
        bs.inputs['Emission Color'].default_value = (emit,emit,emit,1)
        bs.inputs['Emission Strength'].default_value = 1.0
    nt.links.new(bs.outputs['BSDF'], out.inputs['Surface'])
    if img:
        tex = nt.nodes.new('ShaderNodeTexImage')
        tex.image = img
        nt.links.new(tex.outputs['Color'], bs.inputs['Base Color'])
        if bump:
            bn = nt.nodes.new('ShaderNodeBump')
            bn.inputs['Distance'].default_value = bump
            nt.links.new(tex.outputs['Color'], bn.inputs['Height'])
            nt.links.new(bn.outputs['Normal'], bs.inputs['Normal'])
    return m

set_mat('accordion.black',        (0.01,0.01,0.01,1), 0.1, 0.22)
set_mat('accordion.gold',         (0.85,0.52,0.08,1), 1.0, 0.18)
set_mat('accordion.metal',        (0.55,0.55,0.55,1), 0.0, 0.28)
set_mat('accordion.grey',         (0.239,0.239,0.239,1), 0.0, 0.36)
set_mat('accordion.keyboard.black',(0.01,0.01,0.01,1), 0.0, 0.24)
set_mat('accordion.keyboard.white',(0.665,0.665,0.665,1), 0.0, 0.20)
set_mat('accordion.white',        (0.80,0.80,0.80,1), 0.0, 0.20)
set_mat('Material',               (0.627,0.627,0.627,1), 0.0, 0.8)
set_mat('accordion.belt',         (1,1,1,1), 0.0, 0.30, img=img_belt, bump=0.01)
set_mat('bellows',                (1,1,1,1), 0.0, 0.28, img=img_bell, bump=0.012, emit=0.03)
set_mat('rim',                    (1,1,1,1), 0.0, 0.32, img=img_rim, bump=0.004, emit=0.07)

bpy.ops.export_scene.gltf(filepath=OUT, export_format='GLB', export_apply=True,
                          export_image_format='AUTO', export_cameras=False,
                          export_lights=False, export_extras=False)
print("EXPORTED", OUT, os.path.getsize(OUT))
