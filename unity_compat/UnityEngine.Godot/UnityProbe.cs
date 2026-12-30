using System;
using System.Collections.Generic;
using System.Text;

namespace UnityEngine
{
    // GODOTN_UNITY_PROBE=ui,tags,cameras prints what the converted scene looks like at run time (at 1, 3, 6 and 12 seconds),
    // for finding out why an object is shown or missing. Off unless the variable is set.
    static class UnityProbe
    {
        static readonly string setting = Godot.OS.GetEnvironment("GODOTN_UNITY_PROBE") ?? "";
        static readonly float[] times = { 1f, 3f, 6f, 12f };
        static int next;

        internal static void Tick()
        {
            if (setting.Length == 0 || next >= times.Length || Time.realtimeSinceStartup < times[next]) return;
            next++;
            var tree = (Godot.SceneTree)Godot.Engine.GetMainLoop();
            if (tree?.CurrentScene == null) return;
            var sb = new StringBuilder();
            sb.AppendLine($"[unity probe t={Time.realtimeSinceStartup:0.0}s]");
            if (setting.Contains("ui")) Ui(tree.CurrentScene, sb);
            if (setting.Contains("big")) BigControls(tree, sb);
            if (setting.Contains("tags")) Tags(tree.CurrentScene, sb);
            if (setting.Contains("cameras")) Cameras(tree.CurrentScene, sb);
            Godot.GD.Print(sb.ToString());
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
                sb.AppendLine($"ui {n.GetPath()}: document visible={doc.Visible} inTree={doc.IsVisibleInTree()}, root={(r == null ? "NOT BUILT" : $"visible={((Godot.Control)r).Visible} children={r.GetChildCount()}")}, root inline='{inline}', {Chain(n)}");
            }
        }

        // Visible controls that cover a large part of the screen: finds rectangles and popups that should be hidden.
        static void BigControls(Godot.SceneTree tree, StringBuilder sb)
        {
            var screen = tree.Root.GetVisibleRect().Size;
            int shown = 0;
            foreach (var n in All(tree.CurrentScene))
            {
                if (!(n is Godot.Control c) || !c.IsVisibleInTree() || n.GetClass() == "UIDocument") continue;
                if (c.Size.X < screen.X * 0.4f || c.Size.Y < screen.Y * 0.25f) continue;
                string color = c is Godot.ColorRect cr ? cr.Color.ToHtml() : c is Godot.TextureRect ? "texture" : c is Godot.Panel ? "panel" : "";
                sb.AppendLine($"big {n.GetPath()} ({n.GetClass()}) size={c.Size} modulate.a={c.Modulate.A:0.##} {color} id={(n.HasMeta("unity_ui") ? "uGUI" : "")}");
                if (++shown >= 40) { sb.AppendLine("big: more than 40, list cut"); break; }
            }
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

        static void Cameras(Godot.Node root, StringBuilder sb)
        {
            foreach (var n in All(root))
            {
                if (n is Godot.Camera3D c3) sb.AppendLine($"camera3d {n.GetPath()}: current={c3.Current} at {c3.GlobalPosition}, {Chain(n)}");
                else if (n is Godot.Camera2D c2) sb.AppendLine($"camera2d {n.GetPath()}: enabled={c2.Enabled} at {c2.GlobalPosition}, {Chain(n)}");
            }
        }
    }
}
