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
                }
                return tree;
            }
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
        public void SetBool(string name, bool value) { if (Tree != null) Godot.Animators.SetBool(Tree, name, value); }
        public bool GetBool(string name) => Tree != null && Godot.Animators.GetBool(Tree, name);
        public void SetFloat(string name, float value) { if (Tree != null) Godot.Animators.SetFloat(Tree, name, value); }
        public float GetFloat(string name) => Tree != null ? (float)Godot.Animators.GetFloat(Tree, name) : 0f;
        public void SetInteger(string name, int value) { if (Tree != null) Godot.Animators.SetInteger(Tree, name, value); }
        public int GetInteger(string name) => Tree != null ? (int)Godot.Animators.GetInteger(Tree, name) : 0;
        public void SetTrigger(string name) { if (Tree != null) Godot.Animators.SetTrigger(Tree, name); }
        public void ResetTrigger(string name) { if (Tree != null) Godot.Animators.ResetTrigger(Tree, name); }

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

        // Unity's Play(stateName): jump to a state of the root state machine.
        public void Play(string stateName)
        {
            if (Tree == null) return;
            Playback()?.Start(GodotStateName(stateName));
        }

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
