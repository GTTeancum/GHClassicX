"""Blender: the character with his rig as .blend, .glb and .fbx. -- folder with char.pkl"""
import bpy,pickle,sys,math,numpy as np
from mathutils import Matrix,Vector,Quaternion
O=sys.argv[sys.argv.index('--')+1]+'/'; geo,pics,bones=pickle.load(open(O+'char.pkl','rb')); out=O+'out/'
import os; os.makedirs(out,exist_ok=True); sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from who import *; from bulk import bulk
geo=bulk(geo,{n:np.asarray(w) for n,_,w in bones},look.MUSCLE,('hat','hair','head_skin','mouth','eyes','eyebrows','patch','goatee'))
bpy.ops.wm.read_factory_settings(use_empty=True); S=bpy.context.scene
A=bpy.data.armatures.new('skeleton'); ao=bpy.data.objects.new(look.RIG+'_rig',A); S.collection.objects.link(ao); bpy.context.view_layer.objects.active=ao; bpy.ops.object.mode_set(mode='EDIT')
for n,p,w in bones:
    b=A.edit_bones.new(n); b.head=(0,0,0); b.tail=(0,1.5,0); M=Matrix(np.asarray(w).T.tolist()); q=M.to_3x3().normalized().to_4x4(); q.translation=M.translation; b.matrix=q; b.length=1.5
for n,p,w in bones:
    if p: A.edit_bones[n].parent=A.edit_bones[p]
bpy.ops.object.mode_set(mode='OBJECT')
for k,g in geo.items():
    f=[t for t in g['f'].tolist() if len(set(t))==3]; me=bpy.data.meshes.new(k); me.from_pydata(g['p'].tolist(),[],f)
    ix=np.array([l.vertex_index for l in me.loops]); uv=me.uv_layers.new(name='uv'); q=g['uv'][ix].astype('f4').copy(); q[:,1]=1-q[:,1]; uv.data.foreach_set('uv',q.ravel())
    me.shade_smooth(); nn=g['n']/np.maximum(np.linalg.norm(g['n'],axis=1,keepdims=True),1e-6); me.normals_split_custom_set_from_vertices(nn.tolist())
    im=pics[k]; h,w=im.shape[:2]; I=bpy.data.images.new(k,w,h,alpha=True); I.pixels.foreach_set((im[::-1].astype('f4')/255).ravel()); I.filepath_raw=out+k+'.png'; I.file_format='PNG'; I.save(); I.pack()
    m=bpy.data.materials.new(k); m.use_nodes=True; N,L=m.node_tree.nodes,m.node_tree.links; b=N['Principled BSDF']; b.inputs['Roughness'].default_value=.35 if k=='eyes' else .7
    t=N.new('ShaderNodeTexImage'); t.image=I; L.new(t.outputs[0],b.inputs['Base Color'])
    if (im[...,3]<128).any() and k in('hair','patch','goatee','eyebrows'): L.new(t.outputs[1],b.inputs['Alpha'])
    me.materials.append(m); o=bpy.data.objects.new(k,me); S.collection.objects.link(o); o.parent=ao
    vg={}
    for i,(bs,ws) in enumerate(zip(g['b'],g['w'])):
        for bn,wt in zip(bs,ws):
            if wt>0: vg.setdefault(bn,o.vertex_groups.new(name=bn) if bn not in vg else vg[bn]).add([i],float(wt),'ADD')
    md=o.modifiers.new('rig','ARMATURE'); md.object=ao
for s_ in 'LR': # the game turns these helper bones itself; here they follow the arm
    for h_,a_ in(('foreTwist1','foreArm'),('upperTwist1','upperArm')):
        q=ao.pose.bones[f'bone_{s_}-{h_}.mesh'].constraints.new('COPY_TRANSFORMS'); q.target=ao; q.subtarget=f'bone_{s_}-{a_}.mesh'
bpy.ops.wm.save_as_mainfile(filepath=out+look.RIG+'.blend')
bpy.ops.export_scene.gltf(filepath=out+look.RIG+'.glb',export_format='GLB',export_yup=True,export_skins=True,export_animations=False)
bpy.ops.export_scene.fbx(filepath=out+look.RIG+'.fbx',add_leaf_bones=False,path_mode='COPY',embed_textures=True,bake_anim=False,object_types={'ARMATURE','MESH'})
# pictures
def turn(n,axis,deg):
    p=ao.pose.bones[n]; bpy.context.view_layer.update(); M=p.matrix.copy(); R=Matrix.Rotation(math.radians(deg),4,axis); T=Matrix.Translation(M.translation); p.matrix=T@R@T.inverted()@M; bpy.context.view_layer.update()
def cam(yaw,cz,span,x=0):
    r=math.radians(yaw); d=Vector((math.sin(r),math.cos(r),.06)); c.location=Vector((x,0,cz))+d*200; c.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); c.data.ortho_scale=span
c=bpy.data.objects.new('c',bpy.data.cameras.new('c')); c.data.type='ORTHO'; c.data.clip_end=1000; S.collection.objects.link(c); S.camera=c
for r,e in(((55,0,150),3.0),((65,0,225),1.4),((60,0,0),1.5)):
    s=bpy.data.lights.new('s','SUN'); s.energy=e; s.angle=.1; o=bpy.data.objects.new('s',s); o.rotation_euler=[math.radians(v) for v in r]; S.collection.objects.link(o)
w=bpy.data.worlds.new('w'); w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.42,.44,.48,1); w.node_tree.nodes['Background'].inputs[1].default_value=.6; S.world=w
S.render.engine='BLENDER_EEVEE_NEXT'; S.eevee.taa_render_samples=32; S.view_settings.view_transform='Standard'
def shot(n,wd,ht): S.render.resolution_x=wd; S.render.resolution_y=ht; S.render.filepath=O+n+'.png'; bpy.ops.render.render(write_still=True)
cam(0,37,80); shot('rest',900,1000)
turn('bone_L-upperArm.mesh','Y',-22); turn('bone_R-upperArm.mesh','Y',22)
turn('bone_L-foreArm.mesh','X',60); turn('bone_R-foreArm.mesh','X',65); turn('bone_R-foreArm.mesh','Z',30); turn('bone_L-foreArm.mesh','Z',-15)
turn('bone_L-thigh.mesh','Y',7); turn('bone_R-thigh.mesh','Y',-7); turn('bone_head.mesh','Z',-14); turn('bone_spine2.mesh','X',-4)
for n,a in(('front',0),('three',38),('side',90),('back',180)): cam(a,37,80); shot('pose_'+n,700,1000)
for n,a in(('front',10),('three',45)): cam(a,65,26); shot('face_'+n,800,800)
cam(38,46,34); shot('arms',1000,800)

# the face, hair and hands put through their paces
def tilt(n,deg,axis='X'):
    if n in ao.pose.bones: turn(n,axis,deg)
cam(12,66.4,13); shot('expr_0',640,640)
for s_ in 'LR': tilt(f'bone_{s_}-lid.mesh',-28)
shot('expr_1',640,640)
for s_ in 'LR': tilt(f'bone_{s_}-lid.mesh',56)
shot('expr_2',640,640)
for s_ in 'LR': tilt(f'bone_{s_}-lid.mesh',-28)
tilt('bone_jaw.mesh',-16); shot('expr_3',640,640); cam(75,65.5,15); shot('expr_4',640,640)
for q in ao.pose.bones:
    if 'hair-' in q.name and q.name.endswith('02.mesh'): tilt(q.name,14,'Y')
    if any(f in q.name for f in('index0','middlefinger0','ringfinger0','pinky0')): q.rotation_mode='XYZ'; q.rotation_euler=(0,0,math.radians(30))
cam(20,56,44); shot('expr_5',640,640)
