using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    // GODOTN_UNITY_TRACE=TypeA,TypeB prints the life of scripts of these types: Awake, OnEnable, Start, OnDisable, OnDestroy, Destroy calls
    // and the result of every FindObjectOfType / FindFirstObjectByType for them, with the frame and the node path. Off unless set.
    static class UnityTrace
    {
        static readonly HashSet<string> types = new HashSet<string>((Godot.OS.GetEnvironment("GODOTN_UNITY_TRACE") ?? "").Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries));
        internal static bool Any => types.Count > 0;
        internal static bool Traced(Type t) { if (types.Count == 0) return false; for (; t != null && t != typeof(object); t = t.BaseType) if (types.Contains(t.Name)) return true; return false; }
        internal static string PathOf(Object o)
        {
            var go = o as GameObject ?? (o as Component)?.gameObject;
            if (go == null) return o == null ? "null" : o.GetType().Name;
            try { return Godot.GodotObject.IsInstanceValid(go.Node) ? go.Node.GetPath().ToString() : go.name + " (freed)"; } catch { return go.name; }
        }
        internal static void Log(string what) => Godot.GD.Print($"[trace f={Time.frameCount}] {what}");
        // GODOTN_UNITY_TRACE=scripts: the first Awake of every script type (one line per type), to see which scripts run at all.
        static readonly HashSet<Type> seenTypes = new HashSet<Type>();
        // Called when a behaviour is registered: also scripts that have no Awake (only Update, for example) show up.
        internal static void ScriptBound(MonoBehaviour b)
        {
            if (types.Contains("scripts") && seenTypes.Add(b.GetType())) Log($"script type {b.GetType().FullName} first instance at {PathOf(b)} (enabled={b.enabled})");
        }
        internal static void Lifecycle(MonoBehaviour b, string method)
        {
            if (types.Count == 0 || !Traced(b.GetType())) return;
            Log($"{b.GetType().Name}.{method} at {PathOf(b)}");
        }
        internal static void Destroy(Object o)
        {
            if (types.Count == 0) return;
            var go = o as GameObject ?? (o as Component)?.gameObject;
            if (go == null) return;
            foreach (var c in go.GetComponents<MonoBehaviour>()) if (Traced(c.GetType())) { Log($"Destroy({(o is GameObject ? "gameObject" : o.GetType().Name)}) of {c.GetType().Name} at {PathOf(go)}"); return; }
        }
        // GODOTN_UNITY_TRACE=text: every text assignment of a Text / TextMeshPro component (path, node class, first 60 characters).
        internal static readonly bool Text = types.Contains("text");
        // GODOTN_UNITY_TRACE=scaler: the canvas scaler settings and what they made of every canvas (window size, factor, virtual size).
        internal static readonly bool Scaler = types.Contains("scaler");
        // GODOTN_UNITY_TRACE=refs: every object reference of a script field that could not be resolved, with the reason.
        internal static readonly bool Refs = types.Contains("refs");
        // GODOTN_UNITY_TRACE=camerastack: every change of a camera stack list and what the bridge made of it (engine node, entries, why one was left out).
        // GODOTN_UNITY_TRACE=animator: the runtime state of every Animator at first use and after 2 s.
        internal static readonly bool Animator = types.Contains("animator");
        internal static readonly bool CameraStack = types.Contains("camerastack");
        internal static void TextSet(Component c, string value, string target)
        {
            Log($"text set at {PathOf(c)} [{target}] = \"{(value ?? "null").Replace("\n", "\\n")[..Math.Min(60, (value ?? "null").Replace("\n", "\\n").Length)]}\"");
        }
        internal static void Find(Type type, string api, IEnumerable<Object> found, bool includeInactive)
        {
            if (types.Count == 0 || !Traced(type)) return;
            var list = found.ToList();
            Log($"{api}<{type.Name}>(includeInactive={includeInactive}) found {list.Count}" + (list.Count > 0 ? ": " + string.Join(", ", list.Take(5).Select(PathOf)) : ""));
        }
    }
}
