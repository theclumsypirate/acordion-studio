import bpy
sc=bpy.context.scene
sc.render.engine='CYCLES'
sc.cycles.samples=16
sc.cycles.use_denoising=True
sc.render.resolution_x=640; sc.render.resolution_y=466; sc.render.resolution_percentage=100
sc.render.image_settings.file_format='PNG'
sc.frame_set(0)
sc.render.filepath='/tmp/orig.png'
bpy.ops.render.render(write_still=True)
