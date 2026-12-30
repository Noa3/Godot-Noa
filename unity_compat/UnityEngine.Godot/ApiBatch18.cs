// Gaps found by the PC runs of a real project: FindObjectsByType with only the inactive flag (Unity 6.4), Sprite.bounds,
// LineRenderer.textureMode, GraphicRaycaster.Raycast and EventSystem.RaycastAll.
using System;
using System.Collections.Generic;
using UnityEngine.EventSystems;

namespace UnityEngine
{
    public enum LineTextureMode { Stretch, Tile, DistributePerSegment, RepeatPerSegment, Static }

    public partial class Object
    {
        public static T[] FindObjectsByType<T>(FindObjectsInactive inactive) where T : Object => FindObjectsOfType<T>(inactive == FindObjectsInactive.Include);
        public static Object[] FindObjectsByType(Type type, FindObjectsInactive inactive) => FindObjectsOfType(type, inactive == FindObjectsInactive.Include);
    }

    public partial class Sprite
    {
        // The extent of the sprite in units around its pivot.
        public Bounds bounds
        {
            get
            {
                var s = size;
                var pv = new Vector2(pivotFraction.X * s.x, pivotFraction.Y * s.y);
                return new Bounds(new Vector3(s.x * 0.5f - pv.x, s.y * 0.5f - pv.y, 0f), new Vector3(s.x, s.y, 0f));
            }
        }
        public Rect rect => new Rect(0f, 0f, native?.GetWidth() ?? 0, native?.GetHeight() ?? 0);
    }

    public partial class LineRenderer
    {
        public LineTextureMode textureMode { get; set; }
    }
}

namespace UnityEngine.EventSystems
{
    // Screen-space hit test over the UI controls (Unity's y points up, Godot's down).
    static class UiHits
    {
        internal static void Collect(Vector2 screen, List<RaycastResult> into)
        {
            var root = UnityRuntime.Tree?.Root;
            if (root == null) return;
            var p = new Godot.Vector2(screen.x, root.GetVisibleRect().Size.Y - screen.y);
            var found = new List<Godot.Control>();
            Walk(root, p, found);
            found.Reverse(); // Later siblings draw on top.
            int depth = 0;
            foreach (var c in found)
            {
                var go = GameObject.FromNode(c);
                if (go == null) continue;
                into.Add(new RaycastResult { gameObject = go, screenPosition = screen, depth = depth++, distance = 0f });
            }
        }

        static void Walk(Godot.Node n, Godot.Vector2 p, List<Godot.Control> found)
        {
            foreach (var child in n.GetChildren())
            {
                if (child is Godot.Control c)
                {
                    if (!c.IsVisibleInTree()) continue;
                    if (c.MouseFilter != Godot.Control.MouseFilterEnum.Ignore && c.GetGlobalRect().HasPoint(p)) found.Add(c);
                }
                else if (child is Godot.CanvasItem ci && !ci.IsVisibleInTree()) continue;
                Walk(child, p, found);
            }
        }
    }
}

namespace UnityEngine.UI
{
    public partial class GraphicRaycaster
    {
        public void Raycast(PointerEventData eventData, List<RaycastResult> resultAppendList) { if (eventData != null && resultAppendList != null) UiHits.Collect(eventData.position, resultAppendList); }
    }
}

namespace UnityEngine.EventSystems
{
    public partial class EventSystem
    {
        public void RaycastAll(PointerEventData eventData, List<RaycastResult> raycastResults) { raycastResults?.Clear(); if (eventData != null && raycastResults != null) UiHits.Collect(eventData.position, raycastResults); }
    }
}
