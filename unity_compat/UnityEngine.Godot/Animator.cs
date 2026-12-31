using System.Collections.Generic;

namespace UnityEngine
{
    // Unity's Animator over the AnimationTree the Unity import puts next to the GameObject's node. The parameters
    // are the Unity ones (same names); Animators (unity_api module) finds them in the tree or in its AnimatorVariables.
    public partial class Animator : Component
    {
        static readonly Dictionary<int, string> names = new Dictionary<int, string>();

        Godot.AnimationTree tree;
        Godot.AnimationTree Tree
        {
            get
            {
                if (tree == null || !Godot.GodotObject.IsInstanceValid(tree))
                {
                    tree = null;
                    foreach (var ch in gameObject.node.GetChildren()) if (ch is Godot.AnimationTree t) { tree = t; break; }
                    if (tree != null && !traced && UnityTrace.Animator)
                    {
                        traced = true;
                        inactiveAtFirstUse = !gameObject.activeInHierarchy;
                        TraceRuntime("first use");
                        if (tree.IsInsideTree()) tree.GetTree().CreateTimer(2.0).Timeout += () => TraceRuntime("after 2 s");
                    }
                    if (tree != null && !live && UnityTrace.AnimLive && tree.IsInsideTree())
                    {
                        live = true;
                        var st = tree.GetTree();
                        void Tick()
                        {
                            if (!Godot.GodotObject.IsInstanceValid(tree) || !tree.IsInsideTree()) return;
                            TraceLive();
                            st.CreateTimer(1.0).Timeout += Tick;
                        }
                        st.CreateTimer(1.0).Timeout += Tick;
                    }
                }
                return tree;
            }
        }

        bool live;
        // GODOTN_UNITY_TRACE=animlive: once per second per Animator: the current state of the base layer with the clip that plays (name, time,
        // length), the values of all parameters, and every transition out of the state with its condition text.
        void TraceLive()
        {
            var t = tree;
            try
            {
                var pb = Playback();
                string cur = pb == null ? "no playback" : pb.GetCurrentNode().ToString();
                string clipInfo = "";
                if (pb != null)
                {
                    clipInfo = $" position={pb.GetCurrentPlayPosition():0.###} length={pb.GetCurrentLength():0.###} playing={pb.IsPlaying()}";
                    var travel = pb.GetTravelPath();
                    if (travel.Count > 0) clipInfo += $" travel_path={string.Join(">", travel)}";
                }
                var player = t.GetNodeOrNull<Godot.AnimationPlayer>(t.AnimPlayer);
                string playerInfo = player == null ? "" : $" player_current='{player.CurrentAnimation}' player_playing={player.IsPlaying()}";
                var vars = t.GetNodeOrNull(t.AdvanceExpressionBaseNode);
                var sb = new System.Text.StringBuilder();
                if (t.HasMeta("unity_animator_parameters") && vars != null)
                    foreach (var p in t.GetMeta("unity_animator_parameters").AsGodotArray())
                    {
                        var d = p.AsGodotDictionary();
                        string n = (string)d["name"];
                        var chars = n.ToCharArray(); // The importer's variable names: letters, digits (not first) and "_" only.
                        for (int k = 0; k < chars.Length; k++) { char c = chars[k]; bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (k > 0 && c >= '0' && c <= '9'); if (!ok) chars[k] = '_'; }
                        sb.Append($" {n}={vars.Get(new string(chars)).ToString()}");
                    }
                UnityTrace.Log($"[animlive] {UnityTrace.PathOf(this)} state='{cur}'{clipInfo}{playerInfo} parameters:{sb}");
                if (t.TreeRoot is Godot.AnimationNodeStateMachine sm && pb != null)
                    for (int i = 0; i < sm.GetTransitionCount(); i++)
                        if (sm.GetTransitionFrom(i) == pb.GetCurrentNode())
                        {
                            var tr = sm.GetTransition(i);
                            UnityTrace.Log($"[animlive]   transition to '{sm.GetTransitionTo(i)}' condition='{tr.AdvanceExpression}' mode={tr.AdvanceMode} switch={tr.SwitchMode}");
                        }
            }
            catch (System.Exception e) { UnityTrace.Log($"[animlive] failed: {e.Message}"); }
            try { TraceLayers(); } catch (System.Exception e) { UnityTrace.Log($"[animlive] layers failed: {e.Message}"); }
        }

        // animlive, every layer: the state of the layer, what the state is (clip, blend space with its blend position, the closest point and the
        // clips of all points), the play position, and the transitions out of the state with their conditions.
        void TraceLayers()
        {
            for (int i = 0; i < layerCount; i++)
            {
                var machine = MachineOf(i);
                var pb = PlaybackOf(i);
                if (machine == null || pb == null) continue;
                string cur = pb.GetCurrentNode();
                if (string.IsNullOrEmpty(cur) || !machine.HasNode(cur)) { UnityTrace.Log($"[animlive layer {i}] state='{cur}' (not a node of the layer)"); continue; }
                var node = machine.GetNode(cur);
                string prefix = layerCount > 1 ? $"parameters/Layer{i}/" : "parameters/";
                var sb = new System.Text.StringBuilder();
                sb.Append($"[animlive layer {i}] state='{cur}' kind={node.GetType().Name} position={pb.GetCurrentPlayPosition():0.###}/{pb.GetCurrentLength():0.###}");
                if (node is Godot.AnimationNodeAnimation an) sb.Append($" clip='{an.Animation}'");
                else if (node is Godot.AnimationNodeBlendSpace2D bs2)
                {
                    var pos = Tree.Get(prefix + cur + "/blend_position").AsVector2();
                    sb.Append($" blend_position={pos} points:");
                    for (int k = 0; k < bs2.GetBlendPointCount(); k++)
                        sb.Append($" [{k} at {bs2.GetBlendPointPosition(k)} {(bs2.GetBlendPointNode(k) as Godot.AnimationNodeAnimation)?.Animation}]");
                }
                else if (node is Godot.AnimationNodeBlendSpace1D bs1)
                {
                    sb.Append($" blend_position={Tree.Get(prefix + cur + "/blend_position")} points:");
                    for (int k = 0; k < bs1.GetBlendPointCount(); k++)
                        sb.Append($" [{k} at {bs1.GetBlendPointPosition(k)} {(bs1.GetBlendPointNode(k) as Godot.AnimationNodeAnimation)?.Animation}]");
                }
                UnityTrace.Log(sb.ToString());
                for (int k = 0; k < machine.GetTransitionCount(); k++)
                    if (machine.GetTransitionFrom(k) == cur)
                    {
                        var tr = machine.GetTransition(k);
                        UnityTrace.Log($"[animlive layer {i}]   transition to '{machine.GetTransitionTo(k)}' condition='{tr.AdvanceExpression}' mode={tr.AdvanceMode} switch={tr.SwitchMode}");
                    }
            }
        }

        readonly HashSet<string> scriptKeys = new HashSet<string>();
        bool traced;
        internal bool inactiveAtFirstUse;
        internal bool controllerSetByScript;

        // GODOTN_UNITY_TRACE=animator: the runtime side of the controller at first use and 2 s later (why a character does not play).
        void TraceRuntime(string when)
        {
            var t = tree;
            if (t == null || !Godot.GodotObject.IsInstanceValid(t)) { UnityTrace.Log($"[animator {when}] {UnityTrace.PathOf(this)}: no AnimationTree"); return; }
            var player = t.GetNodeOrNull<Godot.AnimationPlayer>(t.AnimPlayer);
            string root = t.TreeRoot?.GetType().Name ?? "null";
            var pb = Playback();
            string current;
            try { current = pb == null ? "no playback" : "'" + pb.GetCurrentNode() + "' playing=" + pb.IsPlaying(); } catch (System.Exception e) { current = "error " + e.Message; }
            string rootNode = player != null ? (player.GetNodeOrNull(player.RootNode) != null ? "yes" : "no") : "n/a";
            UnityTrace.Log($"[animator {when}] {UnityTrace.PathOf(this)}: tree_root={root} active={t.Active} callback={t.CallbackModeProcess} in_tree={t.IsInsideTree()} " +
                $"current={current} player_path={(player != null ? "yes" : "no")} animations={(player != null ? player.GetAnimationList().Length : -1)} player_root_resolves={rootNode} " +
                $"player_playing={(player != null && player.IsPlaying())} enabled={enabled} speed={speed} controller_set_by_script={controllerSetByScript} " +
                $"script_parameter_keys={scriptKeys.Count} inactive_at_first_use={inactiveAtFirstUse} active_now={gameObject.activeInHierarchy} layers={layerCount}");
            try
            {
                foreach (var l in Layers)
                {
                    var d = l.AsGodotDictionary();
                    int index = (int)(long)d["index"];
                    string cur = "n/a";
                    var lpb = t.Get($"parameters/Layer{index}/playback").Obj as Godot.AnimationNodeStateMachinePlayback;
                    if (lpb != null) cur = "'" + lpb.GetCurrentNode() + "'";
                    UnityTrace.Log($"[animator {when}]   layer {index} '{(string)d["name"]}': weight={GetLayerWeight(index):0.##} mode={((bool)d["additive"] ? "additive" : "override")} current={cur}");
                }
                if (player != null)
                {
                    var root2 = player.GetNodeOrNull(player.RootNode);
                    int total = 0, missing = 0;
                    var sample = new System.Collections.Generic.List<string>();
                    foreach (string an in player.GetAnimationList())
                    {
                        var anim = player.GetAnimation(an);
                        for (int i = 0; i < anim.GetTrackCount(); i++)
                        {
                            total++;
                            var np = anim.TrackGetPath(i);
                            var nodePart = new Godot.NodePath(np.GetConcatenatedNames());
                            if (root2 == null || !root2.HasNode(nodePart)) { missing++; if (sample.Count < 3) sample.Add($"{an}:{np}"); }
                        }
                    }
                    UnityTrace.Log($"[animator {when}]   tracks total={total} path_does_not_resolve={missing}" + (sample.Count > 0 ? " e.g. " + string.Join(", ", sample) : ""));
                }
            }
            catch (System.Exception e) { UnityTrace.Log($"[animator {when}]   layer detail failed: {e.Message}"); }
        }

        public static int StringToHash(string name)
        {
            // FNV-1a; the name is remembered so the int overloads can find the parameter again.
            unchecked
            {
                uint h = 2166136261;
                foreach (char c in name) h = (h ^ c) * 16777619;
                int id = (int)h;
                names[id] = name;
                return id;
            }
        }
        static string NameOf(int hash) => names.TryGetValue(hash, out var n) ? n : null;

        public bool enabled { get => Tree != null && Tree.Active; set { if (Tree != null) Tree.Active = value; } }
        public float speed
        {
            get { var p = Player; return p != null ? p.SpeedScale : 1f; }
            set { var p = Player; if (p != null) p.SpeedScale = value; }
        }
        Godot.AnimationPlayer Player => Tree != null ? Tree.GetNodeOrNull<Godot.AnimationPlayer>(Tree.AnimPlayer) : null;

        public bool HasParameter(string name) => Tree != null && Godot.Animators.HasParameter(Tree, name);
        public void SetBool(string name, bool value) { scriptKeys.Add(name); if (Tree != null) Godot.Animators.SetBool(Tree, name, value); }
        public bool GetBool(string name) => Tree != null && Godot.Animators.GetBool(Tree, name);
        public void SetFloat(string name, float value) { scriptKeys.Add(name); if (Tree != null) Godot.Animators.SetFloat(Tree, name, value); }
        public float GetFloat(string name) => Tree != null ? (float)Godot.Animators.GetFloat(Tree, name) : 0f;
        public void SetInteger(string name, int value) { scriptKeys.Add(name); if (Tree != null) Godot.Animators.SetInteger(Tree, name, value); }
        public int GetInteger(string name) => Tree != null ? (int)Godot.Animators.GetInteger(Tree, name) : 0;
        public void SetTrigger(string name)
        {
            scriptKeys.Add(name);
            if (UnityTrace.Animator) TriggerTrace("SetTrigger", name);
            if (Tree != null) Godot.Animators.SetTrigger(Tree, name);
        }
        public void ResetTrigger(string name)
        {
            if (UnityTrace.Animator) TriggerTrace("ResetTrigger", name);
            if (Tree != null) Godot.Animators.ResetTrigger(Tree, name);
        }
        void TriggerTrace(string call, string name)
        {
            string state = "no playback";
            try { var pb = Tree != null ? Playback() : null; if (pb != null) state = "'" + pb.GetCurrentNode() + "'"; } catch (System.Exception) { }
            UnityTrace.Log($"[trigger] {call}('{name}') on {UnityTrace.PathOf(this)}: tree={(Tree == null ? "none" : "yes")} tree_active={(Tree != null && Tree.Active)} in_tree={(Tree != null && Tree.IsInsideTree())} " +
                $"active_in_hierarchy={gameObject.activeInHierarchy} parameter_known={(Tree != null && Godot.Animators.HasParameter(Tree, name))} state={state}");
        }

        public void SetBool(int id, bool value) { var n = NameOf(id); if (n != null) SetBool(n, value); }
        public bool GetBool(int id) { var n = NameOf(id); return n != null && GetBool(n); }
        public void SetFloat(int id, float value) { var n = NameOf(id); if (n != null) SetFloat(n, value); }
        public float GetFloat(int id) { var n = NameOf(id); return n != null ? GetFloat(n) : 0f; }
        public void SetInteger(int id, int value) { var n = NameOf(id); if (n != null) SetInteger(n, value); }
        public int GetInteger(int id) { var n = NameOf(id); return n != null ? GetInteger(n) : 0; }
        public void SetTrigger(int id) { var n = NameOf(id); if (n != null) SetTrigger(n); }
        public void ResetTrigger(int id) { var n = NameOf(id); if (n != null) ResetTrigger(n); }

        // Name of the state the state machine is in (Unity: GetCurrentAnimatorStateInfo(0).IsName).
        public bool IsInState(string stateName)
        {
            if (Tree == null) return false;
            var pb = Playback();
            if (pb == null) return false;
            string current = pb.GetCurrentNode();
            if (current == stateName) return true;
            // A state whose Godot name differs from Unity's (sub state machine path, "Start"/"End", duplicates).
            if (Tree.HasMeta("unity_state_names"))
            {
                var names = (Godot.Collections.Dictionary)Tree.GetMeta("unity_state_names");
                if (names.ContainsKey(current))
                {
                    string unity = (string)names[current];
                    if (unity == stateName || stateName.EndsWith("." + unity)) return true;
                }
            }
            return false;
        }

        // Unity's Play(stateName, layer): jump to a state. Without a layer (-1) the first layer that has a state of this name is used.
        public void Play(string stateName) => PlayState(stateName, -1);

        internal void PlayState(string stateName, int layer)
        {
            if (Tree == null || stateName == null) return;
            string godotName = GodotStateName(stateName);
            if (layer < 0) layer = LayerOfState(godotName);
            var pb = PlaybackOf(layer < 0 ? 0 : layer);
            if (UnityTrace.Animator)
                UnityTrace.Log($"[play] Play('{stateName}') on {UnityTrace.PathOf(this)}: layer={layer} playback={(pb == null ? "none" : "yes")} state_known={layer >= 0}");
            pb?.Start(godotName);
        }

        // The state machine of a layer of the controller (the tree root with one layer, else the layer's machine in the layer blend tree).
        Godot.AnimationNodeStateMachine MachineOf(int layer)
        {
            if (Tree == null) return null;
            if (Tree.TreeRoot is Godot.AnimationNodeStateMachine single) return layer == 0 ? single : null;
            if (Tree.TreeRoot is Godot.AnimationNodeBlendTree bt && bt.HasNode("Layer" + layer)) return bt.GetNode("Layer" + layer) as Godot.AnimationNodeStateMachine;
            return null;
        }

        // The index of the first layer that has a state of this (Godot) name; -1 when none has.
        int LayerOfState(string godotName)
        {
            for (int i = 0; i < layerCount; i++)
            {
                var m = MachineOf(i);
                if (m != null && m.HasNode(godotName)) return i;
            }
            return -1;
        }

        internal Godot.AnimationNodeStateMachinePlayback PlaybackOf(int layer)
        {
            if (layer <= 0) return Playback();
            if (Tree == null) return null;
            return Tree.Get($"parameters/Layer{layer}/playback").Obj as Godot.AnimationNodeStateMachinePlayback;
        }

        // Unity's SetFloat(name, value, dampTime, deltaTime): the parameter follows the value over about dampTime.
        public void SetFloat(string name, float value, float dampTime, float deltaTime)
        {
            float current = GetFloat(name);
            if (dampTime <= 0f || deltaTime <= 0f) { SetFloat(name, value); return; }
            SetFloat(name, current + (value - current) * Mathf.Min(1f, deltaTime / dampTime));
        }
        public void SetFloat(int id, float value, float dampTime, float deltaTime) { var n = NameOf(id); if (n != null) SetFloat(n, value, dampTime, deltaTime); }

        // The Godot name of a state that was given in Unity's terms (renamed states, "Layer.State" paths).
        string GodotStateName(string unityName)
        {
            if (Tree.HasMeta("unity_state_names"))
            {
                var names = (Godot.Collections.Dictionary)Tree.GetMeta("unity_state_names");
                string shortName = unityName.Contains('.') ? unityName.Substring(unityName.LastIndexOf('.') + 1) : unityName;
                foreach (var kv in names)
                    if ((string)kv.Value == unityName || (string)kv.Value == shortName) return (string)kv.Key;
            }
            return unityName;
        }

        // The state machine of the base layer: the tree root, or "Layer0" of the blend tree used when there are more layers.
        Godot.AnimationNodeStateMachinePlayback Playback()
        {
            if (Tree == null) return null;
            return (Tree.Get("parameters/playback").Obj ?? Tree.Get("parameters/Layer0/playback").Obj) as Godot.AnimationNodeStateMachinePlayback;
        }

        Godot.Collections.Array Layers => Tree != null && Tree.HasMeta("unity_layers") ? (Godot.Collections.Array)Tree.GetMeta("unity_layers") : new Godot.Collections.Array();

        public int layerCount => 1 + Layers.Count;

        public int GetLayerIndex(string layerName)
        {
            foreach (var l in Layers) { var d = l.AsGodotDictionary(); if ((string)d["name"] == layerName) return (int)(long)d["index"]; }
            return layerName == "Base Layer" ? 0 : -1;
        }

        public string GetLayerName(int layerIndex)
        {
            foreach (var l in Layers) { var d = l.AsGodotDictionary(); if ((int)(long)d["index"] == layerIndex) return (string)d["name"]; }
            return layerIndex == 0 ? "Base Layer" : "";
        }

        public float GetLayerWeight(int layerIndex)
        {
            if (layerIndex == 0) return 1f;
            foreach (var l in Layers)
            {
                var d = l.AsGodotDictionary();
                if ((int)(long)d["index"] == layerIndex) return (float)Tree.Get((string)d["parameter"]).AsDouble();
            }
            return 0f;
        }

        public void SetLayerWeight(int layerIndex, float weight)
        {
            if (layerIndex == 0) return; // The base layer always has the weight 1.
            foreach (var l in Layers)
            {
                var d = l.AsGodotDictionary();
                if ((int)(long)d["index"] == layerIndex) Tree.Set((string)d["parameter"], Mathf.Clamp01(weight));
            }
        }
    }
}
