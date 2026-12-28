# Cenário de teste feito no Blender: tudo o que um leitor tem de saber. A verdade (posições no mundo, por frame) sai de quem o fez.
import bpy, math, json, sys, os
out=sys.argv[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
S=bpy.context.scene; S.render.fps=24; S.frame_start=1; S.frame_end=25
def mat(n,c,tex=None):
    m=bpy.data.materials.new(n); m.use_nodes=True; b=next(x for x in m.node_tree.nodes if x.type=='BSDF_PRINCIPLED'); b.inputs['Base Color'].default_value=(*c,1)
    if tex:
        t=m.node_tree.nodes.new('ShaderNodeTexImage'); t.image=tex; m.node_tree.links.new(t.outputs['Color'],b.inputs['Base Color'])
    return m
im=bpy.data.images.new('xadrez',8,8); px=[]
for y in range(8):
    for x in range(8): px+= [1,.8,.2,1] if (x//2+y//2)%2 else [.1,.3,.7,1]
im.pixels=px; im.filepath_raw=os.path.join(out,'xadrez.png'); im.file_format='PNG'; im.save(); 
bpy.ops.mesh.primitive_plane_add(size=10); chao=bpy.context.object; chao.name='Chao'; chao.data.materials.append(mat('Chao',(1,1,1),im))
bpy.ops.mesh.primitive_cube_add(size=1,location=(2,0,1),rotation=(.3,.5,.7)); pai=bpy.context.object; pai.name='Pai'; pai.scale=(1,2,.5); pai.data.materials.append(mat('Vermelho',(.8,.05,.05)))
bpy.ops.mesh.primitive_cone_add(vertices=6,radius1=.4,depth=1,location=(0,0,1.2)); f=bpy.context.object; f.name='Filho'; f.parent=pai; f.data.materials.append(mat('Verde',(.05,.6,.1)))
for fr,z in((1,0),(13,math.pi/2),(25,math.pi)):
    pai.rotation_euler.z=.7+z; pai.keyframe_insert('rotation_euler',frame=fr)
for fr,x in((1,2),(25,-2)):
    pai.location.x=x; pai.keyframe_insert('location',frame=fr)
# um braço com dois ossos
bpy.ops.object.armature_add(location=(-3,0,0)); arm=bpy.context.object; arm.name='Ossos'
bpy.ops.object.mode_set(mode='EDIT'); e=arm.data.edit_bones; e[0].name='baixo'; e[0].head=(0,0,0); e[0].tail=(0,0,1); n=e.new('cima'); n.head=(0,0,1); n.tail=(0,0,2); n.parent=e['baixo']; bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.mesh.primitive_cylinder_add(vertices=8,radius=.3,depth=2,location=(-3,0,1)); br=bpy.context.object; br.name='Braco'; br.data.materials.append(mat('Azul',(.1,.2,.9)))
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.subdivide(number_cuts=3); bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.object.select_all(action='DESELECT'); br.select_set(True); arm.select_set(True); bpy.context.view_layer.objects.active=arm; bpy.ops.object.parent_set(type='ARMATURE_AUTO')
pb=arm.pose.bones['cima']; pb.rotation_mode='XYZ'
for fr,a in((1,0),(13,1.2),(25,0)): pb.rotation_euler.x=a; pb.keyframe_insert('rotation_euler',frame=fr)
bpy.ops.object.camera_add(location=(7,-7,5),rotation=(math.radians(63),0,math.radians(45))); cam=bpy.context.object; cam.name='Camera'; cam.data.lens=35; S.camera=cam
bpy.ops.object.light_add(type='SUN',location=(3,-3,8),rotation=(.6,.2,0))
S.render.resolution_x=640; S.render.resolution_y=360
bpy.ops.export_scene.gltf(filepath=out+'/cena.glb',export_format='GLB',export_cameras=True,export_lights=True,export_yup=True,export_force_sampling=True)
bpy.ops.export_scene.gltf(filepath=out+'/cena.gltf',export_format='GLTF_SEPARATE',export_cameras=True)
S.frame_set(1)
bpy.ops.wm.obj_export(filepath=out+'/cena.obj',export_animation=False); bpy.ops.wm.stl_export(filepath=out+'/cena.stl')
try: bpy.ops.export_scene.fbx(filepath=out+'/cena.fbx')
except Exception as x: print('fbx',x)
T={}
for fr in(1,7,13,19,25):
    S.frame_set(fr); d=bpy.context.evaluated_depsgraph_get(); T[fr]={}
    for o in S.objects:
        if o.type=='MESH':
            v=o.evaluated_get(d); m=v.to_mesh(); w=[v.matrix_world@x.co for x in m.vertices]; T[fr][o.name]=[[round(p.x,5),round(p.z,5),round(-p.y,5)] for p in w]; v.to_mesh_clear()
c=cam.matrix_world; T['camera']={'pos':[c[0][3],c[2][3],-c[1][3]],'yfov':2*math.atan(math.tan(cam.data.angle/2)*360/640)}
json.dump(T,open(out+'/verdade.json','w'))
S.render.engine='CYCLES'; S.cycles.samples=16; S.cycles.device='CPU'; S.world=bpy.data.worlds.new('w'); S.world.use_nodes=True; S.frame_set(13); S.render.filepath=out+'/blender.png'
bpy.ops.render.render(write_still=True)
