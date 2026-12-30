using System;
using System.Collections;
using System.Linq;
using System.Reflection;

namespace UnityEngine
{
    // Godot node that carries one Unity script. The importer attaches this script to a child of the GameObject node and
    // stores the script's file and serialized fields in the node metadata "unity_components" (entry index in "unity_index").
    [Godot.GlobalClass]
    public partial class UnityBehaviourHost : Godot.Node
    {
        [Godot.Export] public string ScriptName { get; set; } = "";
        [Godot.Export] public Godot.Collections.Dictionary Fields { get; set; } = new Godot.Collections.Dictionary();

        MonoBehaviour instance;

        public override void _EnterTree()
        {
            UnityRuntime.EnsureStarted(GetTree());
            var go = GameObject.FromNode(GetParent());
            if (go == null) { Debug.LogError("UnityBehaviourHost must be a child of a Node3D or an imported Node2D."); return; }
            var type = FindType(ScriptName);
            if (type == null)
            {
                if (!notCompiledSaid)
                {
                    notCompiledSaid = true;
                    Godot.GD.PushError("Unity scripts are not available: the project's C# assembly was not built or not loaded, so no script runs. Import with GODOTN_UNITY_BUILD=1 (or the setting unity_import/script_build_allowed), then build the project.");
                }
                Debug.LogWarning($"Unity script '{ScriptName}' was not found in any loaded assembly.");
                return;
            }
            instance = (MonoBehaviour)Activator.CreateInstance(type, nonPublic: true);
            instance.Attach(go);
            go.RegisterExisting(instance);
            Inject(instance, Fields);
            UnityRuntime.RegisterBehaviour(instance);
        }

        static bool notCompiledSaid;
        public override void _ExitTree()
        {
            if (instance != null) UnityRuntime.UnregisterBehaviour(instance);
            instance = null;
        }

        static Type FindType(string name)
        {
            if (string.IsNullOrEmpty(name)) return null;
            name = System.IO.Path.GetFileNameWithoutExtension(name);
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
            {
                Type[] types;
                try { types = asm.GetTypes(); } catch (ReflectionTypeLoadException e) { types = e.Types.Where(t => t != null).ToArray(); }
                foreach (var t in types)
                    if (t.Name == name && typeof(MonoBehaviour).IsAssignableFrom(t) && !t.IsAbstract) return t;
            }
            return null;
        }

        static void Inject(object target, Godot.Collections.Dictionary fields)
        {
            foreach (var f in target.GetType().GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic))
            {
                bool serialized = f.IsPublic || f.IsDefined(typeof(SerializeField), false);
                if (!serialized || f.IsInitOnly || f.IsDefined(typeof(HideInInspector), false) && !fields.ContainsKey(f.Name)) continue;
                if (!fields.ContainsKey(f.Name)) continue;
                try { f.SetValue(target, SerializedValue.Convert(fields[f.Name].Obj, f.FieldType, null)); }
                catch (Exception e) { Debug.LogWarning($"Field {target.GetType().Name}.{f.Name}: {e.Message}"); }
            }
        }
    }

    static class SerializedValue
    {
        public static object Convert(object v, Type t, Godot.Node owner = null)
        {
            if (v == null)
            {
                // Unity never gives an array, a list or a serializable class as null: an empty field is an empty list.
                if (t.IsValueType) return Activator.CreateInstance(t);
                if (t.IsArray) return Array.CreateInstance(t.GetElementType(), 0);
                if (t.IsGenericType && t.GetGenericTypeDefinition() == typeof(System.Collections.Generic.List<>)) return Activator.CreateInstance(t);
                if (t.IsClass && t != typeof(string) && !typeof(Object).IsAssignableFrom(t) && !typeof(Delegate).IsAssignableFrom(t) && !t.IsAbstract && t.GetConstructor(Type.EmptyTypes) != null
                    && t.IsDefined(typeof(SerializableAttribute), false)) return Activator.CreateInstance(t);
                return null;
            }
            if (t == typeof(int)) return (int)System.Convert.ToDouble(v);
            if (t == typeof(long)) return (long)System.Convert.ToDouble(v);
            // The other integer types of C# fields (Mirror's KcpTransport has uint window sizes, 0 before this was added).
            if (t == typeof(uint)) return (uint)System.Convert.ToDouble(v);
            if (t == typeof(ulong)) return (ulong)System.Convert.ToDouble(v);
            if (t == typeof(short)) return (short)System.Convert.ToDouble(v);
            if (t == typeof(ushort)) return (ushort)System.Convert.ToDouble(v);
            if (t == typeof(byte)) return (byte)System.Convert.ToDouble(v);
            if (t == typeof(sbyte)) return (sbyte)System.Convert.ToDouble(v);
            if (t == typeof(decimal)) return (decimal)System.Convert.ToDouble(v);
            if (t == typeof(char)) return (char)(int)System.Convert.ToDouble(v);
            if (t == typeof(float)) return System.Convert.ToSingle(v);
            if (t == typeof(double)) return System.Convert.ToDouble(v);
            if (t == typeof(bool)) return System.Convert.ToDouble(v) != 0.0;
            if (t == typeof(string)) return v.ToString();
            if (t.IsEnum) return Enum.ToObject(t, (int)System.Convert.ToDouble(v));
            if (v is Godot.Collections.Dictionary d)
            {
                float F(string k, float def = 0f) => d.ContainsKey(k) ? System.Convert.ToSingle(d[k].Obj) : def;
                if (t == typeof(Vector3)) return new Vector3(F("x"), F("y"), F("z"));
                if (t == typeof(Vector2)) return new Vector2(F("x"), F("y"));
                if (t == typeof(Vector4)) return new Vector4(F("x"), F("y"), F("z"), F("w"));
                if (t == typeof(Vector2Int)) return new Vector2Int((int)F("x"), (int)F("y"));
                if (t == typeof(Vector3Int)) return new Vector3Int((int)F("x"), (int)F("y"), (int)F("z"));
                if (t == typeof(Quaternion)) return new Quaternion(F("x"), F("y"), F("z"), F("w", 1f));
                if (t == typeof(Color)) return new Color(F("r", 1f), F("g", 1f), F("b", 1f), F("a", 1f));
                if (d.ContainsKey("__ref"))
                {
                    var r = UnityScripts.ResolveReference(d, t, owner);
                    if (r != null && !t.IsInstanceOfType(r))
                    {
                        // A loader that answered with another type than the field's: a mixer for a mixer group field, else nothing.
                        if (t == typeof(UnityEngine.Audio.AudioMixerGroup) && r is UnityEngine.Audio.AudioMixer mx) return new UnityEngine.Audio.AudioMixerGroup { name = mx.name };
                        if (UnityTrace.Refs) UnityTrace.Log($"reference {d["path"]} resolved to {r.GetType().Name}, the field wants {t.Name}: left empty");
                        return null;
                    }
                    return r;
                }
                if (t == typeof(LayerMask)) return new LayerMask { value = d.ContainsKey("m_Bits") ? unchecked((int)System.Convert.ToUInt32(System.Convert.ToDouble(d["m_Bits"].Obj))) : 0 };
                // A [Serializable] class or struct of the user's: fill its fields the same way.
                if ((t.IsClass || (t.IsValueType && !t.IsPrimitive)) && t != typeof(string) && !typeof(Object).IsAssignableFrom(t) && t.GetConstructor(Type.EmptyTypes) != null || t.IsValueType && !t.IsPrimitive)
                {
                    var inst = Activator.CreateInstance(t);
                    foreach (var f in t.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic))
                    {
                        if (f.IsInitOnly || !(f.IsPublic || f.IsDefined(typeof(SerializeField), false)) || !d.ContainsKey(f.Name)) continue;
                        try { f.SetValue(inst, Convert(d[f.Name].Obj, f.FieldType, owner)); } catch (Exception e) { if (UnityTrace.Refs) UnityTrace.Log($"nested field {t.Name}.{f.Name} not set: {e.Message}"); }
                    }
                    return inst;
                }
                return null;
            }
            if (v is Godot.Collections.Array arr && t.IsArray)
            {
                var et = t.GetElementType();
                var result = Array.CreateInstance(et, arr.Count);
                for (int i = 0; i < arr.Count; i++) result.SetValue(Convert(arr[i].Obj, et, owner), i);
                return result;
            }
            if (v is Godot.Collections.Array arr2 && t.IsGenericType && t.GetGenericTypeDefinition() == typeof(System.Collections.Generic.List<>))
            {
                var et = t.GetGenericArguments()[0];
                var list = (IList)Activator.CreateInstance(t);
                for (int i = 0; i < arr2.Count; i++) list.Add(Convert(arr2[i].Obj, et, owner));
                return list;
            }
            if (t.IsArray || (t.IsGenericType && t.GetGenericTypeDefinition() == typeof(System.Collections.Generic.List<>))) return Convert(null, t, owner); // Not a list in the data: an empty one.
            return null;
        }
    }
}
