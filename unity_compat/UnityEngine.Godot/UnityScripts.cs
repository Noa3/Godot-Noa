using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;

namespace UnityEngine
{
    // Attaches the scripts of imported scenes: nodes carry the meta "unity_components" (script path, serialized fields,
    // enabled flag, component id). Awake -> OnEnable -> Start follows Unity: all objects of a loaded scene or prefab are
    // created and their fields injected first, then Awake runs on all, then OnEnable on all, Start before the first Update.
    public static class UnityScripts
    {
        static readonly List<Godot.Node> pending = new List<Godot.Node>();
        static bool scheduled;
        static bool hooked;
        /// Scripts that could not be attached (no matching class), for the report: file path -> reason.
        public static readonly Dictionary<string, string> Problems = new Dictionary<string, string>();

        /// Resolvers for serialized asset fields that are not prefabs (path of the imported asset, field type) -> object or
        /// null when the resolver does not know the type. Other compat parts register theirs, e.g. UnityEngine.UIElements for
        /// VisualTreeAsset, StyleSheet and PanelSettings.
        public static readonly List<Func<string, Type, object>> AssetResolvers = new List<Func<string, Type, object>>();

        public static void Hook(Godot.SceneTree tree)
        {
            if (hooked) return;
            hooked = true;
            tree.NodeAdded += OnNodeAdded;
            // Nodes that were added before the hook (the main scene).
            Collect(tree.Root);
            Schedule();
        }

        internal static void Unhook()
        {
            if (!hooked) return;
            hooked = false;
            var tree = UnityRuntime.Tree;
            if (tree != null && Godot.GodotObject.IsInstanceValid(tree)) tree.NodeAdded -= OnNodeAdded;
            pending.Clear();
        }

        static void Collect(Godot.Node n)
        {
            OnNodeAdded(n);
            foreach (var c in n.GetChildren()) Collect(c);
        }

        static void OnNodeAdded(Godot.Node n)
        {
            if (n.HasMeta("unity_sprite_mask") || n.HasMeta("unity_mask_interaction")) UnitySpriteMasks.Register(n);
            if (n.HasMeta("unity_canvas_space")) CanvasSpace.Wire(n);
            if (n.HasMeta("unity_ui") || n.HasMeta("unity_canvas_scaler") || (n is Godot.Control && n.HasMeta("unity_components"))) UnityUI.Wire(n);
            if (!n.HasMeta("unity_components") || n.HasMeta("_unity_scripts_done")) return;
            n.SetMeta("_unity_scripts_done", true);
            pending.Add(n);
            Schedule();
        }

        static void Schedule()
        {
            if (scheduled) return;
            scheduled = true;
            Godot.Callable.From(() => { scheduled = false; FlushNow(); }).CallDeferred();
        }

        struct Entry { public MonoBehaviour behaviour; public Godot.Collections.Dictionary fields; public Godot.Node node; public bool enabled; }

        public static void FlushNow()
        {
            if (pending.Count == 0) return;
            var nodes = pending.Where(n => Godot.GodotObject.IsInstanceValid(n) && n.IsInsideTree()).ToList();
            pending.Clear();
            var entries = new List<Entry>();
            // 1. Create the behaviours of every object.
            foreach (var node in nodes)
            {
                var go = GameObject.FromNode(node);
                if (go == null) continue;
                var infos = (Godot.Collections.Array)node.GetMeta("unity_components");
                foreach (var info in infos)
                {
                    var d = (Godot.Collections.Dictionary)info;
                    string script = d.ContainsKey("script") ? (string)d["script"] : "";
                    var type = FindType(script);
                    if (type == null)
                    {
                        Problems[script] = "no MonoBehaviour class with this name was compiled (missing file, compile error or unsupported API)";
                        Debug.LogWarning($"Unity script '{script}' on '{node.Name}' was not attached: {Problems[script]}.");
                        continue;
                    }
                    MonoBehaviour mb;
                    try { mb = (MonoBehaviour)Activator.CreateInstance(type, nonPublic: true); }
                    catch (Exception e) { Problems[script] = e.Message; Debug.LogError($"Script {type.Name} could not be created: {e.Message}"); continue; }
                    mb.Attach(go);
                    mb.scriptId = d.ContainsKey("id") ? (long)d["id"] : 0;
                    go.RegisterExisting(mb);
                    entries.Add(new Entry { behaviour = mb, fields = d.ContainsKey("fields") ? (Godot.Collections.Dictionary)d["fields"] : new Godot.Collections.Dictionary(), node = node, enabled = !d.ContainsKey("enabled") || (bool)d["enabled"] });
                }
            }
            foreach (var node in nodes) UnityUI.WirePointerLate(node);
            // 2. Fields (references can point at any behaviour created above).
            foreach (var e in entries)
            {
                e.behaviour.enabled = e.enabled;
                InjectFields(e.behaviour, e.fields, e.node);
            }
            // 3. Awake of all, then OnEnable of all.
            foreach (var e in entries) UnityRuntime.AddBehaviour(e.behaviour);
            foreach (var e in entries) if (e.behaviour.gameObject.activeInHierarchy) e.behaviour.RunAwake();
            foreach (var e in entries) e.behaviour.RunEnable();
            foreach (var node in nodes) UnityPhysicsEvents.Connect(node);
        }

        internal static Type FindType(string scriptPath)
        {
            if (string.IsNullOrEmpty(scriptPath) || scriptPath.StartsWith("guid:")) return null;
            var name = System.IO.Path.GetFileNameWithoutExtension(scriptPath);
            Type best = null;
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
            {
                Type[] types;
                try { types = asm.GetTypes(); } catch (ReflectionTypeLoadException e) { types = e.Types.Where(t => t != null).ToArray(); }
                foreach (var t in types)
                {
                    if (t.Name != name || !typeof(MonoBehaviour).IsAssignableFrom(t) || t.IsAbstract) continue;
                    // The same class name exists in the old and the new Cinemachine namespace (the new one derives from the old):
                    // take the most derived one, so a field of either type accepts the component.
                    if (best == null || best.IsAssignableFrom(t)) best = t;
                }
            }
            return best;
        }

        internal static void InjectFields(object target, Godot.Collections.Dictionary fields, Godot.Node owner)
        {
            for (var type = target.GetType(); type != null && type != typeof(MonoBehaviour) && type != typeof(ScriptableObject) && type != typeof(object); type = type.BaseType)
                foreach (var f in type.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                {
                    bool serialized = (f.IsPublic && !f.IsDefined(typeof(NonSerializedAttribute), false)) || f.IsDefined(typeof(SerializeField), false);
                    if (!serialized || f.IsInitOnly || f.IsStatic || !fields.ContainsKey(f.Name)) continue;
                    try { f.SetValue(target, SerializedValue.Convert(fields[f.Name].Obj, f.FieldType, owner)); }
                    catch (Exception e) { Debug.LogWarning($"Field {target.GetType().Name}.{f.Name}: {e.Message}"); }
                }
            if (target is ISerializationCallbackReceiver receiver)
            {
                try { receiver.OnAfterDeserialize(); }
                catch (Exception e) { Debug.LogWarning($"{target.GetType().Name}.OnAfterDeserialize: {e.Message}"); }
            }
        }

        // {__ref: scene|asset|none, path, type, id} -> object of the field's type.
        internal static object ResolveReference(Godot.Collections.Dictionary d, Type fieldType, Godot.Node owner)
        {
            var kind = (string)d["__ref"];
            if (kind == "none") return null;
            if (kind == "asset")
            {
                var path = (string)d["path"];
                if (fieldType == typeof(GameObject) || path.EndsWith(".prefab")) return GameObject.Prefab(path);
                foreach (var resolver in AssetResolvers)
                {
                    var resolved = resolver(path, fieldType);
                    if (resolved != null) return resolved;
                }
                return UnityAssets.Load(path, fieldType, d);
            }
            if (owner == null) { if (UnityTrace.Refs) UnityTrace.Log($"reference to {d["path"]} as {fieldType.Name} not resolved: no owner node"); return null; }
            var target = owner.GetNodeOrNull((string)d["path"]);
            var go = GameObject.FromNode(target);
            if (go == null) { if (UnityTrace.Refs) UnityTrace.Log($"reference from {owner.GetPath()} to {d["path"]} as {fieldType.Name} not resolved: " + (target == null ? "node not found" : "node is no game object")); return null; }
            if (fieldType == typeof(GameObject) || fieldType == typeof(Object)) return go;
            long id = d.ContainsKey("id") ? (long)d["id"] : 0;
            if (id != 0)
                foreach (var c in go.AllComponents())
                    if (c is MonoBehaviour mb && mb.scriptId == id && fieldType.IsInstanceOfType(c)) return c;
            var found = go.GetComponentOfType(fieldType);
            if (found == null && UnityTrace.Refs) UnityTrace.Log($"reference from {owner.GetPath()} to {target.GetPath()} as {fieldType.Name} not resolved: no such component there (node class {target.GetClass()})");
            return found;
        }
    }
}
