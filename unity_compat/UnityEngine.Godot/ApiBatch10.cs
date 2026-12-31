// A small Cinemachine surface (v2 namespace "Cinemachine", v3 namespace "Unity.Cinemachine"): state the scripts set and read.
// The importer already turns the highest-priority virtual camera into the scene camera pose; this keeps scripts compiling and
// moves the follow target / priority / lens values onto the same Godot camera when it exists.
// Members follow the public Cinemachine documentation; nothing is copied.
using System;
using System.Collections.Generic;
using System.Linq;

namespace Cinemachine
{
    [Serializable]
    public struct LensSettings
    {
        public float FieldOfView, OrthographicSize, NearClipPlane, FarClipPlane, Dutch;
        public bool Orthographic;
        public static LensSettings Default => new LensSettings { FieldOfView = 40f, OrthographicSize = 10f, NearClipPlane = 0.1f, FarClipPlane = 5000f };
    }

    public abstract class CinemachineVirtualCameraBase : UnityEngine.MonoBehaviour
    {
        int? priority;
        UnityEngine.Transform follow, lookAt;
        bool followSet, lookAtSet;
        // The priority the import read from the scene (meta "unity_vcam") until a script sets one.
        public int Priority
        {
            get
            {
                if (priority.HasValue) return priority.Value;
                var node = gameObject?.Node;
                if (node != null && node.HasMeta("unity_vcam") && node.GetMeta("unity_vcam").AsGodotDictionary().ContainsKey("priority")) return (int)node.GetMeta("unity_vcam").AsGodotDictionary()["priority"];
                return 10;
            }
            set => priority = value;
        }
        // The target a scene serialized (Target.TrackingTarget / m_Follow) until a script sets one.
        public UnityEngine.Transform Follow { get => followSet ? follow : SerializedFollow(); set { follow = value; followSet = true; } }
        public UnityEngine.Transform LookAt { get => lookAtSet ? lookAt : null; set { lookAt = value; lookAtSet = true; } }
        internal virtual UnityEngine.Transform SerializedFollow() => null;
        public bool IsLive => enabled && gameObject.activeInHierarchy;
        public bool PreviousStateIsValid { get; set; }
        public virtual void MoveToTopOfPrioritySubqueue() { }
        public virtual void OnTargetObjectWarped(UnityEngine.Transform target, UnityEngine.Vector3 positionDelta) { }
        public virtual void ForceCameraPosition(UnityEngine.Vector3 position, UnityEngine.Quaternion rotation) { transform.position = position; transform.rotation = rotation; }
    }

    public class CinemachineVirtualCamera : CinemachineVirtualCameraBase
    {
        public LensSettings m_Lens = LensSettings.Default;
        public UnityEngine.Transform m_Follow;
        public UnityEngine.Transform m_LookAt;
        internal override UnityEngine.Transform SerializedFollow() => m_Follow;
        public LensSettings m_LensCompat { get => m_Lens; set => m_Lens = value; }
        public T GetCinemachineComponent<T>() where T : class => null;
        public T AddCinemachineComponent<T>() where T : class, new() => new T();
    }

    public class CinemachineBrain : UnityEngine.MonoBehaviour
    {
        public CinemachineVirtualCameraBase ActiveVirtualCamera => UnityEngine.Object.FindObjectsOfType<CinemachineVirtualCamera>().Where(v => v.IsLive).OrderByDescending(v => v.Priority).FirstOrDefault();
        public bool IsBlending => false;
        public UnityEngine.Camera OutputCamera => GetComponent<UnityEngine.Camera>();
    }

    public class CinemachineImpulseSource : UnityEngine.MonoBehaviour
    {
        public void GenerateImpulse() { }
        public void GenerateImpulse(float force) { }
        public void GenerateImpulse(UnityEngine.Vector3 velocity) { }
        public void GenerateImpulseAt(UnityEngine.Vector3 position, UnityEngine.Vector3 velocity) { }
    }

    public class CinemachineConfiner2D : UnityEngine.MonoBehaviour
    {
        public UnityEngine.Collider2D BoundingShape2D;
        public UnityEngine.Collider2D m_BoundingShape2D;
        public float Damping { get; set; }
        public void InvalidateCache() { }
    }
}

namespace Unity.Cinemachine
{
    public class CinemachineCamera : global::Cinemachine.CinemachineVirtualCameraBase
    {
        public global::Cinemachine.LensSettings Lens = global::Cinemachine.LensSettings.Default;
        public CameraTarget Target;
        internal override UnityEngine.Transform SerializedFollow() => Target.TrackingTarget;
        [Serializable] public struct CameraTarget { public UnityEngine.Transform TrackingTarget, LookAtTarget; public bool CustomLookAtTarget; }
    }

    public class CinemachineBrain : global::Cinemachine.CinemachineBrain { }
    public class CinemachineImpulseSource : global::Cinemachine.CinemachineImpulseSource { }
    public class CinemachineConfiner2D : global::Cinemachine.CinemachineConfiner2D { }
}

namespace UnityEngine
{
    // Cinemachine's follow for imported 2D scenes: the virtual camera with the highest priority moves the scene camera to its
    // follow target (keeping the offset it had at the start), inside the bounds of a CinemachineConfiner2D when there is one.
    // Damping, dead zones and blends are not simulated: the camera is at the target in the same frame.
    static class CinemachineRuntime
    {
        static global::Cinemachine.CinemachineVirtualCameraBase liveCam;
        static Transform liveTarget;
        static Godot.Vector2 offset;
        static bool hasOffset;

        internal static global::Cinemachine.CinemachineVirtualCameraBase Live
        {
            get
            {
                global::Cinemachine.CinemachineVirtualCameraBase best = null;
                foreach (var b in UnityRuntime.AllBehaviours())
                    if (b is global::Cinemachine.CinemachineVirtualCameraBase v && v.IsLive && (best == null || v.Priority >= best.Priority)) best = v;
                return best;
            }
        }

        internal static void Tick()
        {
            var tree = UnityRuntime.Tree;
            if (tree == null) return;
            var live = Live;
            if (live == null) return;
            var target = live.Follow;
            if (target == null || target.gameObject == null) { liveCam = live; liveTarget = null; hasOffset = false; return; }
            var vp = tree.Root;
            const float ppu = UnityConvert.PixelsPerUnit;
            var cam3 = vp.GetCamera3D();
            var cam2 = vp.GetCamera2D();
            Godot.Vector2 camUnits; // Camera centre in Unity units.
            float halfH;
            var size = vp.GetVisibleRect().Size;
            if (cam2 != null)
            {
                camUnits = new Godot.Vector2(cam2.GlobalPosition.X / ppu, -cam2.GlobalPosition.Y / ppu);
                halfH = size.Y / (2f * Math.Max(0.0001f, cam2.Zoom.Y)) / ppu;
            }
            else if (cam3 != null && cam3.Projection == Godot.Camera3D.ProjectionType.Orthogonal)
            {
                camUnits = new Godot.Vector2(cam3.GlobalPosition.X, cam3.GlobalPosition.Y);
                halfH = cam3.Size * 0.5f;
            }
            else return; // Perspective cameras (3D scenes) are not driven here.
            var t = target.position;
            var tu = new Godot.Vector2(t.x, t.y);
            if (live != liveCam || target != liveTarget || !hasOffset) { offset = camUnits - tu; hasOffset = true; liveCam = live; liveTarget = target; }
            var want = tu + offset;
            var confiner = live.GetComponent<global::Cinemachine.CinemachineConfiner2D>();
            var shape = confiner != null ? (confiner.BoundingShape2D ?? confiner.m_BoundingShape2D) : null;
            if (shape != null)
            {
                var b = shape.bounds;
                if (b.size.x > 0f && b.size.y > 0f)
                {
                    float halfW = halfH * size.X / Math.Max(1f, size.Y);
                    float minX = b.min.x + halfW, maxX = b.max.x - halfW, minY = b.min.y + halfH, maxY = b.max.y - halfH;
                    want.X = minX > maxX ? b.center.x : Math.Clamp(want.X, minX, maxX);
                    want.Y = minY > maxY ? b.center.y : Math.Clamp(want.Y, minY, maxY);
                }
            }
            if (cam2 != null) cam2.GlobalPosition = new Godot.Vector2(want.X * ppu, -want.Y * ppu);
            else cam3.GlobalPosition = new Godot.Vector3(want.X, want.Y, cam3.GlobalPosition.Z);
            var vt = live.transform.position;
            live.transform.position = new Vector3(want.X, want.Y, vt.z);
        }
    }
}
