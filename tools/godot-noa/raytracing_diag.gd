# Ray tracing diagnostics for Godot-Noa.
#
# Builds a tiny scene (floor, red metallic sphere, shadowed sun, sky), turns the path tracer on and
# prints how much geometry the acceleration structure holds, then saves a screenshot.
#
# Run (needs a window; on a headless box use xvfb-run):
#   godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_diag.gd
# Optional environment variables: MODE=0|1|2 (off, ray tracing, path tracing), OUT=<png path>,
# TRACE=1 to print the counters every frame, DENOISER=0|1|2 to pick the denoiser.
#
# Expected for this scene: TLAS instances >= 2 and triangles built > 0. If both are 0 while the
# mode is not Off, the acceleration structure is empty and the image will only show the sky.
extends SceneTree

var _frames := 0
var _vp: RID

func _initialize() -> void:
	var holder := Node3D.new()
	root.add_child(holder)
	var floor_mi := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(20, 20)
	floor_mi.mesh = plane
	holder.add_child(floor_mi)
	var sphere := MeshInstance3D.new()
	sphere.mesh = SphereMesh.new()
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(1, 0, 0)
	mat.metallic = 1.0
	mat.roughness = 0.2
	sphere.material_override = mat
	sphere.position = Vector3(0, 1, 0)
	holder.add_child(sphere)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.rotation_degrees = Vector3(-50, 30, 0)
	holder.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	env.sky = sky
	# Deliberately NOT setting env.pathtracing_enabled or root.use_pathtracing: the project setting
	# rendering/raytracing/enabled plus the mode must be enough.
	if OS.get_environment("DENOISER") != "":
		# 0 = none, 1 = DLSS Ray Reconstruction (built-in denoiser without DLSS), 2 = built-in.
		env.pathtracing_denoiser = int(OS.get_environment("DENOISER"))
	var world_env := WorldEnvironment.new()
	world_env.environment = env
	holder.add_child(world_env)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 2.5, 5)
	cam.rotation_degrees = Vector3(-20, 0, 0)
	holder.add_child(cam)
	var mode := 2
	if OS.get_environment("MODE") != "":
		mode = int(OS.get_environment("MODE"))
	RenderingServer.set_raytracing_mode(mode)
	_vp = root.get_viewport_rid()
	print("raytracing available=", RenderingServer.is_raytracing_available(), " requested mode=", mode, " effective mode=", RenderingServer.get_effective_raytracing_mode())

func _process(_delta: float) -> bool:
	_frames += 1
	if OS.get_environment("TRACE") != "":
		var tv := RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE
		print("frame ", _frames, ": TLAS instances=", RenderingServer.viewport_get_render_info(_vp, tv, RenderingServer.VIEWPORT_RENDER_INFO_RT_TLAS_INSTANCES), " pending=", RenderingServer.viewport_get_render_info(_vp, tv, RenderingServer.VIEWPORT_RENDER_INFO_RT_PENDING_SURFACES), " blas builds=", RenderingServer.viewport_get_render_info(_vp, tv, RenderingServer.VIEWPORT_RENDER_INFO_RT_BLAS_BUILDS))
	if _frames == 60:
		var t := RenderingServer.VIEWPORT_RENDER_INFO_TYPE_VISIBLE
		print("TLAS instances=", RenderingServer.viewport_get_render_info(_vp, t, RenderingServer.VIEWPORT_RENDER_INFO_RT_TLAS_INSTANCES))
		print("BLAS builds (this frame)=", RenderingServer.viewport_get_render_info(_vp, t, RenderingServer.VIEWPORT_RENDER_INFO_RT_BLAS_BUILDS))
		print("triangles built (this frame)=", RenderingServer.viewport_get_render_info(_vp, t, RenderingServer.VIEWPORT_RENDER_INFO_RT_TRIANGLES_BUILT))
		print("pending surfaces=", RenderingServer.viewport_get_render_info(_vp, t, RenderingServer.VIEWPORT_RENDER_INFO_RT_PENDING_SURFACES))
		var out := OS.get_environment("OUT")
		if out == "":
			out = "raytracing_diag.png"
		root.get_texture().get_image().save_png(out)
		print("screenshot: ", out)
		quit()
	return false
