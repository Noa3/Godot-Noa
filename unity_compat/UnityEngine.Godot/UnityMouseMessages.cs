using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    // Unity's legacy mouse messages (OnMouseDown, OnMouseUp, OnMouseUpAsButton, OnMouseEnter, OnMouseExit, OnMouseOver,
    // OnMouseDrag) over 2D and 3D colliders, and OnBecameVisible / OnBecameInvisible. Only runs when a script has one of them.
    public static class UnityMouseMessages
    {
        // Tests drive the pointer without a window: a 2D world point and the left button.
        public static Godot.Vector2? TestWorldPoint2D;
        public static bool? TestButton;
        static bool wasDown;
        internal static bool MouseActive, VisibilityActive;
        static GameObject hover, downOn;
        static int hooked;

        internal static void Tick()
        {
            if (VisibilityActive) HookVisibility();
            if (!MouseActive || UnityRuntime.Tree == null) return;
            var hit = Pick();
            if (hit != null && !hit.IsAliveForMessages) hit = null;
            if (hover != null && !hover.IsAliveForMessages) hover = null;
            if (hit != hover)
            {
                if (hover != null) Send(hover, "OnMouseExit");
                hover = hit;
                if (hover != null) Send(hover, "OnMouseEnter");
            }
            if (hover != null) Send(hover, "OnMouseOver");
            bool pressed = TestButton ?? Input.GetMouseButton(0);
            bool pressedNow = pressed && !wasDown;
            wasDown = pressed;
            if (pressedNow && hit != null) { downOn = hit; Send(hit, "OnMouseDown"); }
            else if (downOn != null && !downOn.IsAliveForMessages) downOn = null;
            if (downOn != null)
            {
                if (pressed) { if (!pressedNow) Send(downOn, "OnMouseDrag"); }
                else
                {
                    Send(downOn, "OnMouseUp");
                    if (hit == downOn) Send(downOn, "OnMouseUpAsButton");
                    downOn = null;
                }
            }
        }

        static void Send(GameObject go, string name)
        {
            foreach (var c in go.AllComponents()) if (c is MonoBehaviour mb) mb.SendMessageInternal(name, null);
        }

        // The object under the pointer: 2D colliders first (higher z index wins), then a ray into the 3D world.
        static GameObject Pick()
        {
            var root = UnityRuntime.Tree.Root;
            var mouse = root.GetMousePosition();
            var world2D = root.World2D;
            if (world2D != null)
            {
                var q = new Godot.PhysicsPointQueryParameters2D { Position = TestWorldPoint2D ?? root.GetCanvasTransform().AffineInverse() * mouse, CollideWithAreas = true, CollideWithBodies = true };
                GameObject best = null; int bestZ = int.MinValue;
                var hits = world2D.DirectSpaceState.IntersectPoint(q, 32);
                foreach (var d in hits)
                {
                    var node = d["collider"].AsGodotObject() as Godot.Node;
                    var go = node == null ? null : GameObject.OwnerOf(node);
                    if (go == null || !go.IsAliveForMessages) continue;
                    int z = (go.node as Godot.CanvasItem)?.ZIndex ?? 0;
                    if (z >= bestZ) { best = go; bestZ = z; }
                }
                if (best != null) return best;
            }
            var cam = root.GetCamera3D();
            var world3D = root.World3D;
            if (cam != null && world3D != null)
            {
                var from = cam.ProjectRayOrigin(mouse);
                var to = from + cam.ProjectRayNormal(mouse) * Math.Max(cam.Far, 10f);
                var rq = Godot.PhysicsRayQueryParameters3D.Create(from, to);
                rq.CollideWithAreas = true;
                var r = world3D.DirectSpaceState.IntersectRay(rq);
                if (r.Count > 0) { var node = r["collider"].AsGodotObject() as Godot.Node; return node == null ? null : GameObject.OwnerOf(node); }
            }
            return null;
        }

        // A screen notifier below each object whose script wants OnBecameVisible / OnBecameInvisible.
        static void HookVisibility()
        {
            foreach (var b in UnityRuntime.AllBehaviours())
            {
                if (b.visHooked || b.NodeGone || !b.wantsVisibility) continue;
                var node = b.gameObject.node;
                if (node == null || !node.IsInsideTree()) continue;
                b.visHooked = true;
                hooked++;
                if (node is Godot.Node3D n3)
                {
                    var aabb = new Godot.Aabb(new Godot.Vector3(-0.5f, -0.5f, -0.5f), Godot.Vector3.One);
                    bool any = false;
                    foreach (var vi in Visuals(n3))
                    {
                        var box = vi.GetAabb();
                        var local = n3.GlobalTransform.AffineInverse() * vi.GlobalTransform * box;
                        aabb = any ? aabb.Merge(local) : local; any = true;
                    }
                    var nt = new Godot.VisibleOnScreenNotifier3D { Aabb = aabb, Name = "UnityVisibility" };
                    nt.ScreenEntered += () => Notify(b, "OnBecameVisible");
                    nt.ScreenExited += () => Notify(b, "OnBecameInvisible");
                    node.AddChild(nt);
                }
                else if (node is Godot.Node2D)
                {
                    var rect = new Godot.Rect2(-16, -16, 32, 32);
                    if (node is Godot.Sprite2D sp && sp.Texture != null) rect = sp.GetRect();
                    var nt = new Godot.VisibleOnScreenNotifier2D { Rect = rect, Name = "UnityVisibility" };
                    nt.ScreenEntered += () => Notify(b, "OnBecameVisible");
                    nt.ScreenExited += () => Notify(b, "OnBecameInvisible");
                    node.AddChild(nt);
                }
            }
        }

        static IEnumerable<Godot.VisualInstance3D> Visuals(Godot.Node n)
        {
            if (n is Godot.VisualInstance3D v) yield return v;
            foreach (var c in n.GetChildren()) foreach (var x in Visuals(c)) yield return x;
        }

        static void Notify(MonoBehaviour b, string name) { if (!b.NodeGone) b.SendMessageInternal(name, null); }
    }
}
