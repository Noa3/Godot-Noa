using System;
using System.Linq;
using System.Collections.Generic;

namespace UnityEngine
{
    // Unity's layers at run time: the collision matrix (imported as project settings) and what a layer change does to the
    // physics objects of a GameObject. The converter gives a body its collision layer from the object's layer and its mask from
    // the matrix; the same rules apply when a script changes the layer or the matrix later.
    static class UnityLayers
    {
        static uint[] matrix2D, matrix3D;

        static uint[] Rows(bool is2D)
        {
            ref var rows = ref (is2D ? ref matrix2D : ref matrix3D);
            if (rows != null) return rows;
            rows = new uint[32];
            for (int i = 0; i < 32; i++) rows[i] = 0xFFFFFFFFu;
            string key = is2D ? "unity_import/layer_matrix_2d" : "unity_import/layer_matrix_3d";
            if (Godot.ProjectSettings.HasSetting(key))
            {
                var data = (int[])Godot.ProjectSettings.GetSetting(key).AsInt32Array();
                for (int i = 0; i < 32 && i < data.Length; i++) rows[i] = unchecked((uint)data[i]);
            }
            return rows;
        }

        // The layers a layer collides with: both rows have to allow the pair.
        internal static uint Mask(int layer, bool is2D)
        {
            if (layer < 0 || layer > 31) return 0xFFFFFFFFu;
            var rows = Rows(is2D);
            uint mask = 0;
            for (int j = 0; j < 32; j++)
                if ((rows[layer] & (1u << j)) != 0 && (rows[j] & (1u << layer)) != 0) mask |= 1u << j;
            return mask;
        }

        internal static bool GetIgnore(int a, int b, bool is2D)
        {
            if (a < 0 || a > 31 || b < 0 || b > 31) return false;
            var rows = Rows(is2D);
            return (rows[a] & (1u << b)) == 0 || (rows[b] & (1u << a)) == 0;
        }

        internal static void Ignore(int a, int b, bool ignore, bool is2D)
        {
            if (a < 0 || a > 31 || b < 0 || b > 31) return;
            var rows = Rows(is2D);
            if (ignore) { rows[a] &= ~(1u << b); rows[b] &= ~(1u << a); }
            else { rows[a] |= 1u << b; rows[b] |= 1u << a; }
            ReapplyAll(is2D);
        }

        // The physics objects of a GameObject (its own node and the helper nodes the converter put below it): their collision
        // layer becomes the object's layer, their mask follows the matrix. A body that collides with nothing stays that way.
        internal static void Apply(Godot.Node node, int layer)
        {
            ApplyBelow(node, layer);
            ApplyOne(node, layer);
        }

        // Helper nodes of the object (not objects of their own), at any depth, deepest first so that containers see the layers
        // below them: physics layers only for direct children, render layers for all of them.
        static void ApplyBelow(Godot.Node node, int layer, bool direct = true)
        {
            foreach (var child in node.GetChildren())
            {
                if (GameObject.IsGameObjectNode(child)) continue;
                ApplyBelow(child, layer, false);
                if (direct) ApplyOne(child, layer);
                else ApplyRender(child, layer);
            }
        }

        // The render layer of an object is its layer number (a camera's culling mask picks what it draws). Godot has 20 render
        // layers; canvas items that draw nothing themselves also carry the layers of everything below and above them in the
        // tree, because Godot hides the children of a canvas item a camera does not see.
        static void ApplyRender(Godot.Node n, int layer)
        {
            uint bit = layer >= 0 && layer < 20 ? 1u << layer : 1u;
            if (n is Godot.VisualInstance3D vi) vi.Layers = bit;
            if (n is Godot.Control && !UnderCameraCanvas(n))
            {
                // User interface stays on the first render layer, as the importer leaves it (a Screen Space - Overlay canvas ignores the
                // cameras' culling masks in Unity); gameObject.layer is still the Unity value.
                ((Godot.Control)n).VisibilityLayer = 1;
                return;
            }
            if (n is Godot.CanvasItem ci)
            {
                string cls = ci.GetClass();
                bool container = cls == "Node2D" || cls == "Control";
                uint mask = bit;
                if (container) foreach (var d in Descendants(n)) if (d is Godot.CanvasItem dc && !(dc is Godot.Control && !UnderCameraCanvas(dc))) mask |= dc.VisibilityLayer;
                ci.VisibilityLayer = mask;
                for (var p = n.GetParent(); p is Godot.CanvasItem pc; p = p.GetParent())
                {
                    string pcls = pc.GetClass();
                    if (pcls == "Node2D" || (pcls == "Control" && UnderCameraCanvas(pc))) pc.VisibilityLayer |= mask;
                }
            }
        }

        // A canvas bound to a camera (Screen Space - Camera): its Controls are filtered by that camera's culling mask like any other object.
        static bool UnderCameraCanvas(Godot.Node n)
        {
            for (var p = n.GetParent(); p != null; p = p.GetParent())
                if (p is Godot.CanvasLayer cl) return cl.HasMeta("unity_canvas_camera");
            return false;
        }

        static IEnumerable<Godot.Node> Descendants(Godot.Node n)
        {
            foreach (var c in n.GetChildren())
            {
                yield return c;
                foreach (var d in Descendants(c)) yield return d;
            }
        }

        static void ApplyOne(Godot.Node n, int layer)
        {
            if (layer < 0 || layer > 31) return;
            ApplyRender(n, layer);
            if (n is Godot.CollisionObject2D c2)
            {
                if (c2.CollisionLayer != 0) c2.CollisionLayer = 1u << layer;
                if (c2.CollisionMask != 0) c2.CollisionMask = Mask(layer, true);
            }
            else if (n is Godot.CollisionObject3D c3)
            {
                if (c3.CollisionLayer != 0) c3.CollisionLayer = 1u << layer;
                if (c3.CollisionMask != 0) c3.CollisionMask = Mask(layer, false);
            }
        }

        static void ReapplyAll(bool is2D)
        {
            foreach (var root in UnityRuntime.SearchRoots())
            {
                var stack = new Stack<Godot.Node>();
                stack.Push(root);
                while (stack.Count > 0)
                {
                    var n = stack.Pop();
                    if (GameObject.IsGameObjectNode(n))
                    {
                        int layer = n.HasMeta("unity_layer") ? (int)n.GetMeta("unity_layer") : 0;
                        foreach (var target in new[] { n }.Concat(NonObjectChildren(n)))
                            if (is2D ? target is Godot.CollisionObject2D : target is Godot.CollisionObject3D) ApplyOne(target, layer);
                    }
                    foreach (var c in n.GetChildren()) stack.Push(c);
                }
            }
        }

        static IEnumerable<Godot.Node> NonObjectChildren(Godot.Node n)
        {
            foreach (var c in n.GetChildren()) if (!GameObject.IsGameObjectNode(c)) yield return c;
        }
    }
}
