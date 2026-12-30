// More API pieces for scripts of other projects: Mesh and MeshFilter, Pose, the AI, Playables, Scripting and Networking
// namespaces. Where there is nothing to drive (cutscene timelines, web requests) the members exist so scripts compile and
// answer in a way that lets the game go on.
using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public struct Pose : IEquatable<Pose>
    {
        public Vector3 position;
        public Quaternion rotation;
        public Pose(Vector3 position, Quaternion rotation) { this.position = position; this.rotation = rotation; }
        public static Pose identity => new Pose(Vector3.zero, Quaternion.identity);
        public Vector3 forward => rotation * Vector3.forward;
        public Vector3 right => rotation * Vector3.right;
        public Vector3 up => rotation * Vector3.up;
        public Pose GetTransformedBy(Pose lhs) => new Pose(lhs.position + lhs.rotation * position, lhs.rotation * rotation);
        public bool Equals(Pose o) => position == o.position && rotation == o.rotation;
        public override bool Equals(object o) => o is Pose p && Equals(p);
        public override int GetHashCode() => HashCode.Combine(position, rotation);
        public override string ToString() => $"({position}, {rotation})";
    }

    public class Mesh : Object
    {
        internal Godot.Mesh native;
        public int vertexCount { get { int n = 0; if (native != null) for (int s = 0; s < native.GetSurfaceCount(); s++) { var arrays = native.SurfaceGetArrays(s); if (arrays.Count > 0 && arrays[0].VariantType != Godot.Variant.Type.Nil) n += arrays[0].AsVector3Array().Length; } return n; } }
        public int subMeshCount => native?.GetSurfaceCount() ?? 0;
        public Bounds bounds { get { if (native == null) return new Bounds(); var a = native.GetAabb(); return new Bounds(UnityConvert.ToUnity(a.GetCenter()), new Vector3(a.Size.X, a.Size.Y, a.Size.Z)); } }
        public bool isReadable => true;
        public void Clear() { native = null; }
        public void RecalculateBounds() { }
        public void RecalculateNormals() { }
        public void UploadMeshData(bool markNoLongerReadable) { }
    }

    public class MeshFilter : Component
    {
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(MeshFilter), go => Instance(go) != null ? new MeshFilter() : null);
        static Godot.MeshInstance3D Instance(GameObject go) => go.node as Godot.MeshInstance3D ?? go.node.GetChildren().OfType<Godot.MeshInstance3D>().FirstOrDefault();
        Godot.MeshInstance3D I => Instance(gameObject);
        public Mesh sharedMesh
        {
            get => I?.Mesh == null ? null : new Mesh { native = I.Mesh, name = I.Mesh.ResourceName };
            set { if (I != null) I.Mesh = value?.native; }
        }
        public Mesh mesh { get => sharedMesh; set => sharedMesh = value; }
    }
}

namespace UnityEngine.AI
{
    public struct NavMeshHit { public Vector3 position, normal; public float distance; public int mask; public bool hit; }
    public class NavMeshPath { public Vector3[] corners = new Vector3[0]; public NavMeshPathStatus status = NavMeshPathStatus.PathInvalid; public void ClearCorners() { corners = new Vector3[0]; } }
    public class NavMeshObstacle : Behaviour { public bool carving { get; set; } public Vector3 size { get; set; } = Vector3.one; public Vector3 center { get; set; } public float radius { get; set; } = 0.5f; public float height { get; set; } = 2f; }
    public static class NavMesh
    {
        public const int AllAreas = -1;
        // The imported navigation map is not queried from C#: a sample answers with the point itself.
        public static bool SamplePosition(Vector3 sourcePosition, out NavMeshHit hit, float maxDistance, int areaMask)
        {
            hit = new NavMeshHit { position = sourcePosition, normal = Vector3.up, distance = 0f, mask = areaMask, hit = true };
            return true;
        }
        public static bool CalculatePath(Vector3 sourcePosition, Vector3 targetPosition, int areaMask, NavMeshPath path)
        {
            path.corners = new[] { sourcePosition, targetPosition };
            path.status = NavMeshPathStatus.PathComplete;
            return true;
        }
        public static int GetAreaFromName(string areaName) => 0;
        public static bool Raycast(Vector3 sourcePosition, Vector3 targetPosition, out NavMeshHit hit, int areaMask) { hit = default; return false; }
    }
}

namespace UnityEngine.Playables
{
    public enum DirectorWrapMode { Hold, Loop, None }
    public enum PlayState { Paused, Playing }
    public class PlayableAsset : ScriptableObject { public virtual double duration => 0.0; }
    public struct Playable { double speed; public double GetSpeed() => speed; public void SetSpeed(double value) { speed = value; } public bool IsValid() => true; public static Playable Null => default; }
    public struct PlayableGraph { Playable root; public Playable GetRootPlayable(int index) => root; public bool IsValid() => true; }
    // There is no timeline player: Play() finishes at once, so that code that waits for "stopped" carries on.
    public class PlayableDirector : Behaviour
    {
        public PlayableAsset playableAsset { get; set; }
        public DirectorWrapMode extrapolationMode { get; set; } = DirectorWrapMode.None;
        public PlayState state { get; private set; } = PlayState.Paused;
        public double time { get; set; }
        public double initialTime { get; set; }
        public double duration => playableAsset?.duration ?? 0.0;
        public PlayableGraph playableGraph => default;
        public bool playOnAwake { get; set; } = true;
        public event Action<PlayableDirector> played, paused, stopped;
        public void Play() { played?.Invoke(this); state = PlayState.Playing; Stop(); }
        public void Play(PlayableAsset asset) { playableAsset = asset; Play(); }
        public void Pause() { state = PlayState.Paused; paused?.Invoke(this); }
        public void Resume() { }
        public void Stop() { if (state == PlayState.Playing) { state = PlayState.Paused; stopped?.Invoke(this); } }
        public void Evaluate() { }
        public void RebuildGraph() { }
    }
}

namespace UnityEngine.Scripting
{
    [AttributeUsage(AttributeTargets.All)] public sealed class PreserveAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.All)] public sealed class RequiredMemberAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.All)] public sealed class RequireDerivedAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Class | AttributeTargets.Struct)] public sealed class RequireImplementorsAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class RequiredByNativeCodeAttribute : Attribute { public RequiredByNativeCodeAttribute() { } public RequiredByNativeCodeAttribute(string name) { } }
}

namespace AOT
{
    [AttributeUsage(AttributeTargets.Method)] public sealed class MonoPInvokeCallbackAttribute : Attribute { public MonoPInvokeCallbackAttribute(Type type) { } }
}

namespace UnityEngine.Networking
{
    public class DownloadHandler : IDisposable { public string text { get; internal set; } = ""; public byte[] data { get; internal set; } = new byte[0]; public void Dispose() { } }
    public class DownloadHandlerBuffer : DownloadHandler { }
    public class UploadHandler : IDisposable { public void Dispose() { } }
    public class UploadHandlerRaw : UploadHandler { public UploadHandlerRaw(byte[] data) { } }
    public class UnityWebRequestAsyncOperation : AsyncOperation { }
    // Web requests are not sent from imported projects: every request ends with a connection error.
    public class UnityWebRequest : IDisposable
    {
        public enum Result { InProgress, Success, ConnectionError, ProtocolError, DataProcessingError }
        public string url { get; set; }
        public string method { get; set; }
        public Result result { get; private set; } = Result.InProgress;
        public bool isDone => result != Result.InProgress;
        public string error { get; private set; }
        public long responseCode { get; private set; }
        public int timeout { get; set; }
        public DownloadHandler downloadHandler { get; set; } = new DownloadHandlerBuffer();
        public UploadHandler uploadHandler { get; set; }
        public UnityWebRequest(string url, string method = "GET") { this.url = url; this.method = method; }
        public static UnityWebRequest Get(string uri) => new UnityWebRequest(uri, "GET");
        public static UnityWebRequest Post(string uri, string postData) => new UnityWebRequest(uri, "POST");
        public static UnityWebRequest Put(string uri, string bodyData) => new UnityWebRequest(uri, "PUT");
        public static UnityWebRequest Delete(string uri) => new UnityWebRequest(uri, "DELETE");
        public void SetRequestHeader(string name, string value) { }
        public string GetResponseHeader(string name) => null;
        public UnityWebRequestAsyncOperation SendWebRequest()
        {
            result = Result.ConnectionError;
            error = "Web requests are not available in a converted Unity project.";
            var op = new UnityWebRequestAsyncOperation(); op.isDone = true; return op;
        }
        public void Abort() { }
        public void Dispose() { }
    }
}
