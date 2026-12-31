using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace UnityEngine
{
    // GODOTN_UNITY_PROBE=ui,tags,cameras prints what the converted scene looks like at run time (at 1, 3, 6 and 12 seconds),
    // for finding out why an object is shown or missing. Off unless the variable is set.
    static class UnityProbe
    {
        static readonly string setting = Godot.OS.GetEnvironment("GODOTN_UNITY_PROBE") ?? "";
        // GODOTN_UNITY_PROBE_AT=20,40,60 sets the times in seconds (the default ones are over before a big scene has loaded).
        static readonly float[] times = ParseTimes(Godot.OS.GetEnvironment("GODOTN_UNITY_PROBE_AT"));
        static float[] ParseTimes(string text)
        {
            var list = new List<float>();
            foreach (var part in (text ?? "").Split(',', StringSplitOptions.RemoveEmptyEntries))
                if (float.TryParse(part.Trim(), System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var v)) list.Add(v);
            list.Sort();
            return list.Count > 0 ? list.ToArray() : new[] { 1f, 3f, 6f, 12f };
        }
        static int next;

        internal static void Tick()
        {
            if (setting.Length == 0 || next >= times.Length || Time.realtimeSinceStartup < times[next]) return;
            next++;
            var tree = (Godot.SceneTree)Godot.Engine.GetMainLoop();
            if (tree?.CurrentScene == null) return;
            var sb = new StringBuilder();
            sb.AppendLine($"[unity probe t={Time.realtimeSinceStartup:0.0}s]");
            if (setting.Contains("ui")) Ui(tree.Root, sb);
            if (setting.Contains("big")) { BigControls(tree, sb); BigCanvasItems(tree, sb); }
            foreach (var part in setting.Split(','))
            {
                if (part.StartsWith("find=")) Find(tree.Root, part.Substring(5), sb);
                else if (part.StartsWith("static=")) StaticValue(part.Substring(7), sb);
                else if (part.StartsWith("uidump=")) UiDump(tree.Root, part.Substring(7), sb);
                else if (part.StartsWith("sort=")) Sorting(tree.CurrentScene, part.Substring(5), sb);
                else if (part.StartsWith("at=")) NodesAt(tree, part.Substring(3), sb);
                else if (part.StartsWith("subtree=")) Subtree(tree.Root, part.Substring(8), sb);
                else if (part.StartsWith("meshes=")) Meshes(tree.Root, part.Substring(7), sb);
                else if (part.StartsWith("overlaypng=")) OverlayPngs(tree.Root, part.Substring(11), sb);
            }
            if (setting.Contains("lights")) Lights(tree.Root, sb);
            if (setting.Contains("particles")) Particles(tree.Root, sb);
            if (setting.Contains("skin")) Skins(tree.Root, sb);
            if (setting.Contains("blend")) BlendPositions(tree.Root, sb);
            if (setting.Contains("tags")) Tags(tree.Root, sb);
            if (setting.Contains("cameras")) Cameras(tree.Root, sb);
            Godot.GD.Print(sb.ToString());
        }

        // The mean colour of a texture (a 16x16 resize of its image): a base colour texture that is white or empty shows here.
        static string TextureStats(Godot.Texture2D tex)
        {
            try
            {
                var img = tex.GetImage();
                if (img == null) return " [no image]";
                if (img.IsCompressed()) img.Decompress();
                int w = img.GetWidth(), h = img.GetHeight();
                string fmt = img.GetFormat().ToString();
                img.Resize(16, 16, Godot.Image.Interpolation.Bilinear);
                float r = 0, g = 0, b = 0, a = 0;
                for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { var c = img.GetPixel(x, y); r += c.R; g += c.G; b += c.B; a += c.A; }
                return $" [{w}x{h} {fmt} mean_rgba=({r / 256:0.###},{g / 256:0.###},{b / 256:0.###},{a / 256:0.###}) first_pixel={img.GetPixel(0, 0)}]";
            }
            catch (Exception e) { return $" [stats failed: {e.Message}]"; }
        }

        // The structure of a generated shader: its modes and the lines that write the outputs or sample textures.
        static string ShaderSummary(Godot.Shader shader)
        {
            if (shader == null) return "";
            var sb = new StringBuilder(" code:");
            int shown = 0;
            foreach (var raw in shader.Code.Split('\n'))
            {
                var l = raw.Trim();
                if (l.StartsWith("render_mode") || l.StartsWith("shader_type") || l.Contains("ALBEDO") || l.Contains("EMISSION") || l.Contains("ALPHA") || l.Contains("texture(") || l.Contains("textureLod("))
                {
                    if (shown++ >= 14) { sb.Append(" ..."); break; }
                    sb.Append(" | ").Append(l.Length > 220 ? l.Substring(0, 220) + "..." : l);
                }
            }
            return sb.ToString();
        }

        // lights: every environment, camera (cull mask, environment, exposure attributes) and light of the tree, to tell a washed out picture from a
        // wrong material (exposure, tone mapping, ambient and light energy decide the brightness).
        static void Lights(Godot.Node root, StringBuilder sb)
        {
            int count = 0;
            foreach (var n in All(root))
            {
                if (n is Godot.WorldEnvironment we)
                    sb.AppendLine($"worldenv {we.GetPath()} {EnvText(we.Environment)} attributes={AttrText(we.CameraAttributes)}");
                else if (n is Godot.Camera3D cam)
                    sb.AppendLine($"camera3d {cam.GetPath()} current={cam.Current} cull_mask={cam.CullMask} projection={cam.Projection} size={cam.Size} near={cam.Near} far={cam.Far} viewport={cam.GetViewport()?.GetPath()} environment={(cam.Environment != null ? EnvText(cam.Environment) : "none")} attributes={AttrText(cam.Attributes)}");
                else if (n is Godot.Light3D lt && count++ < 60)
                    sb.AppendLine($"light {lt.GetPath()} {lt.GetClass()} visible={lt.IsVisibleInTree()} energy={lt.LightEnergy} indirect={lt.LightIndirectEnergy} color={lt.LightColor} cull_mask={lt.LightCullMask} shadow={lt.ShadowEnabled} bake={lt.LightBakeMode}");
            }
        }
        static string EnvText(Godot.Environment env) => env == null ? "none" : $"Environment(background={env.BackgroundMode} tonemap={env.TonemapMode} exposure={env.TonemapExposure} white={env.TonemapWhite} ambient_source={env.AmbientLightSource} ambient={env.AmbientLightColor} ambient_energy={env.AmbientLightEnergy} sky_contribution={env.AmbientLightSkyContribution} glow={env.GlowEnabled} adjustments={env.AdjustmentEnabled} brightness={env.AdjustmentBrightness} contrast={env.AdjustmentContrast} saturation={env.AdjustmentSaturation})";
        static string AttrText(Godot.CameraAttributes a) => a == null ? "none" : $"{a.GetClass()}(exposure_multiplier={a.ExposureMultiplier} sensitivity={a.ExposureSensitivity} auto_exposure={a.AutoExposureEnabled})";

        // subtree=/root/Path: for every node below the path (and the node itself): class, visibility, the alpha it ends up with, render
        // layer, where it is, whether a picture is set, and the canvas layer and viewport it is drawn in. Separates "not drawn" from
        // "drawn somewhere else".
        static void Subtree(Godot.Node root, string path, StringBuilder sb)
        {
            var start = root.GetNodeOrNull(path);
            if (start == null) { sb.AppendLine($"subtree: no node at {path}"); return; }
            int shown = 0;
            bool visualOnly = (Godot.OS.GetEnvironment("GODOTN_UNITY_PROBE") ?? "").Contains("visualonly");
            foreach (var n in All(start))
            {
                if (visualOnly && !(n is Godot.VisualInstance3D) && !(n is Godot.Camera3D)) continue;
                if (++shown > 150) { sb.AppendLine("subtree: more than 150 nodes, rest left out"); break; }
                string rel = n == start ? "." : start.GetPathTo(n).ToString();
                var line = new StringBuilder($"subtree {rel} [{n.GetClass()}]");
                if (n is Godot.CanvasItem ci)
                {
                    float inherited = 1f;
                    for (Godot.Node p = n; p != null; p = p.GetParent()) if (p is Godot.CanvasItem pc) inherited *= pc.Modulate.A * (p == n ? pc.SelfModulate.A : 1f);
                    line.Append($" visible={ci.Visible} in_tree={ci.IsVisibleInTree()} alpha_own={ci.Modulate.A:0.##} alpha_total={inherited:0.##} layer_mask={ci.VisibilityLayer} z={ci.ZIndex}");
                    if (n is Godot.Control c)
                    {
                        line.Append($" rect={c.GetGlobalRect()} modulate={ci.Modulate} self_modulate={ci.SelfModulate} clip_contents={c.ClipContents} mouse_filter={c.MouseFilter} material={(ci.Material == null ? "none" : ci.Material.GetClass())}");
                        // The first ancestor that clips and does not contain this rectangle: the picture may be there but cut away.
                        for (var anc = n.GetParent() as Godot.Control; anc != null; anc = anc.GetParent() as Godot.Control)
                            if (anc.ClipContents && !anc.GetGlobalRect().Intersects(c.GetGlobalRect())) { line.Append($" clipped_away_by={anc.Name} (rect {anc.GetGlobalRect()})"); break; }
                        var vr = c.GetViewportRect();
                        if (!vr.Intersects(c.GetGlobalRect())) line.Append($" outside_viewport={vr}");
                    }
                    else if (n is Godot.Node2D n2) line.Append($" pos={n2.GlobalPosition}");
                    if (n is Godot.Sprite2D sp) line.Append($" texture={(sp.Texture != null ? "set" : "none")}");
                    else if (n is Godot.TextureRect tr) line.Append($" texture={(tr.Texture != null ? "set" : "none")}");
                    Godot.CanvasLayer layer = null;
                    for (Godot.Node p = n.GetParent(); p != null && layer == null; p = p.GetParent()) layer = p as Godot.CanvasLayer;
                    line.Append(layer != null ? $" canvas_layer={layer.Layer} (visible={layer.Visible}, offset={layer.Offset}, scale={layer.Scale}, follow_viewport={layer.FollowViewportEnabled})" : " canvas_layer=none");
                }
                else if (n is Godot.Node3D n3)
                {
                    line.Append($" visible={n3.Visible} in_tree={n3.IsVisibleInTree()} pos={n3.GlobalPosition}");
                    if (n is Godot.MeshInstance3D mi) MeshDetails(mi, line);
                }
                var vp = n.GetViewport();
                line.Append($" viewport={(vp == null ? "none" : (vp is Godot.Window ? "window" : vp.Name.ToString()))}");
                if (n is Godot.CanvasItem { Visible: false } || n is Godot.Node3D { Visible: false }) line.Append(HiddenBy(n));
                sb.AppendLine(line.ToString());
            }
        }

        // meshes=/root/Path: every mesh below the node: name, visibility, material kind (shader or standard material with shading mode, colour,
        // texture yes/no, transparency), the rectangle it covers on the screen of the camera of its viewport, and for skinned meshes the first
        // 10 vertices skinned on the CPU: the bones and weights that vertex has (with the bone names), its position in the mesh, with the rest
        // pose of the skeleton (must equal the mesh position when bind poses and rest agree) and with the current pose.
        static void Meshes(Godot.Node root, string path, StringBuilder sb)
        {
            var start = root.GetNodeOrNull(path);
            if (start == null) { sb.AppendLine($"meshes: no node at {path}"); return; }
            {
                // What lights and exposes the meshes: the environment of the viewport (tone mapping, exposure, ambient) and every light with its energy and cull mask.
                var vp0 = start.GetViewport();
                var env = vp0?.GetCamera3D()?.Environment ?? vp0?.World3D?.Environment;
                sb.AppendLine(env == null ? "  lighting: no environment" : $"  lighting: tonemap={env.TonemapMode} exposure={env.TonemapExposure} white={env.TonemapWhite} ambient_source={env.AmbientLightSource} ambient={env.AmbientLightColor} ambient_energy={env.AmbientLightEnergy} background={env.BackgroundMode}");
                var cam0 = vp0?.GetCamera3D();
                if (cam0 != null) sb.AppendLine($"  camera: cull_mask={cam0.CullMask} attributes={(cam0.Attributes != null ? cam0.Attributes.GetClass() : "none")} environment={(cam0.Environment != null ? "own" : "world")}");
                int lights = 0;
                foreach (var l in All(start.GetTree().Root))
                    if (l is Godot.Light3D lt && lt.IsVisibleInTree() && lights++ < 12)
                        sb.AppendLine($"  light {lt.GetPath()} {lt.GetClass()} energy={lt.LightEnergy} color={lt.LightColor} cull_mask={lt.LightCullMask} indirect={lt.LightIndirectEnergy} shadow={lt.ShadowEnabled}");
            }
            foreach (var n in All(start))
            {
                if (!(n is Godot.MeshInstance3D mi) || mi.Mesh == null) continue;
                var line = new StringBuilder($"mesh {start.GetPathTo(n)} visible={mi.IsVisibleInTree()} surfaces={mi.Mesh.GetSurfaceCount()} layers={mi.Layers}");
                for (int i = 0; i < mi.Mesh.GetSurfaceCount(); i++)
                {
                    var m = mi.GetActiveMaterial(i);
                    if (m is Godot.ShaderMaterial sm) {
                        line.Append($" mat{i}=Shader({sm.Shader?.ResourcePath ?? sm.Shader?.GetClass()}) params:");
                        if (sm.Shader != null)
                            foreach (var u in sm.Shader.GetShaderUniformList())
                            {
                                var ud = u.AsGodotDictionary(); string un = (string)ud["name"]; var val = sm.GetShaderParameter(un);
                                string text = val.Obj is Godot.Texture2D tex ? $"texture({tex.GetSize()} '{tex.ResourcePath}')" : val.VariantType == Godot.Variant.Type.Nil ? "unset" : val.ToString();
                                line.Append($" {un}={text}");
                                if (val.Obj is Godot.Texture2D tex2) line.Append(TextureStats(tex2));
                            }
                        line.Append(ShaderSummary(sm.Shader));
                    }
                    else if (m is Godot.BaseMaterial3D bm) line.Append($" mat{i}=Standard(unshaded={bm.ShadingMode == Godot.BaseMaterial3D.ShadingModeEnum.Unshaded} color={bm.AlbedoColor} texture={(bm.AlbedoTexture != null ? "yes" : "no")} transparency={bm.Transparency} cull={bm.CullMode} " +
                        $"texture_path='{bm.AlbedoTexture?.ResourcePath}' texture_size={(bm.AlbedoTexture != null ? bm.AlbedoTexture.GetSize().ToString() : "-")} emission={bm.EmissionEnabled}" + (bm.EmissionEnabled ? $" emission_color={bm.Emission} energy={bm.EmissionEnergyMultiplier} emission_texture={(bm.EmissionTexture != null ? "yes" : "no")}" : "") +
                        $" metallic={bm.Metallic} roughness={bm.Roughness} specular={bm.MetallicSpecular} normal_map={(bm.NormalEnabled ? "yes" : "no")} vertex_color_as_albedo={bm.VertexColorUseAsAlbedo} fog_disabled={bm.DisableFog} no_depth_test={bm.NoDepthTest})");
                    else line.Append($" mat{i}={(m == null ? "none" : m.GetClass())}");
                }
                if (mi.Mesh is Godot.ArrayMesh uvMesh)
                    for (int i = 0; i < uvMesh.GetSurfaceCount() && i < 3; i++)
                    {
                        try
                        {
                            var arr = uvMesh.SurfaceGetArrays(i);
                            var uv = arr[(int)Godot.Mesh.ArrayType.TexUV].AsVector2Array();
                            var uv2 = arr[(int)Godot.Mesh.ArrayType.TexUV2].AsVector2Array();
                            if (uv.Length == 0) { line.Append($" surface{i}_uv=none"); continue; }
                            float x0 = float.MaxValue, y0 = float.MaxValue, x1 = float.MinValue, y1 = float.MinValue;
                            foreach (var t in uv) { x0 = Math.Min(x0, t.X); y0 = Math.Min(y0, t.Y); x1 = Math.Max(x1, t.X); y1 = Math.Max(y1, t.Y); }
                            line.Append($" surface{i}_uv=({x0:0.###},{y0:0.###})-({x1:0.###},{y1:0.###}) uv2={(uv2.Length > 0 ? "yes" : "no")} colors={(arr[(int)Godot.Mesh.ArrayType.Color].VariantType != Godot.Variant.Type.Nil ? "yes" : "no")}");
                        }
                        catch (Exception) { }
                    }
                var cam = mi.GetViewport()?.GetCamera3D();
                if (cam != null)
                {
                    var box = mi.GlobalTransform * mi.Mesh.GetAabb();
                    float minX = float.MaxValue, minY = float.MaxValue, maxX = float.MinValue, maxY = float.MinValue; bool any = false;
                    for (int c = 0; c < 8; c++)
                    {
                        var corner = box.GetEndpoint(c);
                        if (cam.IsPositionBehind(corner)) continue;
                        var sp = cam.UnprojectPosition(corner); any = true;
                        minX = Math.Min(minX, sp.X); minY = Math.Min(minY, sp.Y); maxX = Math.Max(maxX, sp.X); maxY = Math.Max(maxY, sp.Y);
                    }
                    line.Append(any ? $" screen=({minX:0},{minY:0})-({maxX:0},{maxY:0})" : " screen=behind camera");
                }
                sb.AppendLine(line.ToString());
                var sk = mi.GetNodeOrNull<Godot.Skeleton3D>(mi.Skeleton);
                if (sk != null && mi.Skin != null && mi.Mesh is Godot.ArrayMesh am && am.GetSurfaceCount() > 0)
                {
                    try
                    {
                        var arrays = am.SurfaceGetArrays(0);
                        var verts = arrays[(int)Godot.Mesh.ArrayType.Vertex].AsVector3Array();
                        var bones = arrays[(int)Godot.Mesh.ArrayType.Bones].AsInt32Array();
                        var weights = arrays[(int)Godot.Mesh.ArrayType.Weights].AsFloat32Array();
                        int per = bones.Length > 0 && verts.Length > 0 ? bones.Length / verts.Length : 0;
                        sb.AppendLine($"  skinned mesh: vertices={verts.Length} bone_slots_per_vertex={per} skin_binds={mi.Skin.GetBindCount()} skeleton_bones={sk.GetBoneCount()}");
                        {
                            // World rectangle of all skinned vertices in the current pose (the mesh's own AABB ignores the bones).
                            var min = new Godot.Vector3(float.MaxValue, float.MaxValue, float.MaxValue); var max = -min; int used = 0;
                            for (int v = 0; v < verts.Length; v++)
                            {
                                Godot.Vector3 now = Godot.Vector3.Zero; float sum = 0;
                                for (int k = 0; k < per; k++)
                                {
                                    float w = weights[v * per + k]; int bi = bones[v * per + k];
                                    if (w <= 0f || bi < 0 || bi >= mi.Skin.GetBindCount()) continue;
                                    int bone = mi.Skin.GetBindBone(bi); if (bone < 0) bone = sk.FindBone(mi.Skin.GetBindName(bi));
                                    if (bone < 0 || bone >= sk.GetBoneCount()) continue;
                                    now += w * (sk.GetBoneGlobalPose(bone) * mi.Skin.GetBindPose(bi) * verts[v]); sum += w;
                                }
                                if (sum <= 0f) continue;
                                var world = sk.GlobalTransform * now; used++;
                                min = new Godot.Vector3(Math.Min(min.X, world.X), Math.Min(min.Y, world.Y), Math.Min(min.Z, world.Z));
                                max = new Godot.Vector3(Math.Max(max.X, world.X), Math.Max(max.Y, world.Y), Math.Max(max.Z, world.Z));
                            }
                            string rect = "";
                            if (used > 0 && cam != null && !cam.IsPositionBehind(min) && !cam.IsPositionBehind(max))
                            {
                                float x0 = float.MaxValue, y0 = float.MaxValue, x1 = float.MinValue, y1 = float.MinValue;
                                for (int c = 0; c < 8; c++)
                                {
                                    var corner = new Godot.Vector3((c & 1) == 0 ? min.X : max.X, (c & 2) == 0 ? min.Y : max.Y, (c & 4) == 0 ? min.Z : max.Z);
                                    var sp = cam.UnprojectPosition(corner);
                                    x0 = Math.Min(x0, sp.X); y0 = Math.Min(y0, sp.Y); x1 = Math.Max(x1, sp.X); y1 = Math.Max(y1, sp.Y);
                                }
                                rect = $" screen=({x0:0},{y0:0})-({x1:0},{y1:0})";
                            }
                            sb.AppendLine($"  skinned bounds ({used} of {verts.Length} vertices): world min={min} max={max}{rect}");
                        }
                        int step = Math.Max(1, verts.Length / 10);
                        for (int v = 0, shown = 0; v < verts.Length && shown < 10 && per > 0; v += step, shown++)
                        {
                            Godot.Vector3 rest = Godot.Vector3.Zero, now = Godot.Vector3.Zero; float sum = 0; var desc = new StringBuilder();
                            for (int k = 0; k < per; k++)
                            {
                                float w = weights[v * per + k]; int bi = bones[v * per + k];
                                if (w <= 0f) continue;
                                int bone = bi >= 0 && bi < mi.Skin.GetBindCount() ? mi.Skin.GetBindBone(bi) : -1;
                                if (bone < 0 && bi >= 0 && bi < mi.Skin.GetBindCount()) bone = sk.FindBone(mi.Skin.GetBindName(bi));
                                if (bone < 0 || bone >= sk.GetBoneCount()) { desc.Append($" [index {bi} w={w:0.##} no bone]"); continue; }
                                var bind = mi.Skin.GetBindPose(bi);
                                rest += w * (sk.GetBoneGlobalRest(bone) * bind * verts[v]);
                                now += w * (sk.GetBoneGlobalPose(bone) * bind * verts[v]);
                                sum += w; desc.Append($" [{bi}:{sk.GetBoneName(bone)} w={w:0.##}]");
                            }
                            sb.AppendLine($"  vertex {v} pos={verts[v]} weights_sum={sum:0.##} bones:{desc} skinned_at_rest={rest} skinned_now={now}");
                        }
                    }
                    catch (Exception e) { sb.AppendLine($"  skinned mesh sample failed: {e.Message}"); }
                }
            }
        }

        // particles: every particle node: path, class, emitting, amount, visibility, render layers or canvas layer, the mesh or texture it draws with and its
        // material (shader or standard: texture yes/no, billboard mode), and where its origin lands on the screen of its camera (or its canvas position).
        static void Particles(Godot.Node root, StringBuilder sb)
        {
            int count = 0;
            foreach (var n in All(root))
            {
                if (!(n is Godot.GpuParticles3D || n is Godot.CpuParticles3D || n is Godot.GpuParticles2D || n is Godot.CpuParticles2D)) continue;
                count++;
                if (count > 60) break;
                var line = new StringBuilder($"particles {n.GetPath()} {n.GetClass()}");
                Godot.Material mat = null; string drawn = "";
                if (n is Godot.GpuParticles3D g3)
                {
                    line.Append($" emitting={g3.Emitting} amount={g3.Amount} visible={g3.IsVisibleInTree()} layers={g3.Layers}");
                    var pass = g3.DrawPass1; drawn = pass == null ? "no draw pass" : pass.GetClass();
                    mat = g3.MaterialOverride ?? pass?.SurfaceGetMaterial(0);
                }
                else if (n is Godot.CpuParticles3D c3)
                {
                    line.Append($" emitting={c3.Emitting} amount={c3.Amount} visible={c3.IsVisibleInTree()} layers={c3.Layers}");
                    drawn = c3.Mesh == null ? "no mesh" : c3.Mesh.GetClass();
                    mat = c3.MaterialOverride ?? c3.Mesh?.SurfaceGetMaterial(0);
                }
                else if (n is Godot.GpuParticles2D g2)
                {
                    line.Append($" emitting={g2.Emitting} amount={g2.Amount} visible={g2.IsVisibleInTree()} z={g2.ZIndex} pos={g2.GlobalPosition}");
                    drawn = g2.Texture == null ? "no texture" : "texture " + g2.Texture.GetSize(); mat = g2.Material;
                }
                else if (n is Godot.CpuParticles2D c2)
                {
                    line.Append($" emitting={c2.Emitting} amount={c2.Amount} visible={c2.IsVisibleInTree()} z={c2.ZIndex} pos={c2.GlobalPosition}");
                    drawn = c2.Texture == null ? "no texture" : "texture " + c2.Texture.GetSize(); mat = c2.Material;
                }
                line.Append($" draws={drawn}");
                if (mat is Godot.ShaderMaterial sm) line.Append($" material=Shader({sm.Shader?.ResourcePath ?? sm.Shader?.GetClass()})");
                else if (mat is Godot.BaseMaterial3D bm) line.Append($" material=Standard(texture={(bm.AlbedoTexture != null ? "yes" : "no")} billboard={bm.BillboardMode} transparency={bm.Transparency} color={bm.AlbedoColor})");
                else line.Append($" material={(mat == null ? "none" : mat.GetClass())}");
                if (n is Godot.Node3D n3)
                {
                    var cam = n3.GetViewport()?.GetCamera3D();
                    if (cam != null) line.Append(cam.IsPositionBehind(n3.GlobalPosition) ? " screen=behind camera" : $" screen={cam.UnprojectPosition(n3.GlobalPosition):0}");
                }
                sb.AppendLine(line.ToString());
            }
            sb.AppendLine($"particles: {count} node(s)");
        }

        // skin: for every SkinBoneDriver: how many bones it drives and moved in the last frame, the box around all bone origins (size 0 means a
        // collapsed skin), bones with zero scale, the meshes of the skeleton with their skin (bind count) and a few bones in detail: name, rest, pose,
        // the driving object (path, world transform, scale) and the bind pose of the skin.
        static void Skins(Godot.Node root, StringBuilder sb)
        {
            foreach (var n in All(root))
            {
                if (n.GetClass() != "SkinBoneDriver") continue;
                var sk = n.GetParent() as Godot.Skeleton3D;
                if (sk == null) continue;
                var info = (Godot.Collections.Dictionary)n.Call("get_debug_info");
                var line = new StringBuilder($"skin {sk.GetPath()} global_scale={sk.GlobalTransform.Basis.Scale}");
                foreach (var kv in info) line.Append($" {kv.Key}={kv.Value}");
                sb.AppendLine(line.ToString());
                foreach (var m in sk.GetChildren())
                    if (m is Godot.MeshInstance3D mi)
                        sb.AppendLine($"  skin_mesh {mi.Name} aabb_size={mi.GetAabb().Size} skin_binds={(mi.Skin != null ? mi.Skin.GetBindCount() : -1)} visible={mi.IsVisibleInTree()}");
                var skin = sk.GetChildren().OfType<Godot.MeshInstance3D>().Select(m => m.Skin).FirstOrDefault(s => s != null);
                int shown = 0, undriven = 0;
                for (int i = 0; i < sk.GetBoneCount() && shown < 6; i++)
                {
                    var d = (Godot.Collections.Dictionary)n.Call("get_bone_debug", i);
                    bool driven = (bool)d["driven"];
                    if (!driven && ++undriven > 2) continue;
                    if (driven && shown >= 4) continue;
                    shown++;
                    string bind = "n/a";
                    if (skin != null) for (int b = 0; b < skin.GetBindCount(); b++) if (skin.GetBindBone(b) == i || skin.GetBindName(b) == sk.GetBoneName(i)) { bind = skin.GetBindPose(b).ToString(); break; }
                    sb.AppendLine($"  bone {i} '{d["name"]}' driven={driven} rest={d["rest"]} pose_pos={d["pose_position"]} pose_rot={d["pose_rotation"]} pose_scale={d["pose_scale"]}" +
                        (driven ? $" object={d["object"]} object_world_scale={d["object_world_scale"]} object_local_scale={d["object_local_scale"]} axis_angle={d["axis_angle"]} object_world={d["applied_world"]}" : "") + $" bind={bind}");
                }
                // Bones whose scale is zero on an axis: who they are, their parents and what drives them. A skin that lies flat has these.
                int zeroShown = 0;
                for (int i = 0; i < sk.GetBoneCount() && zeroShown < 12; i++)
                {
                    var d = (Godot.Collections.Dictionary)n.Call("get_bone_debug", i);
                    var sc = (Godot.Vector3)d["pose_scale"];
                    if (Math.Abs(sc.X) > 1e-4f && Math.Abs(sc.Y) > 1e-4f && Math.Abs(sc.Z) > 1e-4f) continue;
                    zeroShown++;
                    var chain = new StringBuilder();
                    for (int b = sk.GetBoneParent(i); b >= 0; b = sk.GetBoneParent(b)) chain.Append($" <- {sk.GetBoneName(b)}(scale {sk.GetBonePoseScale(b)}, rest scale {sk.GetBoneRest(b).Basis.Scale})");
                    string driver = "";
                    if ((bool)d["driven"])
                    {
                        driver = $" driven by {d["object"]} (local scale {d["object_local_scale"]}, world scale {d["object_world_scale"]})";
                        var obj = sk.GetNodeOrNull((string)d["object"]) as Godot.Node3D ?? n.GetTree().Root.GetNodeOrNull((string)d["object"]) as Godot.Node3D;
                        for (var up = obj?.GetParent() as Godot.Node3D; up != null; up = up.GetParent() as Godot.Node3D)
                            driver += $" <- {up.Name}(scale {up.Scale}, rot {up.RotationDegrees})";
                        if (obj != null) driver += (obj.HasMeta("unity_file_scale") ? $" scale_in_scene_file={obj.GetMeta("unity_file_scale")}" : " scale_in_scene_file=not zero") + ScaleWriters(obj);
                    }
                    sb.AppendLine($"  zero_scale_bone {i} '{d["name"]}' pose_scale={sc} rest={d["rest"]}{driver} parents:{chain}");
                }
                sb.AppendLine($"  skeleton rotation_degrees={sk.GlobalRotationDegrees} scale={sk.Scale}, parents: " + Chain(sk));
            }
        }

        // For every layer mix of the trees on this player: whether the layer is additive, its blend amount, whether the node's track path is in the
        // mix's filter (the layer decides this node) and whether the layer's CURRENT state has a scale track for it. A filtered node whose current
        // state has no track gets nothing from the lower layers (Godot blends them away), where Unity keeps the lower layers' value.
        static string LayersFor(Godot.AnimationPlayer ap, Godot.Node n)
        {
            var sb = new StringBuilder();
            var rootNode = ap.GetNodeOrNull(ap.RootNode);
            if (rootNode == null) return "";
            var path = new Godot.NodePath(rootNode.GetPathTo(n).ToString());
            foreach (var node in All(ap.GetTree().Root))
            {
                if (!(node is Godot.AnimationTree tree) || tree.GetNodeOrNull(tree.AnimPlayer) != ap) continue;
                if (!(tree.TreeRoot is Godot.AnimationNodeBlendTree bt)) continue;
                for (int li = 1; li < 40; li++)
                {
                    if (!bt.HasNode($"Mix{li}")) break;
                    var mix = bt.GetNode($"Mix{li}");
                    bool additive = mix is Godot.AnimationNodeAdd2;
                    var amount = tree.Get(additive ? $"parameters/Mix{li}/add_amount" : $"parameters/Mix{li}/blend_amount");
                    bool filtered = mix.IsPathFiltered(path);
                    string state = "?";
                    string hasTrack = "?";
                    var layerSm = bt.GetNode($"Layer{li}") as Godot.AnimationNodeStateMachine;
                    var pb = tree.Get($"parameters/Layer{li}/playback").AsGodotObject() as Godot.AnimationNodeStateMachinePlayback;
                    if (layerSm != null && pb != null)
                    {
                        state = pb.GetCurrentNode();
                        if (state != "" && layerSm.HasNode(state) && layerSm.GetNode(state) is Godot.AnimationNodeAnimation an)
                            hasTrack = ap.HasAnimation(an.Animation) ? (ap.GetAnimation(an.Animation).FindTrack(path, Godot.Animation.TrackType.Scale3D) >= 0 || ap.GetAnimation(an.Animation).FindTrack(path, Godot.Animation.TrackType.Value) >= 0 ? "yes" : "no") : "no clip";
                        else hasTrack = "state is not a plain clip";
                    }
                    sb.Append($" layer{li}[{(additive ? "additive" : "override")} amount={amount} in_filter={filtered} state='{state}' state_has_track={hasTrack}]");
                }
            }
            return sb.ToString();
        }

        // The animation trees that play a player's clips: whether active, the state of every state machine and the blend amounts (layer weights),
        // so that "no clip writes this scale right now" can be told from "a clip writes it with weight 0".
        static string TreesOf(Godot.AnimationPlayer ap)
        {
            var sb = new StringBuilder();
            foreach (var node in All(ap.GetTree().Root))
            {
                if (!(node is Godot.AnimationTree tree) || tree.GetNodeOrNull(tree.AnimPlayer) != ap) continue;
                sb.Append($" tree[{tree.GetPath()} active={tree.Active}");
                int shown = 0;
                foreach (var prop in tree.GetPropertyList())
                {
                    string name = (string)prop["name"];
                    if (!name.StartsWith("parameters/") || shown >= 24) continue;
                    if (name.EndsWith("/playback")) { var pb = tree.Get(name).AsGodotObject() as Godot.AnimationNodeStateMachinePlayback; sb.Append($" {name.Substring(11)}='{pb?.GetCurrentNode()}'"); shown++; }
                    else if (name.EndsWith("blend_amount") || name.EndsWith("/scale") || name.EndsWith("/add_amount")) { sb.Append($" {name.Substring(11)}={tree.Get(name)}"); shown++; }
                }
                sb.Append("]");
            }
            return sb.ToString();
        }

        // The animation tracks that write the scale of a node (player, animation, number of keys, first and last key value): who makes it zero.
        static string ScaleWriters(Godot.Node n)
        {
            var sb = new StringBuilder();
            var seenPlayers = new HashSet<Godot.AnimationPlayer>();
            int shown = 0;
            foreach (var player in All(n.GetTree().Root))
            {
                if (!(player is Godot.AnimationPlayer ap)) continue;
                var rootNode = ap.GetNodeOrNull(ap.RootNode);
                if (rootNode == null) continue;
                foreach (string animName in ap.GetAnimationList())
                {
                    var anim = ap.GetAnimation(animName);
                    for (int t = 0; t < anim.GetTrackCount(); t++)
                    {
                        var tp = anim.TrackGetPath(t);
                        bool isScale = tp.GetConcatenatedSubNames() == "scale" || anim.TrackGetType(t) == Godot.Animation.TrackType.Scale3D;
                        if (!isScale || rootNode.GetNodeOrNull(new Godot.NodePath(tp.GetConcatenatedNames())) != n) continue;
                        int keys = anim.TrackGetKeyCount(t);
                        if (++shown > 6) return sb.ToString() + " ...";
                        if (!seenPlayers.Contains(ap)) { seenPlayers.Add(ap); sb.Append(TreesOf(ap)); sb.Append(LayersFor(ap, n)); }
                        sb.Append($" scale_written_by=[{rootNode.GetPath()}/{animName} keys={keys} enabled={anim.TrackIsEnabled(t)} first={(keys > 0 ? anim.TrackGetKeyValue(t, 0).ToString() : "-")} last={(keys > 0 ? anim.TrackGetKeyValue(t, keys - 1).ToString() : "-")}]");
                    }
                }
            }
            return shown == 0 ? " no_animation_writes_its_scale" : sb.ToString();
        }

        // For a hidden node: the animation tracks that write its "visible" (player, animation, number of keys, first key value) and the
        // last GameObject.SetActive call on it, so "who switched it off" has an answer (SetActive by a script, or a clip's active curve).
        static string HiddenBy(Godot.Node n)
        {
            var sb = new StringBuilder();
            string last = n.HasMeta("unity_last_set_active") ? n.GetMeta("unity_last_set_active").AsString() : null;
            if (last != null) sb.Append($" last_set_active=[{last}]");
            foreach (var player in All(n.GetTree().Root))
            {
                if (!(player is Godot.AnimationPlayer ap)) continue;
                var rootNode = ap.GetNodeOrNull(ap.RootNode);
                if (rootNode == null) continue;
                foreach (string animName in ap.GetAnimationList())
                {
                    var anim = ap.GetAnimation(animName);
                    for (int t = 0; t < anim.GetTrackCount(); t++)
                    {
                        var tp = anim.TrackGetPath(t);
                        if (tp.GetConcatenatedSubNames() != "visible") continue;
                        if (rootNode.GetNodeOrNull(new Godot.NodePath(tp.GetConcatenatedNames())) != n) continue;
                        int keys = anim.TrackGetKeyCount(t);
                        sb.Append($" animated_by=[{rootNode.GetPath()}/{animName} keys={keys} first={(keys > 0 ? anim.TrackGetKeyValue(t, 0).ToString() : "-")}]");
                    }
                }
            }
            return sb.ToString();
        }

        // blend: for every AnimationTree the blend positions and amounts of its nodes (the live values the scripts wrote) and the
        // state each state machine is in. visualonly: subtree= lists only VisualInstance3D and Camera3D nodes (no bones).
        static void BlendPositions(Godot.Node root, StringBuilder sb)
        {
            foreach (var n in All(root))
            {
                if (!(n is Godot.AnimationTree at) || !at.Active) continue;
                var line = new StringBuilder($"blend {at.GetPath()}:");
                foreach (var prop in at.GetPropertyList())
                {
                    string name = (string)prop["name"];
                    if (!name.StartsWith("parameters/")) continue;
                    if (name.EndsWith("blend_position") || name.EndsWith("blend_amount") || name.EndsWith("add_amount")) line.Append($" {name}={at.Get(name)}");
                    else if (name.EndsWith("/playback") && at.Get(name).Obj is Godot.AnimationNodeStateMachinePlayback pb) line.Append($" {name}='{pb.GetCurrentNode()}'");
                }
                sb.AppendLine(line.ToString());
            }
        }

        // What decides whether a mesh shows up in a camera: mesh and surfaces, materials, render layers, skeleton and skin, and where
        // its bounds are seen from the camera of its own viewport (inside the view or not).
        static void MeshDetails(Godot.MeshInstance3D mi, StringBuilder line)
        {
            var mesh = mi.Mesh;
            line.Append($" mesh={(mesh == null ? "none" : mesh.GetClass() + " surfaces=" + mesh.GetSurfaceCount())} layers={mi.Layers} cast_shadow={mi.CastShadow} skeleton={(mi.Skeleton.IsEmpty ? "none" : mi.Skeleton.ToString())} skin={(mi.Skin != null ? "set" : "none")}");
            if (mesh != null)
            {
                int missing = 0;
                for (int i = 0; i < mesh.GetSurfaceCount(); i++) if (mi.GetActiveMaterial(i) == null) missing++;
                line.Append($" surfaces_without_material={missing}");
                var aabb = mi.GlobalTransform * mesh.GetAabb();
                line.Append($" aabb_center={aabb.GetCenter()} aabb_size={aabb.Size}");
            }
            // The overlay cameras of camera stacks: the viewport they render into must show the world of the mesh.
            foreach (var n in All(mi.GetTree().Root))
            {
                if (n.GetClass() != "CameraStack") continue;
                int count = n.Get("overlays").AsGodotArray().Count;
                for (int i = 0; i < count; i++)
                {
                    var ovp = n.Call("get_overlay_viewport", i).AsGodotObject() as Godot.SubViewport;
                    var ocam = ovp?.GetCamera3D();
                    if (ocam == null) continue;
                    line.Append($" overlay{i}(cam={ocam.Name} cull_mask={ocam.CullMask} layer_match={(mi.Layers & ocam.CullMask) != 0} in_view={!ocam.IsPositionBehind(mi.GlobalTransform.Origin)} same_world={ovp.World3D == mi.GetWorld3D()} own_world={ovp.OwnWorld3D})");
                }
            }
            var vp = mi.GetViewport();
            var cam = vp?.GetCamera3D();
            if (cam == null) { line.Append(" camera=none"); return; }
            var local = cam.GlobalTransform.AffineInverse() * mi.GlobalTransform.Origin;
            line.Append($" camera={cam.Name} cull_mask={cam.CullMask} layer_match={(mi.Layers & cam.CullMask) != 0} in_front={local.Z < 0} in_view={!cam.IsPositionBehind(mi.GlobalTransform.Origin)} same_world={vp.World3D == mi.GetWorld3D()} cam_local={local}");
        }

        // overlaypng=DIR: the picture of every active overlay viewport of a camera stack, saved as DIR/overlay_<time>_<index>.png.
        static void OverlayPngs(Godot.Node root, string dir, StringBuilder sb)
        {
            try
            {
                System.IO.Directory.CreateDirectory(dir);
                foreach (var n in All(root))
                {
                    if (n.GetClass() != "CameraStack") continue;
                    int count = n.Get("overlays").AsGodotArray().Count;
                    for (int i = 0; i < count; i++)
                    {
                        var vp = n.Call("get_overlay_viewport", i).AsGodotObject() as Godot.SubViewport;
                        if (vp == null) { sb.AppendLine($"overlaypng: overlay {i} has no viewport (not active)"); continue; }
                        var img = vp.GetTexture().GetImage();
                        string file = System.IO.Path.Combine(dir, $"overlay_{Time.realtimeSinceStartup:0}s_{i}.png");
                        var err = img.SavePng(file);
                        sb.AppendLine($"overlaypng: {file} ({img.GetWidth()}x{img.GetHeight()}) -> {err}");
                    }
                }
            }
            catch (System.Exception e) { sb.AppendLine("overlaypng failed: " + e.Message); }
        }

        // at=X:Y (a screen position in pixels): every visible canvas item, tile layer or control that is drawn at that point, with
        // its path, z index, sorting layer and the object it belongs to (finds the node of a picture whose origin is unknown).
        static void NodesAt(Godot.SceneTree tree, string text, StringBuilder sb)
        {
            var xy = text.Split(':', ',');
            if (xy.Length != 2 || !float.TryParse(xy[0], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var x) ||
                !float.TryParse(xy[1], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var y)) { sb.AppendLine("at: expected at=X:Y"); return; }
            var screen = new Godot.Vector2(x, y);
            var camera = tree.Root.GetCamera2D();
            var world = camera != null ? tree.Root.GetCanvasTransform().AffineInverse() * screen : screen;
            int shown = 0;
            foreach (var n in All(tree.Root))
            {
                if (!(n is Godot.CanvasItem ci) || !ci.IsVisibleInTree()) continue;
                bool hit = false; string what = "";
                if (n is Godot.Control c) { hit = c.GetGlobalRect().HasPoint(c.GetViewport() == tree.Root && c.GetParent() is Godot.CanvasLayer ? screen : world) || c.GetGlobalRect().HasPoint(screen); what = $"control size={c.Size}"; }
                else if (n is Godot.Sprite2D s && s.Texture != null) { hit = s.GetRect().HasPoint(s.ToLocal(world)); what = $"sprite {s.Texture.GetSize()} z={s.ZIndex}"; }
                else if (n is Godot.TileMapLayer tl && tl.TileSet != null) { var cell = tl.LocalToMap(tl.ToLocal(world)); hit = tl.GetCellSourceId(cell) != -1; what = $"tile cell {cell} z={tl.ZIndex}"; }
                else if (n is Godot.ColorRect cr) { hit = cr.GetGlobalRect().HasPoint(screen); what = $"colorrect {cr.Color.ToHtml()}"; }
                if (!hit) continue;
                var owner = GameObject.OwnerOf(n);
                sb.AppendLine($"at {x}:{y}: {n.GetPath()} ({n.GetClass()}) {what} layer='{(n.Get("sorting_layer").AsString())}' object='{owner?.name}'");
                if (++shown >= 40) { sb.AppendLine("at: more not listed"); break; }
            }
            // 3D things whose bounding box covers the point on the screen of the camera of their viewport (a flat square that is not a canvas item:
            // a quad, a particle system, a sprite in the world). Several cover it when they overlap; the one that is not transparent decides.
            int shown3d = 0;
            foreach (var n in All(tree.Root))
            {
                if (!(n is Godot.VisualInstance3D vi) || !vi.IsVisibleInTree()) continue;
                var cam = vi.GetViewport()?.GetCamera3D();
                if (cam == null) continue;
                if ((vi.Layers & cam.CullMask) == 0) continue;
                var box = vi.GetAabb();
                if (box.Size == Godot.Vector3.Zero && !(vi is Godot.GpuParticles3D)) continue;
                float minX = float.MaxValue, minY = float.MaxValue, maxX = float.MinValue, maxY = float.MinValue;
                bool behind = false;
                for (int i = 0; i < 8; i++)
                {
                    var world3 = vi.GlobalTransform * box.GetEndpoint(i);
                    if (cam.IsPositionBehind(world3)) { behind = true; continue; }
                    var sp = cam.UnprojectPosition(world3);
                    minX = System.Math.Min(minX, sp.X); minY = System.Math.Min(minY, sp.Y); maxX = System.Math.Max(maxX, sp.X); maxY = System.Math.Max(maxY, sp.Y);
                }
                if (minX > maxX || x < minX || x > maxX || y < minY || y > maxY) continue;
                string mat = "";
                if (vi is Godot.GeometryInstance3D gi)
                {
                    var m = gi.MaterialOverride ?? (vi is Godot.MeshInstance3D mi && mi.Mesh != null && mi.Mesh.GetSurfaceCount() > 0 ? mi.GetActiveMaterial(0) : null);
                    mat = m == null ? " material=none" : m is Godot.StandardMaterial3D sm ? $" material=standard colour={sm.AlbedoColor.ToHtml()} texture={(sm.AlbedoTexture != null ? "yes" : "no")} unshaded={sm.ShadingMode == Godot.BaseMaterial3D.ShadingModeEnum.Unshaded} transparency={sm.Transparency}" : $" material={m.GetClass()}";
                }
                var owner3 = GameObject.OwnerOf(n);
                sb.AppendLine($"at {x}:{y}: 3D {n.GetPath()} ({n.GetClass()}) screen rect=({minX:0},{minY:0})-({maxX:0},{maxY:0}) size={maxX - minX:0}x{maxY - minY:0} layers={vi.Layers} camera={cam.GetPath()} cull_mask={cam.CullMask}{mat}{(behind ? " (partly behind the camera)" : "")} object='{owner3?.name}'");
                if (++shown3d >= 40) { sb.AppendLine("at: more 3D nodes not listed"); break; }
            }
            if (shown == 0 && shown3d == 0) sb.AppendLine($"at {x}:{y}: nothing is drawn there (the screen is cleared with the background colour)");
        }

        static IEnumerable<Godot.Node> All(Godot.Node n)
        {
            yield return n;
            foreach (var c in n.GetChildren()) foreach (var d in All(c)) yield return d;
        }

        static string Chain(Godot.Node n)
        {
            var sb = new StringBuilder();
            for (var a = n.GetParent(); a != null; a = a.GetParent())
            {
                bool vis = a is Godot.CanvasItem ci ? ci.Visible : a is Godot.Node3D n3 ? n3.Visible : a is Godot.CanvasLayer cl ? cl.Visible : true;
                string self = a.HasMeta("unity_self_active") ? (a.GetMeta("unity_self_active").AsBool() ? "+" : "-") : "";
                if (!vis || self == "-") sb.Append($" {a.Name}(visible={vis},self={self})");
            }
            return sb.Length == 0 ? "all ancestors shown" : "hidden by:" + sb;
        }

        static void Ui(Godot.Node root, StringBuilder sb)
        {
            foreach (var n in All(root))
            {
                if (n.GetClass() != "UIDocument") continue;
                var doc = (Godot.CanvasItem)n;
                Godot.Node r = null;
                foreach (var c in n.GetChildren()) if (c is Godot.Control) { r = c; break; }
                string inline = r != null && r.HasMeta("_uitk_inline") ? (string)r.GetMeta("_uitk_inline") : "(none)";
                var vta = n.Get("visual_tree_asset").AsGodotObject();
                sb.AppendLine($"ui {n.GetPath()}: uxml={(vta == null ? "NONE" : (vta as Godot.Resource)?.ResourcePath)}, document visible={doc.Visible} inTree={doc.IsVisibleInTree()}, root={(r == null ? "NOT BUILT" : $"visible={((Godot.Control)r).Visible} children={r.GetChildCount()}")}, root inline='{inline}', {Chain(n)}");
            }
        }

        // Visible controls that cover a large part of the screen: finds rectangles and popups that should be hidden.
        static void BigControls(Godot.SceneTree tree, StringBuilder sb)
        {
            var screen = tree.Root.GetVisibleRect().Size;
            var foundC = new List<(float area, string line)>();
            foreach (var n in All(tree.Root))
            {
                if (!(n is Godot.Control c) || !c.IsVisibleInTree() || n.GetClass() == "UIDocument") continue;
                if (c.Size.X < screen.X * 0.4f || c.Size.Y < screen.Y * 0.25f) continue;
                string color = c is Godot.ColorRect cr ? cr.Color.ToHtml() : c is Godot.TextureRect ? "texture" : c is Godot.Panel ? "panel" : "";
                foundC.Add((c.Size.X * c.Size.Y, $"big {n.GetPath()} ({n.GetClass()}) size={c.Size} modulate.a={c.Modulate.A:0.##} {color} {(n.HasMeta("unity_ui") ? "uGUI" : "")}"));
            }
            foundC.Sort((a, b) => b.area.CompareTo(a.area));
            foreach (var f in foundC.Take(40)) sb.AppendLine(f.line);
            if (foundC.Count > 40) sb.AppendLine($"big: {foundC.Count - 40} smaller ones not listed");
        }

        // Visible canvas items that are no Control (sprites, polygons, tile layers...) and cover a large part of the screen.
        static void BigCanvasItems(Godot.SceneTree tree, StringBuilder sb)
        {
            var screen = tree.Root.GetVisibleRect().Size;
            var canvas = tree.Root.GetCanvasTransform();
            var found = new List<(float area, string line)>();
            foreach (var n in All(tree.Root))
            {
                if (!(n is Godot.CanvasItem ci) || n is Godot.Control || !ci.IsVisibleInTree()) continue;
                Godot.Rect2? rect = null;
                if (n is Godot.Sprite2D sp && sp.Texture != null) { var ts = sp.Texture.GetSize() * sp.GlobalScale.Abs(); rect = new Godot.Rect2(sp.GlobalPosition - (sp.Centered ? ts / 2f : Godot.Vector2.Zero), ts); }
                else if (n is Godot.Polygon2D pg && pg.Polygon.Length > 2) { var xf = pg.GlobalTransform; Godot.Rect2 r = new Godot.Rect2(xf * pg.Polygon[0], Godot.Vector2.Zero); foreach (var pt in pg.Polygon) r = r.Expand(xf * pt); rect = r; }
                else if (n is Godot.TextureRect) continue;
                if (rect == null) continue;
                var on = canvas * rect.Value.Size; // Size in screen pixels.
                if (Math.Abs(on.X) < screen.X * 0.4f || Math.Abs(on.Y) < screen.Y * 0.25f) continue;
                found.Add((Math.Abs(on.X * on.Y), $"bigitem {n.GetPath()} ({n.GetClass()}) rect={rect} modulate={ci.Modulate.ToHtml()} z={ci.ZIndex} sorting={ci.Get("sorting_layer")}/{ci.Get("order_in_layer")}"));
            }
            found.Sort((a, b) => b.area.CompareTo(a.area));
            foreach (var f in found.Take(40)) sb.AppendLine(f.line);
            if (found.Count > 40) sb.AppendLine($"bigitem: {found.Count - 40} smaller ones not listed");
        }

        // static=Type.member: the value of a static field or property of a script type (a singleton's instance), with its node path.
        static void StaticValue(string spec, StringBuilder sb)
        {
            int dot = spec.LastIndexOf('.');
            if (dot <= 0) { sb.AppendLine($"static: '{spec}' is not Type.member"); return; }
            string typeName = spec.Substring(0, dot), member = spec.Substring(dot + 1);
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
            {
                System.Type[] types;
                try { types = asm.GetTypes(); } catch (System.Reflection.ReflectionTypeLoadException e) { types = Array.FindAll(e.Types, t => t != null); }
                foreach (var t in types)
                {
                    if (t.Name != typeName) continue;
                    const System.Reflection.BindingFlags flags = System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.FlattenHierarchy;
                    object v;
                    try { v = t.GetField(member, flags)?.GetValue(null) ?? t.GetProperty(member, flags)?.GetValue(null); }
                    catch (Exception e) { sb.AppendLine($"static {spec}: {e.GetType().Name}"); return; }
                    if (v is Object o) sb.AppendLine($"static {spec} = {o.GetType().Name} at {UnityTrace.PathOf(o)} (null by Unity's ==: {o == null})");
                    else sb.AppendLine($"static {spec} = {(v == null ? "null" : v.ToString())}");
                    return;
                }
            }
            sb.AppendLine($"static: no type named {typeName}");
        }

        // sort=Name: the draw order data (sorting layer, order, z index, y sort) of every tile layer and of every item below an object
        // whose name contains Name, with the project's sorting layers in order and the position, to compare with Unity's order.
        static void Sorting(Godot.Node root, string part, StringBuilder sb)
        {
            var layers = Godot.ProjectSettings.HasSetting("rendering/2d/sorting/layers") ? Godot.ProjectSettings.GetSetting("rendering/2d/sorting/layers").ToString() : "(setting not present)";
            sb.AppendLine($"sorting layers (back to front): {layers}");
            int shown = 0;
            foreach (var n in All(root))
            {
                if (!(n is Godot.CanvasItem ci)) continue;
                bool tile = n.GetClass() == "TileMapLayer";
                bool under = false;
                for (var a = n; a != null && !under; a = a.GetParent()) under = a.Name.ToString().IndexOf(part, StringComparison.OrdinalIgnoreCase) >= 0;
                // Sprites, and the nodes of a Sorting Group (they carry the group's layer, order or z index) so that the group is shown too.
                bool grouped = n is Godot.Node2D && !(n is Godot.Sprite2D || n is Godot.AnimatedSprite2D) && (ci.Get("sorting_layer").ToString() != "" || (int)ci.Get("order_in_layer") != 0 || ci.ZIndex != 0);
                if (!tile && !(under && (n is Godot.Sprite2D || n is Godot.AnimatedSprite2D || grouped))) continue;
                string pos = n is Godot.Node2D n2 ? n2.GlobalPosition.ToString() : "";
                sb.AppendLine($"sort {n.GetPath()} ({n.GetClass()}) layer='{ci.Get("sorting_layer")}' order={ci.Get("order_in_layer")} z={ci.ZIndex} zrel={ci.ZAsRelative} ysort={(n is Godot.Node2D ? ((Godot.Node2D)n).YSortEnabled.ToString() : "")} pos={pos} visible={ci.IsVisibleInTree()}");
                if (++shown >= 80) { sb.AppendLine("sort: more than 80, list cut"); break; }
            }
        }

        // uidump=Text: every element of the UI document whose uxml path or object name contains Text, with class, USS classes, rectangle,
        // visibility, opacity and the length of its text, to see whether the tree has size, text and is shown.
        static void UiDump(Godot.Node root, string part, StringBuilder sb)
        {
            foreach (var n in All(root))
            {
                if (n.GetClass() != "UIDocument") continue;
                var vta = n.Get("visual_tree_asset").AsGodotObject() as Godot.Resource;
                string uxml = vta?.ResourcePath ?? "";
                if (uxml.IndexOf(part, StringComparison.OrdinalIgnoreCase) < 0 && n.GetPath().ToString().IndexOf(part, StringComparison.OrdinalIgnoreCase) < 0) continue;
                sb.AppendLine($"uidump {n.GetPath()} uxml={uxml}");
                int lines = 0;
                void Walk(Godot.Node e, int depth)
                {
                    if (lines++ > 150) return;
                    if (e is Godot.Control c)
                    {
                        string classes = "";
                        try { if (!c.HasMethod("get_classes")) throw new InvalidOperationException(); var cl = c.Call("get_classes"); classes = string.Join(" ", cl.AsStringArray()); } catch { }
                        object text = c.Get("text").VariantType == Godot.Variant.Type.String ? c.Get("text").AsString().Length : (object)"-";
                        sb.AppendLine($"{new string(' ', depth * 2)}el {c.Name} ({c.GetClass()}) .{classes} pos={c.Position} size={c.Size} visible={c.Visible} shown={c.IsVisibleInTree()} opacity={c.Modulate.A:0.##} textLen={text}");
                    }
                    foreach (var ch in e.GetChildren()) Walk(ch, depth + 1);
                }
                foreach (var ch in n.GetChildren()) Walk(ch, 1);
                if (lines > 150) sb.AppendLine("uidump: more than 150 elements, list cut");
            }
        }

        static void Find(Godot.Node root, string part, StringBuilder sb)
        {
            int shown = 0;
            foreach (var n in All(root))
            {
                if (n.Name.ToString().IndexOf(part, StringComparison.OrdinalIgnoreCase) < 0) continue;
                string vis = n is Godot.CanvasItem ci ? $"visible={ci.Visible} inTree={ci.IsVisibleInTree()}" : n is Godot.Node3D n3 ? $"visible={n3.Visible}" : "";
                sb.AppendLine($"find {n.GetPath()} ({n.GetClass()}) {vis} {Chain(n)}");
                if (++shown >= 30) { sb.AppendLine("find: more than 30, list cut"); break; }
            }
            if (shown == 0) sb.AppendLine($"find: no node has \"{part}\" in its name");
        }

        static void Tags(Godot.Node root, StringBuilder sb)
        {
            var tags = new SortedDictionary<string, int[]>();
            foreach (var n in All(root))
            {
                if (!n.HasMeta("unity_tag")) continue;
                string t = (string)n.GetMeta("unity_tag");
                if (!tags.TryGetValue(t, out var c)) tags[t] = c = new int[2];
                c[0]++;
                if (n.IsInGroup(t)) c[1]++;
            }
            foreach (var kv in tags) sb.AppendLine($"tag {kv.Key}: {kv.Value[0]} nodes, {kv.Value[1]} in the group of the same name");
            if (tags.Count == 0) sb.AppendLine("tag: no node has a unity_tag");
        }

        static string UnityCameraInfo(Godot.Node n)
        {
            var d = n.GetMeta("unity_camera").AsGodotDictionary();
            var parts = new List<string>();
            foreach (var k in d.Keys) parts.Add($"{k}={d[k]}");
            return string.Join(" ", parts);
        }

        static void Cameras(Godot.Node root, StringBuilder sb)
        {
            foreach (var b in UnityRuntime.AllBehaviours())
                if (b is global::Cinemachine.CinemachineVirtualCameraBase v)
                    sb.AppendLine($"cinemachine {v.gameObject.Node.GetPath()} ({v.GetType().Name}): live={v.IsLive} priority={v.Priority} follow={(v.Follow == null ? "none" : v.Follow.gameObject.Node.GetPath().ToString() + " at " + v.Follow.position)}");
            foreach (var b in UnityRuntime.AllBehaviours())
                if (b is global::Cinemachine.CinemachineConfiner2D cf)
                {
                    var shape = cf.BoundingShape2D ?? cf.m_BoundingShape2D;
                    string info = shape == null ? "no shape assigned" : $"shape {shape.GetType().Name} on {shape.gameObject.Node.GetPath()}, bounds center={shape.bounds.center} size={shape.bounds.size}";
                    sb.AppendLine($"confiner {cf.gameObject.Node.GetPath()} ({cf.GetType().FullName}): {info}; live camera here={CinemachineRuntime.Live != null && CinemachineRuntime.Live.gameObject == cf.gameObject}, clamp active={shape != null && shape.bounds.size.x > 0f && shape.bounds.size.y > 0f}");
                }
            // How many visible canvas items sit on which render layers (a count per mask, no names).
            var layerCount = new SortedDictionary<uint, int>();
            foreach (var n in All(root)) if (n is Godot.CanvasItem ci && ci.IsVisibleInTree()) { layerCount.TryGetValue(ci.VisibilityLayer, out var k); layerCount[ci.VisibilityLayer] = k + 1; }
            sb.AppendLine("visible canvas items per visibility_layer: " + string.Join(", ", System.Linq.Enumerable.Select(layerCount, kv => $"{kv.Key}:{kv.Value}")));
            foreach (var n in All(root))
            {
                if (n.GetClass() == "CameraStack")
                {
                    var ov = n.Get("overlays").AsGodotArray();
                    sb.AppendLine($"camerastack {n.GetPath()}: base_camera={n.Get("base_camera")} overlays={ov.Count} base_canvas_cull_mask={n.Get("base_canvas_cull_mask").AsInt64()} auto_layer={n.Get("auto_layer")}");
                    for (int i = 0; i < ov.Count; i++)
                    {
                        bool active = n.Call("is_overlay_active", i).AsBool();
                        var cam = n.Call("get_overlay_camera", i).AsGodotObject() as Godot.Node;
                        sb.AppendLine($"  overlay {i}: {ov[i]} active={active} camera={(cam == null ? "none" : cam.GetPath().ToString())}" + (cam is Godot.Camera3D oc ? $" cull_mask={oc.CullMask} current={oc.Current}" : ""));
                    }
                }
                if (n is Godot.Camera3D c3)
                {
                    var vp = c3.GetViewport();
                    string target = vp is Godot.SubViewport sv ? $"SubViewport {sv.Size} transparent_bg={sv.TransparentBg}" : vp is Godot.Window w ? $"window transparent_bg={w.TransparentBg}" : vp?.GetClass() ?? "none";
                    sb.AppendLine($"camera3d {n.GetPath()}: current={c3.Current} cull_mask={c3.CullMask} at {c3.GlobalPosition}, background mode={c3.BackgroundMode} colour={c3.BackgroundColor}, renders into {target}, {Chain(n)}" + (n.HasMeta("unity_camera") ? $", unity_camera: {UnityCameraInfo(n)}" : ""));
                }
                else if (n is Godot.Camera2D c2) sb.AppendLine($"camera2d {n.GetPath()}: enabled={c2.Enabled} at {c2.GlobalPosition}, background mode={c2.BackgroundMode} colour={c2.BackgroundColor}, {Chain(n)}");
            }
        }
    }
}
