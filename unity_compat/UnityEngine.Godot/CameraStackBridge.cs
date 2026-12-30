using System;
using System.Collections.Generic;
using System.Text;
using UnityEngine.Rendering.Universal;

namespace UnityEngine
{
    // Unity's camera stacking (URP): UniversalAdditionalCameraData.cameraStack lists the overlay cameras of a base camera. The engine draws
    // them with a CameraStack node under the base camera (module camera_stack). The importer builds that node for the stacks stored in the
    // scene; this bridge keeps the node in step with the list when a script changes it, and builds the node when a script starts a stack.
    static class CameraStackBridge
    {
        sealed class State
        {
            public bool pulled;
            public string signature = "";
        }

        static readonly List<WeakReference<UniversalAdditionalCameraData>> tracked = new List<WeakReference<UniversalAdditionalCameraData>>();
        static readonly System.Runtime.CompilerServices.ConditionalWeakTable<UniversalAdditionalCameraData, State> states = new System.Runtime.CompilerServices.ConditionalWeakTable<UniversalAdditionalCameraData, State>();

        internal static void Track(UniversalAdditionalCameraData d) => tracked.Add(new WeakReference<UniversalAdditionalCameraData>(d));

        // The data of a camera, with what the importer kept of the Unity file (camera type, clear depth, shadows).
        internal static UniversalAdditionalCameraData Create(Camera camera)
        {
            var d = new UniversalAdditionalCameraData();
            var node = camera?.GodotNode;
            if (node != null && node.HasMeta("unity_camera") && node.GetMeta("unity_camera").Obj is Godot.Collections.Dictionary info)
            {
                if (info.ContainsKey("overlay") && (bool)info["overlay"].Obj) d.renderType = CameraRenderType.Overlay;
                if (info.ContainsKey("clear_depth")) d.clearDepth = (bool)info["clear_depth"].Obj;
                if (info.ContainsKey("render_shadows")) d.renderShadows = (bool)info["render_shadows"].Obj;
                if (info.ContainsKey("post_processing")) d.renderPostProcessing = (bool)info["post_processing"].Obj;
            }
            return d;
        }

        // The engine node of a camera, or null when the camera's object is gone (scene change, Destroy).
        static Godot.Node NodeOf(Camera c)
        {
            try
            {
                var go = c?.gameObject;
                if (go == null || !Godot.GodotObject.IsInstanceValid(go.node)) return null;
                var n = c.GodotNode;
                return n != null && Godot.GodotObject.IsInstanceValid(n) ? n : null;
            }
            catch (Exception) { return null; }
        }

        static Godot.Node FindStack(Godot.Node cameraNode)
        {
            foreach (var c in cameraNode.GetChildren()) if (c.GetClass() == "CameraStack") return c;
            return null;
        }

        static Camera CameraOf(Godot.Node n)
        {
            var go = GameObject.OwnerOf(n);
            return go?.GetComponent<Camera>();
        }

        static long CameraFileId(Godot.Node n)
            => n != null && n.HasMeta("unity_camera") && n.GetMeta("unity_camera").Obj is Godot.Collections.Dictionary d && d.ContainsKey("file_id") ? System.Convert.ToInt64(d["file_id"].Obj) : 0;

        // The canvases the importer bound to a camera (Screen Space - Camera): they are drawn by that overlay.
        static void CollectCanvasLayers(Godot.Node root, long cameraId, Godot.Node stack, Godot.Collections.Array result)
        {
            if (cameraId == 0 || root == null) return;
            var todo = new Stack<Godot.Node>();
            todo.Push(root);
            while (todo.Count > 0)
            {
                var n = todo.Pop();
                if (n is Godot.CanvasLayer cl && cl.HasMeta("unity_canvas_camera") && System.Convert.ToInt64(cl.GetMeta("unity_canvas_camera").Obj) == cameraId)
                    result.Add(stack.GetPathTo(cl));
                foreach (var c in n.GetChildren()) todo.Push(c);
            }
        }

        internal static void Tick()
        {
            for (int i = tracked.Count - 1; i >= 0; i--)
            {
                if (!tracked[i].TryGetTarget(out var d)) { tracked.RemoveAt(i); continue; }
                Camera baseCam;
                Godot.Node node;
                try
                {
                    baseCam = d.gameObject?.GetComponent<Camera>();
                    node = NodeOf(baseCam);
                }
                catch (Exception) { continue; }
                if (node == null || !Godot.GodotObject.IsInstanceValid(node) || !node.IsInsideTree()) continue;
                if (d.renderType != CameraRenderType.Base) continue;
                Sync(d, baseCam, node);
            }
        }

        static void Sync(UniversalAdditionalCameraData d, Camera baseCam, Godot.Node node)
        {
            var state = states.GetOrCreateValue(d);
            var stack = FindStack(node);
            if (!state.pulled)
            {
                // First look: what the importer built is the starting list.
                state.pulled = true;
                if (stack != null && d.cameraStack.Count == 0)
                {
                    var overlays = stack.Get("overlays").AsGodotArray();
                    foreach (var o in overlays)
                    {
                        var res = o.As<Godot.Resource>();
                        var target = stack.GetNodeOrNull(res.Get("camera").AsNodePath());
                        var cam = target != null ? CameraOf(target) : null;
                        if (cam != null) d.cameraStack.Add(cam);
                    }
                    state.signature = Signature(d, baseCam);
                    return;
                }
            }
            string sig = Signature(d, baseCam);
            if (sig == state.signature) return;
            state.signature = sig;

            var wanted = new List<Camera>();
            foreach (var c in d.cameraStack)
            {
                var n = NodeOf(c);
                if (n == null || !n.IsInsideTree() || !c.enabled || n == node) continue;
                wanted.Add(c);
            }
            if (wanted.Count == 0)
            {
                if (stack != null)
                {
                    stack.Call("clear_overlays");
                    if (stack.HasMeta("unity_stack_runtime")) { stack.GetParent().RemoveChild(stack); stack.QueueFree(); }
                }
                return;
            }
            if (stack == null)
            {
                stack = (Godot.Node)Godot.ClassDB.Instantiate("CameraStack").Obj;
                stack.Name = "CameraStack";
                stack.SetMeta("unity_stack_runtime", true);
                node.AddChild(stack);
            }
            var list = new Godot.Collections.Array();
            foreach (var c in wanted)
            {
                var ov = (Godot.Resource)Godot.ClassDB.Instantiate("CameraOverlay").Obj;
                ov.Set("camera", stack.GetPathTo(NodeOf(c)));
                var ucd = c.gameObject.GetComponent<UniversalAdditionalCameraData>();
                ov.Set("clear_depth", ucd == null || ucd.clearDepth);
                ov.Set("render_shadows", ucd == null || ucd.renderShadows);
                if (!(NodeOf(c) is Godot.Camera3D)) ov.Set("canvas_cull_mask", (long)(uint)c.cullingMask);
                var layers = new Godot.Collections.Array();
                CollectCanvasLayers(UnityRuntime.Tree.Root, CameraFileId(NodeOf(c)), stack, layers);
                ov.Set("canvas_layers", layers);
                list.Add(ov);
            }
            stack.Set("overlays", list);
            if (!(node is Godot.Camera3D)) stack.Set("base_canvas_cull_mask", (long)(uint)baseCam.cullingMask);
        }

        // Changes whenever the list or something an overlay entry is built from changes.
        static string Signature(UniversalAdditionalCameraData d, Camera baseCam)
        {
            var sb = new StringBuilder();
            sb.Append(baseCam.cullingMask).Append('|');
            foreach (var c in d.cameraStack)
            {
                var n = NodeOf(c);
                if (n == null) { sb.Append("x;"); continue; }
                var ucd = c.gameObject.GetComponent<UniversalAdditionalCameraData>();
                sb.Append(n.GetInstanceId()).Append(',').Append(c.enabled ? 1 : 0).Append(',').Append(c.cullingMask).Append(',')
                  .Append(ucd == null || ucd.clearDepth ? 1 : 0).Append(ucd == null || ucd.renderShadows ? 1 : 0).Append(n.IsInsideTree() ? 1 : 0).Append(';');
            }
            return sb.ToString();
        }
    }
}
