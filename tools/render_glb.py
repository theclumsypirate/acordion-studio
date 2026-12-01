import bpy, sys
glb = sys.argv[sys.argv.index('--')+1]
out = sys.argv[sys.argv.index('--')+2]
sc=bpy.context.scene
for o in list(bpy.data.objects):
    if o.type not in {'CAMERA','LIGHT'}:
        o.hide_render=True
bpy.ops.import_scene.gltf(filepath=glb)
print("IMPORTED objects", len(bpy.data.objects))
sc.render.engine='CYCLES'
sc.cycles.samples=16
sc.cycles.use_denoising=True
sc.render.resolution_x=640; sc.render.resolution_y=466; sc.render.resolution_percentage=100
sc.render.image_settings.file_format='PNG'
sc.frame_set(0)
sc.render.filepath=out
bpy.ops.render.render(write_still=True)
