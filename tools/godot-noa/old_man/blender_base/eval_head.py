import bpy, sys, numpy as np
bpy.ops.wm.open_mainfile(filepath="/mnt/project-files/old-man/in/realistic_male_body.blend")
ob = bpy.data.objects["GEO-body_male_realistic"]
for m in ob.modifiers:
    if m.type == "MULTIPLES": pass
    if m.type == "MULTIRES": m.levels = 3; m.render_levels = 3; m.sculpt_levels = 3
deps = bpy.context.evaluated_depsgraph_get()
ev = ob.evaluated_get(deps); me = ev.to_mesh()
n = len(me.vertices); print("verts", n, "polys", len(me.polygons))
co = np.empty(n*3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1,3)
print("loop tris", len(me.polygons))
np.save("/home/user/nb/body_l3_co.npy", co)
npoly = len(me.polygons)
cnt = np.empty(npoly, np.int32); me.polygons.foreach_get("loop_total", cnt); print("poly sizes", np.unique(cnt, return_counts=True))
lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", lv)
np.save("/home/user/nb/body_l3_loops.npy", lv); np.save("/home/user/nb/body_l3_cnt.npy", cnt)
uv = np.empty(len(me.loops)*2, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); np.save("/home/user/nb/body_l3_uv.npy", uv.reshape(-1,2))
for o in bpy.data.objects:
    if "eye" in o.name: print(o.name, tuple(o.location), tuple(o.scale))
print("obj loc", tuple(ob.location), tuple(ob.rotation_euler), tuple(ob.scale))
