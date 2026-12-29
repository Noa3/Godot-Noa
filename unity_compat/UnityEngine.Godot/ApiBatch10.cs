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
        public int Priority { get; set; } = 10;
        public UnityEngine.Transform Follow { get; set; }
        public UnityEngine.Transform LookAt { get; set; }
        public bool IsLive => enabled && gameObject.activeInHierarchy;
        public bool PreviousStateIsValid { get; set; }
        public virtual void MoveToTopOfPrioritySubqueue() { }
        public virtual void OnTargetObjectWarped(UnityEngine.Transform target, UnityEngine.Vector3 positionDelta) { }
        public virtual void ForceCameraPosition(UnityEngine.Vector3 position, UnityEngine.Quaternion rotation) { transform.position = position; transform.rotation = rotation; }
    }

    public class CinemachineVirtualCamera : CinemachineVirtualCameraBase
    {
        public LensSettings m_Lens = LensSettings.Default;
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
        public UnityEngine.Collider2D BoundingShape2D { get; set; }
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
        [Serializable] public struct CameraTarget { public UnityEngine.Transform TrackingTarget, LookAtTarget; public bool CustomLookAtTarget; }
    }

    public class CinemachineBrain : global::Cinemachine.CinemachineBrain { }
    public class CinemachineImpulseSource : global::Cinemachine.CinemachineImpulseSource { }
    public class CinemachineConfiner2D : global::Cinemachine.CinemachineConfiner2D { }
}
