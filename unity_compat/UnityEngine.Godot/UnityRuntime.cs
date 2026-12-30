using System;
using System.Collections.Generic;

namespace UnityEngine
{
    // Single driver that gives Unity's frame order: Awake -> Start -> Update -> coroutines -> LateUpdate -> end of frame.
    public static partial class UnityRuntime
    {
        internal static Godot.SceneTree Tree;
        static Driver early, late;
        static readonly List<MonoBehaviour> behaviours = new List<MonoBehaviour>();
        static readonly List<(float time, Action action)> delayed = new List<(float, Action)>();
        static readonly List<Godot.Node> pendingAdds = new List<Godot.Node>();

        public static void EnsureStarted(Godot.SceneTree tree)
        {
            if (early != null && Godot.GodotObject.IsInstanceValid(early)) return;
            Tree = tree;
            early = new Driver { Name = "UnityRuntime", ProcessPriority = -10000, Late = false };
            late = new Driver { Name = "UnityRuntimeLate", ProcessPriority = 10000, Late = true };
            // Deferred: the first script usually starts while the root is still setting up its children (main scene load).
            tree.Root.CallDeferred(Godot.Node.MethodName.AddChild, early);
            tree.Root.CallDeferred(Godot.Node.MethodName.AddChild, late);
        }

        // Adds a behaviour without running Awake (the scene loader runs Awake/OnEnable in Unity's order).
        internal static IEnumerable<MonoBehaviour> AllBehaviours() => behaviours.ToArray();
        internal static void AddBehaviour(MonoBehaviour mb) { mb.Bind(); UnityTrace.ScriptBound(mb); behaviours.Add(mb); }

        internal static void RegisterBehaviour(MonoBehaviour mb)
        {
            mb.Bind();
            UnityTrace.ScriptBound(mb);
            behaviours.Add(mb);
            mb.RunAwake();
        }
        // Set once the game is shutting down: the tree is being freed, so no user code runs from node exits any more.
        internal static bool Quitting;
        static bool quitRan;
        // OnApplicationFocus(hasFocus) and OnApplicationPause(!hasFocus) for every behaviour.
        internal static void NotifyFocus(bool hasFocus)
        {
            foreach (var b in behaviours.ToArray()) if (!b.NodeGone) { b.SendMessageInternal("OnApplicationFocus", hasFocus); b.SendMessageInternal("OnApplicationPause", !hasFocus); }
        }
        internal static void UnregisterBehaviour(MonoBehaviour mb)
        {
            behaviours.Remove(mb);
            if (Quitting) return; // the quit sequence already ran OnDisable / OnDestroy with every object alive
            mb.RunDestroy();
        }

        // Unity's quit order, run once while all objects are still alive: OnApplicationQuit on every behaviour,
        // Application.quitting, then OnDisable and OnDestroy. After that nothing calls into scripts.
        internal static void RunQuit()
        {
            if (quitRan) return;
            quitRan = true;
            Quitting = true;
            try
            {
                var all = behaviours.ToArray();
                foreach (var b in all) if (!b.NodeGone) b.SendMessageInternal("OnApplicationQuit", null);
                Application.RaiseQuitting();
                foreach (var b in all) b.RunDestroy();
            }
            catch (Exception e) { Debug.LogError("Quit sequence: " + e); }
            PlayerPrefs.FlushIfDirty();
            behaviours.Clear();
            delayed.Clear();
            pendingAdds.Clear();
            AdditiveRoots.Clear();
        }
        // Behaviours of objects that were freed without a TreeExited call (the scene was replaced) are dropped here.
        static void PurgeGone()
        {
            for (int i = behaviours.Count - 1; i >= 0; i--)
                if (behaviours[i].NodeGone) { var b = behaviours[i]; behaviours.RemoveAt(i); b.RunDestroy(); }
        }
        // Scenes loaded additively: their roots hang below the tree root, next to the main scene.
        internal static readonly List<Godot.Node> AdditiveRoots = new List<Godot.Node>();

        // Every root that holds objects of the running game: the main scene, additive scenes and the objects that
        // survive scene loads (DontDestroyOnLoad puts them below the tree root).
        internal static IEnumerable<Godot.Node> SearchRoots()
        {
            if (Tree == null) yield break;
            var main = Tree.CurrentScene;
            if (main != null) yield return main;
            AdditiveRoots.RemoveAll(r => !Godot.GodotObject.IsInstanceValid(r));
            foreach (var r in AdditiveRoots.ToArray()) if (r != main) yield return r;
            foreach (var c in Tree.Root.GetChildren())
            {
                if (c == main || AdditiveRoots.Contains(c)) continue;
                if (GameObject.IsGameObjectNode(c)) { yield return c; continue; }
                // A scene root that stays below the tree root after a scene change (it holds objects that survive the load) and
                // any other plain node with objects below it: Unity still finds those objects.
                bool holds = !string.IsNullOrEmpty(c.SceneFilePath);
                if (!holds) foreach (var ch in c.GetChildren()) if (GameObject.IsGameObjectNode(ch)) { holds = true; break; }
                if (holds && !(c is UnityBehaviourHost)) yield return c;
            }
        }

        // The objects below "sceneRoot" that called DontDestroyOnLoad move below the tree root, so they outlive the scene that is
        // about to be freed. Names that are taken at the root get a number, like Unity's duplicate names.
        internal static void RescuePersistent(Godot.Node sceneRoot)
        {
            if (Tree == null || sceneRoot == null || !Godot.GodotObject.IsInstanceValid(sceneRoot)) return;
            var found = new List<Godot.Node>();
            var stack = new Stack<Godot.Node>();
            foreach (var c in sceneRoot.GetChildren()) stack.Push(c);
            while (stack.Count > 0)
            {
                var n = stack.Pop();
                if (n.HasMeta("unity_persistent")) { found.Add(n); continue; }
                foreach (var c in n.GetChildren()) stack.Push(c);
            }
            found.Reverse();
            foreach (var n in found) RescueOne(n);
        }

        internal static void RescueOne(Godot.Node n)
        {
            GameObject.moving++;
            try { n.GetParent()?.RemoveChild(n); Tree.Root.AddChild(n, true); }
            finally { GameObject.moving--; }
        }

        internal static void AddToScene(Godot.Node n) { if (Tree?.CurrentScene != null) Tree.CurrentScene.AddChild(n); else pendingAdds.Add(n); }
        internal static void After(float seconds, Action a)
        {
            if (seconds <= 0f) a(); else delayed.Add((Time.time + seconds, a));
        }

        sealed partial class Driver : Godot.Node
        {
            public bool Late;
            public override void _Process(double delta)
            {
                if (!Late)
                {
                    PurgeGone();
                    SyncTime(delta);
                    Input.InternalTick((float)delta);
                    UnityMouseMessages.Tick();
                    UnitySpriteMasks.Tick();
                    UnityEngine.InputSystem.InputSystemRuntime.Tick();
                    // A pending object can be freed before the scene exists (scene changes while loading in a row).
                    pendingAdds.RemoveAll(p => !Godot.GodotObject.IsInstanceValid(p));
                    foreach (var p in pendingAdds) if (Tree.CurrentScene != null) Tree.CurrentScene.AddChild(p);
                    pendingAdds.RemoveAll(p => p.GetParent() != null);
                    for (int i = delayed.Count - 1; i >= 0; i--)
                        if (delayed[i].time <= Time.time) { var a = delayed[i].action; delayed.RemoveAt(i); a(); }
                    foreach (var b in behaviours.ToArray()) b.RunFrame(false);
                    foreach (var b in behaviours.ToArray()) b.TickCoroutines(false, false);
                }
                else
                {
                    foreach (var b in behaviours.ToArray()) b.RunFrame(true);
                    foreach (var b in behaviours.ToArray()) b.TickCoroutines(true, false);
                    UnityProbe.Tick();
                    CinemachineRuntime.Tick();
                    OrthoCameraBridge.Tick();
                    CameraStackBridge.Tick();
                    UnityLayoutEngine.Tick();
                    UnityEngine.UI.UnityScroll.Tick();
                }
            }
            // Time.timeScale and Time.fixedDeltaTime reach the engine: Godot's time scale slows or stops process, physics and
            // animations alike, so the frame time given to scripts is the real one (delta / scale; when the scale is 0 the
            // engine delta is 0 and the real time comes from the clock).
            double lastTicks;
            float seenFixed = -1f;
            void SyncTime(double delta)
            {
                if (seenFixed < 0f) { Time.fixedDeltaTime = 1f / Math.Max(1, Godot.Engine.PhysicsTicksPerSecond); seenFixed = Time.fixedDeltaTime; }
                else if (Time.fixedDeltaTime != seenFixed && Time.fixedDeltaTime > 0.0005f)
                {
                    Godot.Engine.PhysicsTicksPerSecond = Math.Max(1, (int)Math.Round(1.0 / Time.fixedDeltaTime));
                    seenFixed = Time.fixedDeltaTime;
                }
                double now = Godot.Time.GetTicksUsec() / 1e6;
                double scaleNow = Godot.Engine.TimeScale;
                float raw = scaleNow > 0.0001 ? (float)(delta / scaleNow) : (float)Math.Min(now - lastTicks, 1.0);
                lastTicks = now;
                float want = Math.Max(0f, Time.timeScale);
                if (Math.Abs(Godot.Engine.TimeScale - want) > 1e-6) Godot.Engine.TimeScale = want;
                Time.InternalBeginFrame(raw);
            }
            public override void _ExitTree()
            {
                // The tree is closing (Application.Quit or the last window): run the quit order while the objects still exist.
                if (!Late) { RunQuit(); UnityScripts.Unhook(); }
            }
            public override void _Notification(int what)
            {
                if (what == (int)Godot.Node.NotificationWMCloseRequest) { PlayerPrefs.FlushIfDirty(); if (!Late) RunQuit(); }
                if (what == (int)Godot.Node.NotificationApplicationFocusIn) Application.RaiseFocus(true);
                else if (what == (int)Godot.Node.NotificationApplicationFocusOut) Application.RaiseFocus(false);
            }
            public override void _PhysicsProcess(double delta)
            {
                if (Late) return;
                PurgeGone();
                foreach (var b in behaviours.ToArray()) b.RunFixed();
                UnityPhysicsEvents.Tick();
                foreach (var b in behaviours.ToArray()) b.TickCoroutines(false, true);
            }
        }
    }
}
