using System.Linq;
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;

namespace UnityEngine
{
    public abstract class Behaviour : Component
    {
        public bool enabled { get; set; } = true;
        public bool isActiveAndEnabled => enabled && gameObject.activeInHierarchy;
    }

    public class YieldInstruction { }
    public sealed class WaitForSeconds : YieldInstruction { internal float remaining; public WaitForSeconds(float s) { remaining = s; } }
    public sealed class WaitForSecondsRealtime : YieldInstruction { internal float remaining; public WaitForSecondsRealtime(float s) { remaining = s; } }
    public sealed class WaitForEndOfFrame : YieldInstruction { }
    public sealed class WaitForFixedUpdate : YieldInstruction { }
    public sealed class WaitUntil : YieldInstruction { internal Func<bool> pred; public WaitUntil(Func<bool> p) { pred = p; } }
    public sealed class WaitWhile : YieldInstruction { internal Func<bool> pred; public WaitWhile(Func<bool> p) { pred = p; } }

    public class Coroutine : YieldInstruction
    {
        internal readonly Stack<IEnumerator> stack = new Stack<IEnumerator>();
        internal object waiting;
        internal bool finished;
    }

    public partial class MonoBehaviour : Behaviour
    {
        // Lifecycle methods are private in most Unity scripts, so they are found by name via reflection.
        internal bool awoken, started, destroyed;
        readonly List<Coroutine> coroutines = new List<Coroutine>();
        MethodInfo mAwake, mOnEnable, mStart, mUpdate, mFixedUpdate, mLateUpdate, mOnDisable, mOnDestroy;
        bool wasEnabled;
        internal long scriptId; // File id of the component in the Unity file (field references can point at it).
        readonly Dictionary<string, MethodInfo> messages = new Dictionary<string, MethodInfo>();

        static MethodInfo Find(Type t, string name)
        {
            for (var type = t; type != null && type != typeof(MonoBehaviour); type = type.BaseType)
            {
                var m = type.GetMethod(name, BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly, null, Type.EmptyTypes, null);
                if (m != null) return m;
            }
            return null;
        }

        internal void Bind()
        {
            var t = GetType();
            mAwake = Find(t, "Awake"); mOnEnable = Find(t, "OnEnable"); mStart = Find(t, "Start");
            mUpdate = Find(t, "Update"); mFixedUpdate = Find(t, "FixedUpdate"); mLateUpdate = Find(t, "LateUpdate");
            mOnDisable = Find(t, "OnDisable"); mOnDestroy = Find(t, "OnDestroy");
        }

        void Call(MethodInfo m)
        {
            if (m == null) return;
            UnityTrace.Lifecycle(this, m.Name);
            try
            {
                var result = m.Invoke(this, null);
                // Unity runs a Start that returns IEnumerator as a coroutine.
                if (result is IEnumerator routine && m == mStart) StartCoroutine(routine);
            }
            catch (TargetInvocationException e) { Debug.LogError($"{GetType().Name}.{m.Name}: {e.InnerException}"); }
        }

        // The node was freed (scene change) before its TreeExited reached us: the object is gone, nothing may touch it.
        internal bool NodeGone => gameObject == null || gameObject.node == null || !Godot.GodotObject.IsInstanceValid(gameObject.node);
        bool Active => !NodeGone && enabled && gameObject.activeInHierarchy;

        internal void RunAwake() { if (awoken) return; awoken = true; Call(mAwake); }
        // Scene load: Awake of all objects, then OnEnable of all, then Start before the first Update (see UnityScripts.Flush).
        internal void RunEnable() { bool active = Active; if (active && !wasEnabled) { wasEnabled = true; Call(mOnEnable); } }

        // Physics and other messages: Unity calls a method of this name with zero or one argument if the script has it.
        internal void SendMessageInternal(string name, object arg)
        {
            if (!messages.TryGetValue(name, out var m))
            {
                m = null;
                for (var type = GetType(); type != null && type != typeof(MonoBehaviour) && m == null; type = type.BaseType)
                    foreach (var c in type.GetMethods(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                        if (c.Name == name && c.GetParameters().Length <= 1) { m = c; break; }
                messages[name] = m;
            }
            if (m == null || !Active || destroyed) return;
            try { m.Invoke(this, m.GetParameters().Length == 1 ? new[] { arg } : null); }
            catch (TargetInvocationException e) { Debug.LogError($"{GetType().Name}.{name}: {e.InnerException}"); }
        }
        internal void RunFrame(bool late)
        {
            bool active = Active;
            if (active) RunAwake();
            if (active != wasEnabled) { wasEnabled = active; Call(active ? mOnEnable : mOnDisable); }
            if (!active) return;
            if (!started) { started = true; Call(mStart); }
            if (late) Call(mLateUpdate); else Call(mUpdate);
        }
        internal void RunFixed() { if (Active && started) Call(mFixedUpdate); }
        internal void RunDestroy() { if (destroyed) return; destroyed = true; if (NodeGone) { coroutines.Clear(); return; } if (wasEnabled) Call(mOnDisable); Call(mOnDestroy); coroutines.Clear(); }

        public Coroutine StartCoroutine(IEnumerator routine)
        {
            var c = new Coroutine();
            c.stack.Push(routine);
            coroutines.Add(c);
            Step(c); // Unity runs the first segment immediately.
            return c;
        }
        public void StopCoroutine(Coroutine c) { if (c != null) { c.finished = true; coroutines.Remove(c); } }
        public void StopAllCoroutines() => coroutines.Clear();

        internal void TickCoroutines(bool endOfFrame, bool fixedStep)
        {
            if (NodeGone) { coroutines.Clear(); return; } // Unity stops the coroutines of a destroyed object.
            for (int i = coroutines.Count - 1; i >= 0; i--)
            {
                if (i >= coroutines.Count) continue;
                var c = coroutines[i];
                bool ready;
                switch (c.waiting)
                {
                    case null: ready = !endOfFrame && !fixedStep; break;
                    case WaitForSeconds w: w.remaining -= Time.deltaTime; ready = !endOfFrame && !fixedStep && w.remaining <= 0f; break;
                    case WaitForSecondsRealtime w: w.remaining -= Time.unscaledDeltaTime; ready = !endOfFrame && !fixedStep && w.remaining <= 0f; break;
                    case WaitForEndOfFrame _: ready = endOfFrame; break;
                    case WaitForFixedUpdate _: ready = fixedStep; break;
                    case WaitUntil w: ready = !endOfFrame && !fixedStep && w.pred(); break;
                    case WaitWhile w: ready = !endOfFrame && !fixedStep && !w.pred(); break;
                    case Coroutine inner: ready = inner.finished; break;
                    case AsyncOperation op: ready = !endOfFrame && !fixedStep && op.isDone; break;
                    default: ready = !endOfFrame && !fixedStep; break;
                }
                if (ready) Step(c);
                if (c.finished) coroutines.Remove(c);
            }
        }

        void Step(Coroutine c)
        {
            while (c.stack.Count > 0)
            {
                var top = c.stack.Peek();
                bool more;
                try { more = top.MoveNext(); }
                catch (Exception e) { Debug.LogError($"Coroutine in {GetType().Name}: {e}"); c.finished = true; return; }
                if (!more) { c.stack.Pop(); continue; }
                var cur = top.Current;
                if (cur is IEnumerator nested) { c.stack.Push(nested); continue; }
                c.waiting = cur;
                return;
            }
            c.finished = true;
        }

        public void Invoke(string method, float time) => StartCoroutine(InvokeRoutine(method, time, 0f, false));
        public void InvokeRepeating(string method, float time, float repeatRate) => StartCoroutine(InvokeRoutine(method, time, repeatRate, true));
        // Invoke and InvokeRepeating run as coroutines; cancelling bumps a generation that the routine checks.
        readonly Dictionary<string, int> invokeGeneration = new Dictionary<string, int>();
        readonly Dictionary<string, int> invokePending = new Dictionary<string, int>();
        public void CancelInvoke() { foreach (var k in invokePending.Keys.ToArray()) { invokeGeneration[k] = (invokeGeneration.TryGetValue(k, out var g) ? g : 0) + 1; invokePending[k] = 0; } }
        public void CancelInvoke(string method) { invokeGeneration[method] = (invokeGeneration.TryGetValue(method, out var g) ? g : 0) + 1; invokePending[method] = 0; }
        public bool IsInvoking() => invokePending.Values.Any(n => n > 0);
        public bool IsInvoking(string method) => invokePending.TryGetValue(method, out var n) && n > 0;
        IEnumerator InvokeRoutine(string method, float time, float rate, bool repeat)
        {
            int generation = invokeGeneration.TryGetValue(method, out var g0) ? g0 : 0;
            invokePending[method] = (invokePending.TryGetValue(method, out var n0) ? n0 : 0) + 1;
            bool Cancelled() => (invokeGeneration.TryGetValue(method, out var g) ? g : 0) != generation;
            yield return new WaitForSeconds(time);
            if (Cancelled()) yield break;
            var m = GetType().GetMethod(method, BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);
            do { m?.Invoke(this, null); if (repeat) { yield return new WaitForSeconds(rate); if (Cancelled()) yield break; } } while (repeat);
            if (invokePending.TryGetValue(method, out var n1) && n1 > 0) invokePending[method] = n1 - 1;
        }
        public static void print(object message) => Debug.Log(message);
    }
}
