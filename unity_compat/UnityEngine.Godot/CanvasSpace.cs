using System;

namespace UnityEngine
{
    // A Screen Space - Camera canvas is a real object in front of its camera: plane distance away, facing it, and scaled so that one
    // canvas unit (after the Canvas Scaler factor) is one pixel of the screen. The importer puts the 3D objects below such a canvas
    // under a holder (meta unity_canvas_space); this places the holder every frame. A World Space canvas keeps the transform it got
    // at import, nothing to do here.
    static class CanvasSpace
    {
        // World units of one screen pixel at the canvas plane.
        internal static float UnitsPerPixel(bool orthographic, float orthoSize, float fovDegrees, float planeDistance, float screenHeight)
        {
            if (screenHeight <= 0f) return 1f;
            // Camera3D.size is the full visible height (Unity's orthographicSize is half of it).
            float half = orthographic ? orthoSize * 0.5f : planeDistance * (float)Math.Tan(fovDegrees * Math.PI / 360.0);
            return 2f * half / screenHeight;
        }

        internal static void Wire(Godot.Node holder)
        {
            var info = (Godot.Collections.Dictionary)holder.GetMeta("unity_canvas_space");
            if ((int)(long)info["mode"] != 1 || holder.HasMeta("_unity_canvas_space_wired")) return;
            holder.SetMeta("_unity_canvas_space_wired", true);
            if (!(holder is Godot.Node3D h)) return;
            long cameraId = info.ContainsKey("camera") ? System.Convert.ToInt64(info["camera"].Obj) : 0;
            float plane = System.Convert.ToSingle(info["plane_distance"].Obj);
            Godot.Camera3D cached = null;
            void Update()
            {
                if (!Godot.GodotObject.IsInstanceValid(h) || !h.IsInsideTree()) return;
                if (cached == null || !Godot.GodotObject.IsInstanceValid(cached) || !cached.IsInsideTree()) cached = FindCamera(h, cameraId);
                if (cached == null) return;
                var window = h.GetWindow();
                float height = window != null ? window.Size.Y / window.ContentScaleFactor : h.GetViewport().GetVisibleRect().Size.Y;
                float factor = h.GetParent() != null && h.GetParent().HasMeta("_unity_scaler_factor") ? System.Convert.ToSingle(h.GetParent().GetMeta("_unity_scaler_factor").Obj) : 1f;
                bool ortho = cached.Projection == Godot.Camera3D.ProjectionType.Orthogonal;
                float s = factor * UnitsPerPixel(ortho, cached.Size, cached.Fov, plane, height);
                if (!(s > 1e-9f) || float.IsNaN(s) || float.IsInfinity(s)) return; // keep the last valid placement
                if (h.IsAncestorOf(cached))
                {
                    // The camera is a child of its own canvas (the canvas must not be placed after it: the camera would move with every
                    // placement). Only the scale comes from the camera and the screen, position and rotation stay as saved; the camera's
                    // own position below the canvas scales with it, the camera's size, near and far do not.
                    var rot = info.ContainsKey("rotation") ? info["rotation"].AsQuaternion() : Godot.Quaternion.Identity;
                    h.Transform = new Godot.Transform3D(new Godot.Basis(rot).Scaled(new Godot.Vector3(s, s, s)), h.Position);
                    return;
                }
                var cam = cached.GlobalTransform;
                var basis = cam.Basis.Orthonormalized().Scaled(new Godot.Vector3(s, s, s));
                h.GlobalTransform = new Godot.Transform3D(basis, cam.Origin - cam.Basis.Z.Normalized() * plane);
            }
            void Frame() => Update();
            var tree = holder.GetTree();
            tree.ProcessFrame += Frame;
            holder.TreeExiting += () => tree.ProcessFrame -= Frame;
            Update();
        }

        static Godot.Camera3D FindCamera(Godot.Node from, long fileId)
        {
            if (fileId != 0)
            {
                var todo = new System.Collections.Generic.Stack<Godot.Node>();
                todo.Push(from.GetTree().Root);
                while (todo.Count > 0)
                {
                    var n = todo.Pop();
                    if (n is Godot.Camera3D c && n.HasMeta("unity_camera") && n.GetMeta("unity_camera").Obj is Godot.Collections.Dictionary d && d.ContainsKey("file_id") && System.Convert.ToInt64(d["file_id"].Obj) == fileId) return c;
                    foreach (var ch in n.GetChildren()) todo.Push(ch);
                }
            }
            return from.GetViewport()?.GetCamera3D();
        }
    }
}
