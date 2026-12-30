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
        internal static readonly bool AnimLive = types.Contains("animlive");
        internal static readonly bool CameraStack = types.Contains("camerastack");
        // GODOTN_UNITY_TRACE=active: every SetActive call with the object and the first script frames that called it; the last call is also kept as
        // node meta unity_last_set_active (the probe prints it for hidden nodes).
        internal static readonly bool Active = types.Contains("active");
        internal static void ActiveSet(GameObject go, bool value)
        {
            string stack = "";
            try
            {
                var frames = new System.Diagnostics.StackTrace(2, false).GetFrames();
                if (frames != null)
                    stack = string.Join(" < ", frames.Select(f => f.GetMethod()).Where(m => m != null && m.DeclaringType != null && !(m.DeclaringType.Namespace ?? "").StartsWith("System") && m.DeclaringType != typeof(UnityTrace)).Take(3).Select(m => m.DeclaringType.Name + "." + m.Name));
            }
            catch { }
            string text = $"f={Time.frameCount} {(value ? "on" : "off")} by {stack}";
            Log($"SetActive({value}) of {PathOf(go)} by {stack}");
            try { if (Godot.GodotObject.IsInstanceValid(go.Node)) go.Node.SetMeta("unity_last_set_active", text); } catch { }
        }
        // GODOTN_UNITY_TRACE=zeroscale: every script write of a localScale with a zero component (first 80): object, value and the first script frames.
        internal static readonly bool ScaleWrites = types.Contains("zeroscale");
        static int zeroScaleLogged;
        internal static void ZeroScaleSet(Transform t, Vector3 value)
        {
            if (zeroScaleLogged >= 80) return;
            zeroScaleLogged++;
            string stack = "";
            try
            {
                var frames = new System.Diagnostics.StackTrace(2, false).GetFrames();
                if (frames != null)
                    stack = string.Join(" < ", frames.Select(f => f.GetMethod()).Where(m => m != null && m.DeclaringType != null && !(m.DeclaringType.Namespace ?? "").StartsWith("System") && m.DeclaringType != typeof(UnityTrace)).Take(3).Select(m => m.DeclaringType.Name + "." + m.Name));
            }
            catch { }
            Log($"[zeroscale] f={Time.frameCount} localScale of {PathOf(t.gameObject)} set to {value} by {stack}");
        }
        // GODOTN_UNITY_TRACE=fields: per script type with animated fields (curves on script fields): how many fields the clips write, how many were found
        // in the class, writes per second, the last value of each field and which Unity messages the type defines. Printed every 5 s.
        internal static readonly bool Fields = types.Contains("fields");
        sealed class FieldStat { public bool haveWritten; public double lastWritten; public int foreignLogged; public int writes; public string last; public Type type; public string owner; public WeakReference<MonoBehaviour> script; }
        static readonly Dictionary<string, FieldStat> fieldStats = new Dictionary<string, FieldStat>();
        static ulong lastFieldFlush;
        static readonly string[] messageNames = { "Awake", "OnEnable", "Start", "Update", "FixedUpdate", "LateUpdate", "OnValidate", "OnDidApplyAnimationProperties", "OnDisable" };
        // The fields of a script as its Update sees them: numbers and strings with value, arrays with their length (and the length of the first
        // element's arrays one level down), objects with their name. For finding out why a script chooses what it chooses.
        static string Describe(object o)
        {
            var sb = new System.Text.StringBuilder();
            foreach (var f in o.GetType().GetFields(System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
            {
                object v; try { v = f.GetValue(o); } catch { continue; }
                string text;
                if (v == null) text = "null";
                else if (v is System.Collections.IList list)
                {
                    text = $"[{list.Count}]";
                    if (list.Count > 0 && list[0] != null)
                    {
                        var first = list[0]; text += $" first={first.GetType().Name}";
                        foreach (var inner in first.GetType().GetFields(System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
                            try { if (inner.GetValue(first) is System.Collections.IList l2) { text += $" {inner.Name}[{l2.Count}]"; if (l2.Count > 0 && l2[0] is System.Collections.IList l3) text += $"[{l3.Count}]"; if (l2.Count > 0 && l2[0] != null) foreach (var in2 in l2[0].GetType().GetFields(System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic)) if (in2.GetValue(l2[0]) is System.Collections.IList l4) text += $" .{in2.Name}[{l4.Count}]"; } } catch { }
                    }
                }
                else if (v is Object uo) text = uo.name;
                else text = v.ToString();
                sb.Append($"{f.Name}={text}; ");
            }
            return sb.ToString();
        }
        internal static void FieldWrite(MonoBehaviour b, string key, double value, double? current = null)
        {
            string id = b.GetType().Name + "." + key;
            if (!fieldStats.TryGetValue(id, out var st)) fieldStats[id] = st = new FieldStat { type = b.GetType(), owner = PathOf(b), script = new WeakReference<MonoBehaviour>(b) };
            // The field held something else than what the clip wrote last time: the script (or another clip) changed it in between.
            if (current.HasValue && st.haveWritten && Math.Abs(current.Value - st.lastWritten) > 0.51 && st.foreignLogged < 25)
            {
                st.foreignLogged++;
                Log($"fields {id} at {PathOf(b)}: changed from {st.lastWritten:0.###} to {current.Value:0.###} between two clip writes (not by the clip), now overwritten with {value:0.###}");
            }
            st.haveWritten = true; st.lastWritten = value;
            st.writes++; st.last = value.ToString("0.###", System.Globalization.CultureInfo.InvariantCulture);
            ulong now = Godot.Time.GetTicksMsec();
            if (lastFieldFlush == 0) lastFieldFlush = now;
            if (now - lastFieldFlush < 5000) return;
            double secs = (now - lastFieldFlush) / 1000.0;
            lastFieldFlush = now;
            foreach (var kv in fieldStats)
            {
                var t = kv.Value.type;
                var defined = new List<string>();
                foreach (var m in messageNames)
                    for (var x = t; x != null && x != typeof(MonoBehaviour); x = x.BaseType)
                        if (x.GetMethod(m, System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.DeclaredOnly, null, Type.EmptyTypes, null) != null) { defined.Add(m); break; }
                Log($"fields {kv.Key}: {kv.Value.writes / secs:0.#} writes/s, last value {kv.Value.last}, at {kv.Value.owner}, messages defined: {string.Join(",", defined)}");
                kv.Value.writes = 0;
                if (kv.Value.script.TryGetTarget(out var inst)) Log($"fields   state of {kv.Value.owner}: {Describe(inst)}");
            }
        }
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
