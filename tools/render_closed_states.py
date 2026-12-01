import bpy, sys
x=float(sys.argv[sys.argv.index('--')+1]); out=sys.argv[sys.argv.index('--')+2]
end=bpy.data.objects['accordion.end']
end.location.x=x
bpy.context.view_layer.update()
sc=bpy.context.scene
sc.frame_set(0)
sc.render.engine='CYCLES'; sc.cycles.samples=16; sc.cycles.use_denoising=True
sc.render.resolution_x=640; sc.render.resolution_y=466; sc.render.resolution_percentage=100
sc.render.image_settings.file_format='PNG'; sc.render.filepath=out
bpy.ops.render.render(write_still=True)
