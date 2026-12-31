using System.Collections.Generic;

namespace UnityEngine
{
    // Unity's Sprite Mask: sprites whose mask interaction is "inside" are visible only where a mask sprite is drawn, sprites
    // with "outside" only where it is not. The mask sprites are mirrored into a SubViewport of the window's size that shows
    // the same world (same canvas transform); the masked sprites' shader reads that picture by screen position.
    static class UnitySpriteMasks
    {
        static readonly List<Godot.Sprite2D> masks = new List<Godot.Sprite2D>();
        static readonly List<Godot.Sprite2D> mirrors = new List<Godot.Sprite2D>();
        static readonly List<Godot.CanvasItem> masked = new List<Godot.CanvasItem>();
        static Godot.SubViewport view;
        internal static bool Active => masks.Count > 0 || masked.Count > 0;

        internal static void Register(Godot.Node n)
        {
            if (n.HasMeta("unity_sprite_mask") && n is Godot.Sprite2D s && !masks.Contains(s)) { masks.Add(s); mirrors.Add(null); }
            if (n.HasMeta("unity_mask_interaction") && n is Godot.CanvasItem c && c.Material is Godot.ShaderMaterial && !masked.Contains(c)) masked.Add(c);
            if (Active && UnityRuntime.Tree != null) UnityRuntime.EnsureStarted(UnityRuntime.Tree);
        }

        static void EnsureView()
        {
            if (view != null && Godot.GodotObject.IsInstanceValid(view)) return;
            view = new Godot.SubViewport { Name = "UnitySpriteMaskView", TransparentBg = true, RenderTargetUpdateMode = Godot.SubViewport.UpdateMode.Always, Disable3D = true, HandleInputLocally = false, GuiDisableInput = true };
            UnityRuntime.Tree.Root.AddChild(view);
        }

        internal static void Tick()
        {
            if (UnityRuntime.Tree == null || !Active) return;
            for (int i = masks.Count - 1; i >= 0; i--)
                if (!Godot.GodotObject.IsInstanceValid(masks[i])) { if (mirrors[i] != null && Godot.GodotObject.IsInstanceValid(mirrors[i])) mirrors[i].QueueFree(); masks.RemoveAt(i); mirrors.RemoveAt(i); }
            masked.RemoveAll(c => !Godot.GodotObject.IsInstanceValid(c));
            if (masked.Count == 0) return;
            EnsureView();
            var root = UnityRuntime.Tree.Root;
            var size = new Godot.Vector2I(System.Math.Max(1, root.Size.X), System.Math.Max(1, root.Size.Y));
            if (view.Size != size) view.Size = size;
            view.CanvasTransform = root.GetFinalTransform() * root.GetCanvasTransform();
            float cutoff = 0f;
            for (int i = 0; i < masks.Count; i++)
            {
                var m = masks[i];
                var info = m.HasMeta("unity_sprite_mask") ? m.GetMeta("unity_sprite_mask").AsGodotDictionary() : null;
                bool on = info != null && (!info.ContainsKey("enabled") || info["enabled"].AsBool()) && ParentsVisible(m);
                if (mirrors[i] == null || !Godot.GodotObject.IsInstanceValid(mirrors[i]))
                {
                    mirrors[i] = new Godot.Sprite2D { Name = "Mirror" };
                    view.AddChild(mirrors[i]);
                }
                var r = mirrors[i];
                r.Texture = m.Texture; r.RegionEnabled = m.RegionEnabled; r.RegionRect = m.RegionRect; r.Offset = m.Offset;
                r.FlipH = m.FlipH; r.FlipV = m.FlipV; r.TextureFilter = m.TextureFilter; r.Centered = m.Centered;
                r.GlobalTransform = m.GlobalTransform;
                r.Visible = on;
                if (info != null && info.ContainsKey("alpha_cutoff")) cutoff = (float)info["alpha_cutoff"].AsDouble();
            }
            var tex = view.GetTexture();
            foreach (var c in masked)
            {
                var mat = (Godot.ShaderMaterial)c.Material;
                mat.SetShaderParameter("mask_tex", tex);
                mat.SetShaderParameter("mask_ready", true);
                mat.SetShaderParameter("cutoff", cutoff);
            }
        }

        // The mask sprite itself is hidden (it has no picture of its own); it counts as on while every parent is visible.
        static bool ParentsVisible(Godot.Node2D m)
        {
            for (Godot.Node n = m.GetParent(); n != null; n = n.GetParent())
                if (n is Godot.CanvasItem ci && !ci.Visible) return false;
            return true;
        }
    }
}
