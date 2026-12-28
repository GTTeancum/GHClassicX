"""Blender: draws posed meshes. -- sets.pkl out.png columns yaws middle height"""
import bpy,pickle,sys,math,numpy as np
a=sys.argv[sys.argv.index('--')+1:]; sets=pickle.load(open(a[0],'rb')); out=a[1]; cols=int(a[2]); views=[float(v) for v in a[3].split(',')]; cz,span=float(a[4]),float(a[5])
bpy.ops.wm.read_factory_settings(use_empty=True); S=bpy.context.scene
cache={}
def mat(im,tint,two=True):
    k=(id(im),tint)
    if k in cache: return cache[k]
    m=bpy.data.materials.new('m'); m.use_nodes=True; n=m.node_tree.nodes; l=m.node_tree.links; b=n['Principled BSDF']; b.inputs['Roughness'].default_value=.75
    if im is not None:
        h,w=im.shape[:2]; I=bpy.data.images.new('i',w,h,alpha=True); q=im[::-1].astype('f4')/255
        if tint is not None: q=q.copy(); q[...,:3]=np.clip(q[...,:3]*np.array(tint)*1.6,0,1)
        I.pixels.foreach_set(q.ravel()); I.pack(); t=n.new('ShaderNodeTexImage'); t.image=I; l.new(t.outputs[0],b.inputs['Base Color'])
        if tint is not None: l.new(t.outputs[1],b.inputs['Alpha'])
    else: b.inputs['Base Color'].default_value=(.6,.42,.33,1)
    cache[k]=m; return m
rows=math.ceil(len(sets)*len(views)/cols); i=0
for label,ps in sets:
    for v in views:
        X,Z=(i%cols)*span,-(i//cols)*span; i+=1; e=bpy.data.objects.new('e',None); S.collection.objects.link(e); e.location=(X,0,Z); e.rotation_euler=(0,0,math.radians(v))
        for p in ps:
            me=bpy.data.meshes.new('x'); f=[t for t in p['f'].tolist() if len(set(t))==3]; me.from_pydata((p['p']-[0,0,cz]).tolist(),[],f)
            uv=me.uv_layers.new(); ix=np.array([l.vertex_index for l in me.loops]); q=p['uv'][ix].copy(); q[:,1]=1-q[:,1]; uv.data.foreach_set('uv',q.astype('f4').ravel())
            me.materials.append(mat(p['im'],p['tint'])); me.shade_smooth(); o=bpy.data.objects.new('o',me); S.collection.objects.link(o); o.parent=e
        c=bpy.data.curves.new('t','FONT'); c.body=label; c.size=span*.07; o=bpy.data.objects.new('t',c); S.collection.objects.link(o); o.location=(X-span*.45,30 if 0 else 20,Z-span*.47); o.rotation_euler=(math.pi/2,0,math.pi); o.location.x=X+span*.45
cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=max(cols,rows)*span; co=bpy.data.objects.new('c',cam); S.collection.objects.link(co); S.camera=co
co.location=((cols-1)*span/2,300,-(rows-1)*span/2); co.rotation_euler=(math.pi/2,0,math.pi); cam.clip_end=2000
for r,e in(((math.radians(55),0,math.radians(150)),3.0),((math.radians(70),0,math.radians(215)),1.5)):
    s=bpy.data.lights.new('s','SUN'); s.energy=e; o=bpy.data.objects.new('s',s); o.rotation_euler=r; S.collection.objects.link(o)
w=bpy.data.worlds.new('w'); w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.5,.52,.55,1); w.node_tree.nodes['Background'].inputs[1].default_value=.7; S.world=w
S.render.engine='BLENDER_EEVEE_NEXT'; S.eevee.taa_render_samples=16; S.view_settings.view_transform='Standard'
S.render.resolution_x=cols*940; S.render.resolution_y=rows*940; S.render.filepath=out; bpy.ops.render.render(write_still=True)
