using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;

namespace UnityEngine
{
    // The events of animation clips (the "UnityAnimationEvents" child the importer puts next to the Animator): Unity calls the named method on every
    // script of the object that holds the Animator, with the int, float or string parameter of the event (or the AnimationEvent itself).
    static class UnityAnimationEventRelay
    {
        static readonly HashSet<string> reported = new HashSet<string>();

        // Called for every script that is bound: the first one on an object connects the relay of that object.
        internal static void Connect(Godot.Node objectNode)
        {
            if (objectNode == null || objectNode.HasMeta("_unity_events_connected")) return;
            var relay = objectNode.GetNodeOrNull("UnityAnimationEvents");
            if (relay == null) return;
            objectNode.SetMeta("_unity_events_connected", true);
            relay.Connect("event_fired", Godot.Callable.From((string method, long intValue, double floatValue, string text) => Dispatch(objectNode, method, (int)intValue, (float)floatValue, text)));
        }

        static void Dispatch(Godot.Node objectNode, string method, int intValue, float floatValue, string text)
        {
            if (!Godot.GodotObject.IsInstanceValid(objectNode) || string.IsNullOrEmpty(method)) return;
            var go = GameObject.FromNode(objectNode);
            var scripts = go?.GetComponents<MonoBehaviour>() ?? new MonoBehaviour[0];
            bool called = false;
            foreach (var script in scripts)
            {
                var m = FindMethod(script.GetType(), method);
                if (m == null) continue;
                var ps = m.GetParameters();
                object[] args = new object[ps.Length];
                for (int i = 0; i < ps.Length; i++)
                {
                    var pt = ps[i].ParameterType;
                    if (pt == typeof(int)) args[i] = intValue;
                    else if (pt == typeof(float)) args[i] = floatValue;
                    else if (pt == typeof(double)) args[i] = (double)floatValue;
                    else if (pt == typeof(string)) args[i] = text ?? "";
                    else if (pt == typeof(bool)) args[i] = intValue != 0;
                    else if (pt == typeof(AnimationEvent)) args[i] = new AnimationEvent { functionName = method, intParameter = intValue, floatParameter = floatValue, stringParameter = text };
                    else if (ps[i].HasDefaultValue) args[i] = ps[i].DefaultValue;
                    else args[i] = pt.IsValueType ? Activator.CreateInstance(pt) : null;
                }
                try { m.Invoke(script, args); called = true; }
                catch (TargetInvocationException e) { Debug.LogError($"{script.GetType().Name}.{method} (animation event): {e.InnerException}"); called = true; }
                catch (Exception e) { Debug.LogError($"{script.GetType().Name}.{method} (animation event): {e.Message}"); called = true; }
            }
            // Said once per method and object, not on every frame the event fires.
            if (!called && reported.Add(method + "@" + objectNode.GetInstanceId())) Debug.LogWarning($"Animation event '{method}' on '{objectNode.Name}' has no receiver (no script of the object has a method of that name).");
        }

        static MethodInfo FindMethod(Type type, string name)
        {
            for (var t = type; t != null && t != typeof(MonoBehaviour) && t != typeof(object); t = t.BaseType)
                foreach (var m in t.GetMethods(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if (m.Name == name && m.GetParameters().Length <= 1) return m;
            return null;
        }
    }
}
