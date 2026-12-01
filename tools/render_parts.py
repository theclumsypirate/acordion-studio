import bpy,sys
names=sys.argv[sys.argv.index('--')+1].split(',')
out=sys.argv[sys.argv.index('--')+2]
sc=bpy.context.scene
for o in bpy.data.objects: o.hide_render = o.name not in names
sc.render.engine='CYCLES'; sc.cycles.samples=8; sc.cycles.use_denoising=True
sc.render.resolution_x=640; sc.render.resolution_y=466; sc.render.resolution_percentage=100
sc.render.image_settings.file_format='PNG'; sc.render.filepath=out
bpy.ops.render.render(write_still=True)
