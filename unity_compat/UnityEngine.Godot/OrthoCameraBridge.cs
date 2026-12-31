using System;

namespace UnityEngine
{
    // A Unity scene often keeps its camera in a 3D scene (orthographic, looking at the 2D level) while the level itself is a 2D scene.
    // Godot's 2D canvas does not follow a Camera3D, so the orthographic camera drives the canvas transform of the main window:
    // position times pixels per unit with y flipped, zoom = window height / (2 * size * pixels per unit). A Camera2D that exists
    // takes precedence and nothing is changed then.
    static class OrthoCameraBridge
    {
        static bool driving;

        internal static void Tick()
        {
            var tree = UnityRuntime.Tree;
            if (tree == null) return;
            var vp = tree.Root;
            var cam3 = vp.GetCamera3D();
            bool has2D = false;
            foreach (var root in UnityRuntime.SearchRoots()) if (root is Godot.Node2D) { has2D = true; break; }
            if (vp.GetCamera2D() != null || cam3 == null || cam3.Projection != Godot.Camera3D.ProjectionType.Orthogonal || !has2D)
            {
                if (driving) { vp.CanvasTransform = Godot.Transform2D.Identity; driving = false; }
                return;
            }
            const float ppu = UnityConvert.PixelsPerUnit;
            var size = vp.GetVisibleRect().Size;
            float halfHeightUnits = Math.Max(0.0001f, cam3.Size * 0.5f);
            float zoom = size.Y / (2f * halfHeightUnits * ppu);
            var pos = cam3.GlobalPosition;
            var center = new Godot.Vector2(pos.X * ppu, -pos.Y * ppu);
            vp.CanvasTransform = new Godot.Transform2D(new Godot.Vector2(zoom, 0), new Godot.Vector2(0, zoom), size * 0.5f - center * zoom);
            driving = true;
        }
    }
}
