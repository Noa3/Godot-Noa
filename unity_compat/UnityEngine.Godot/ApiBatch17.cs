// Input System actions that work like the real thing: action assets read from their JSON text (FromJson and the
// ".inputactions" files of a project), maps, actions with bindings and composites, a per-frame poll that raises
// started/performed/canceled, PlayerInput, on-screen controls, touch screen, InputUser and interactive rebinding.
// Members follow Unity's public documentation; nothing is copied from Unity.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.Json;
using UnityEngine.InputSystem.Controls;
using UnityEngine.InputSystem.Utilities;

namespace UnityEngine.InputSystem
{
    public enum InputActionPhase { Disabled, Waiting, Started, Performed, Canceled }
    public enum InputActionType { Value, Button, PassThrough }
    public enum InputActionChange { ActionEnabled, ActionDisabled, ActionMapEnabled, ActionMapDisabled, ActionStarted, ActionPerformed, ActionCanceled, BoundControlsAboutToChange, BoundControlsChanged }
    public enum TouchPhase { None, Began, Moved, Ended, Canceled, Stationary }

    public struct InputBinding : IEquatable<InputBinding>
    {
        [Flags] public enum DisplayStringOptions { DontIncludeInteractions = 1, IgnoreBindingOverrides = 2, DontOmitDevice = 4, DontUseShortDisplayNames = 8 }
        public const char Separator = ';';
        public string name { get; set; }
        public Guid id { get; set; }
        public string path { get; set; }
        public string overridePath { get; set; }
        public string interactions { get; set; }
        public string processors { get; set; }
        public string groups { get; set; }
        public string action { get; set; }
        public bool isComposite { get; set; }
        public bool isPartOfComposite { get; set; }
        public string effectivePath { get => overridePath ?? path; set => overridePath = value; }
        public bool hasOverrides => overridePath != null;
        public InputBinding(string path, string action = null, string groups = null, string processors = null, string interactions = null, string name = null)
        {
            this.path = path; this.action = action; this.groups = groups; this.processors = processors; this.interactions = interactions; this.name = name;
            id = Guid.NewGuid(); overridePath = null; isComposite = false; isPartOfComposite = false;
        }
        public static InputBinding MaskByGroup(string group) => new InputBinding { groups = group };
        public static InputBinding MaskByGroups(params string[] groups) => new InputBinding { groups = string.Join(";", groups) };
        public string GetNameOfComposite() { if (!isComposite) return null; int p = path.IndexOf('('); return p < 0 ? path : path.Substring(0, p); }
        public string ToDisplayString(DisplayStringOptions options = 0, InputControl control = null) => InputControlPath.ToHumanReadableString(effectivePath);
        public bool Equals(InputBinding other) => id == other.id && path == other.path && action == other.action;
        public override bool Equals(object obj) => obj is InputBinding b && Equals(b);
        public override int GetHashCode() => id.GetHashCode();
        public bool Matches(InputBinding other) => (string.IsNullOrEmpty(other.path) || other.path == path) && (string.IsNullOrEmpty(other.action) || other.action == action) && (string.IsNullOrEmpty(other.groups) || (groups ?? "").Split(';').Contains(other.groups));
        internal bool InGroup(string group) => string.IsNullOrEmpty(group) || (groups ?? "").Split(';').Contains(group);
    }

    public class InputActionReference : ScriptableObject
    {
        public InputAction action { get; set; }
        public InputActionAsset asset => action?.actionMap?.asset;
        public InputAction ToInputAction() => action;
        public static InputActionReference Create(InputAction action) => new InputActionReference { action = action };
        public static implicit operator InputAction(InputActionReference r) => r?.action;
    }

    // The values of an action as the "SendMessages" notification passes them to an "On<Action>" method.
    public class InputValue
    {
        readonly InputAction action;
        internal InputValue(InputAction a) { action = a; }
        public bool isPressed => action.IsPressed();
        public T Get<T>() where T : struct => action.ReadValue<T>();
        public object Get() => action.ReadValueAsObject();
    }

    public class InputAction : IDisposable
    {
        public string name { get; internal set; }
        public Guid id { get; internal set; } = Guid.NewGuid();
        public InputActionType type { get; set; }
        public string expectedControlType { get; set; }
        public string interactions { get; set; }
        public string processors { get; set; }
        public InputActionMap actionMap { get; internal set; }
        internal readonly List<InputBinding> bindingList = new List<InputBinding>();
        public ReadOnlyArray<InputBinding> bindings => new ReadOnlyArray<InputBinding>(bindingList);
        public ReadOnlyArray<InputControl> controls => new ReadOnlyArray<InputControl>(new List<InputControl>());
        public InputControl activeControl => null;
        public InputActionPhase phase { get; internal set; }
        public bool inProgress => phase == InputActionPhase.Started || phase == InputActionPhase.Performed;
        public bool enabled { get; private set; }
        public InputBinding? bindingMask { get; set; }

        public InputAction(string name = null, InputActionType type = InputActionType.Value, string binding = null, string interactions = null, string processors = null, string expectedControlType = null)
        {
            this.name = name ?? "";
            this.type = type;
            this.interactions = interactions; this.processors = processors; this.expectedControlType = expectedControlType;
            if (!string.IsNullOrEmpty(binding)) bindingList.Add(new InputBinding(binding, this.name));
        }

        public struct CallbackContext
        {
            internal InputAction action;
            internal float time0;
            public InputAction.CallbackContext Self => this;
            public InputActionPhase phase { get; internal set; }
            public InputAction.CallbackContext get => this;
            InputAction a => action;
            public InputAction Action => action;
            public double time => (double)Time.time;
            public double startTime => time0;
            public double duration => (double)Time.time - time0;
            public InputControl control => null;
            public Type valueType => typeof(object);
            public int valueSizeInBytes => 8;
            public object interaction => null;
            public T ReadValue<T>() where T : struct => action.ReadValue<T>();
            public object ReadValueAsObject() => action.ReadValueAsObject();
            public bool ReadValueAsButton() => action.IsPressed();
            public bool performed => phase == InputActionPhase.Performed;
            public bool started => phase == InputActionPhase.Started;
            public bool canceled => phase == InputActionPhase.Canceled;
            public bool waiting => phase == InputActionPhase.Waiting;
        }
        public event Action<CallbackContext> started, performed, canceled;

        public void Enable()
        {
            if (enabled) return;
            enabled = true; phase = InputActionPhase.Waiting;
            InputSystemRuntime.enabledActions.Add(this);
            InputSystem.RaiseActionChange(this, InputActionChange.ActionEnabled);
        }
        public void Disable()
        {
            if (!enabled) return;
            bool wasActive = inProgress;
            enabled = false; phase = InputActionPhase.Disabled;
            InputSystemRuntime.enabledActions.Remove(this);
            if (wasActive) Fire(InputActionPhase.Canceled);
            InputSystem.RaiseActionChange(this, InputActionChange.ActionDisabled);
        }
        public void Reset() { phase = enabled ? InputActionPhase.Waiting : InputActionPhase.Disabled; lastActuated = false; }
        public void Dispose() { Disable(); }
        public InputAction Clone() { var c = new InputAction(name, type, null, interactions, processors, expectedControlType); c.bindingList.AddRange(bindingList); return c; }

        // ---- bindings ----
        public BindingSyntax AddBinding(string path = null, string interactions = null, string processors = null, string groups = null)
        {
            bindingList.Add(new InputBinding { path = path, action = name, interactions = interactions, processors = processors, groups = groups, id = Guid.NewGuid() });
            return new BindingSyntax(this, bindingList.Count - 1);
        }
        public BindingSyntax AddBinding(InputBinding binding) { binding.action = name; if (binding.id == Guid.Empty) binding.id = Guid.NewGuid(); bindingList.Add(binding); return new BindingSyntax(this, bindingList.Count - 1); }
        public CompositeSyntax AddCompositeBinding(string composite, string interactions = null, string processors = null)
        {
            bindingList.Add(new InputBinding { path = composite, action = name, interactions = interactions, processors = processors, isComposite = true, id = Guid.NewGuid() });
            return new CompositeSyntax(this, bindingList.Count - 1);
        }
        public int GetBindingIndex(string group = null, string path = null)
        {
            for (int i = 0; i < bindingList.Count; i++)
                if ((group == null || bindingList[i].InGroup(group)) && (path == null || string.Equals(bindingList[i].effectivePath, path, StringComparison.OrdinalIgnoreCase))) return i;
            return -1;
        }
        public int GetBindingIndex(InputBinding mask) { for (int i = 0; i < bindingList.Count; i++) if (bindingList[i].Matches(mask)) return i; return -1; }
        public string GetBindingDisplayString(InputBinding.DisplayStringOptions options = 0, string group = null)
        {
            foreach (var b in bindingList) if (!b.isComposite && !b.isPartOfComposite && b.InGroup(group)) return b.ToDisplayString(options);
            return "";
        }
        public string GetBindingDisplayString(int bindingIndex, InputBinding.DisplayStringOptions options = 0) => bindingIndex >= 0 && bindingIndex < bindingList.Count ? bindingList[bindingIndex].ToDisplayString(options) : "";

        public struct BindingSyntax
        {
            readonly InputAction a; readonly int i;
            internal BindingSyntax(InputAction a, int i) { this.a = a; this.i = i; }
            InputBinding B { get => a.bindingList[i]; set => a.bindingList[i] = value; }
            public int bindingIndex => i;
            public BindingSyntax WithGroup(string group) { var b = B; b.groups = string.IsNullOrEmpty(b.groups) ? group : b.groups + ";" + group; B = b; return this; }
            public BindingSyntax WithGroups(string groups) { var b = B; b.groups = groups; B = b; return this; }
            public BindingSyntax WithInteraction(string s) { var b = B; b.interactions = string.IsNullOrEmpty(b.interactions) ? s : b.interactions + ";" + s; B = b; return this; }
            public BindingSyntax WithInteractions(string s) { var b = B; b.interactions = s; B = b; return this; }
            public BindingSyntax WithProcessor(string s) { var b = B; b.processors = string.IsNullOrEmpty(b.processors) ? s : b.processors + ";" + s; B = b; return this; }
            public BindingSyntax WithProcessors(string s) { var b = B; b.processors = s; B = b; return this; }
            public BindingSyntax WithPath(string p) { var b = B; b.path = p; B = b; return this; }
            public BindingSyntax WithName(string n) { var b = B; b.name = n; B = b; return this; }
            public BindingSyntax Erase() { a.bindingList.RemoveAt(i); return this; }
        }

        public struct CompositeSyntax
        {
            readonly InputAction a; readonly int i;
            internal CompositeSyntax(InputAction a, int i) { this.a = a; this.i = i; }
            public CompositeSyntax With(string name, string binding, string groups = null, string processors = null)
            {
                a.bindingList.Add(new InputBinding { name = name, path = binding, groups = groups, processors = processors, action = a.name, isPartOfComposite = true, id = Guid.NewGuid() });
                return this;
            }
            public CompositeSyntax NextPartBinding(string name) => this;
            public CompositeSyntax WithName(string n) { var b = a.bindingList[i]; b.name = n; a.bindingList[i] = b; return this; }
        }

        // ---- values ----
        bool legacyHas => name.Length > 0 && Godot.InputMap.HasAction(name);
        bool hasBindings => bindingList.Count > 0;
        internal object Evaluate()
        {
            object best = null; float bestMag = -1f;
            for (int i = 0; i < bindingList.Count; i++)
            {
                var b = bindingList[i];
                if (b.isPartOfComposite) continue;
                if (bindingMask is InputBinding mask && !string.IsNullOrEmpty(mask.groups) && !b.InGroup(mask.groups) && !b.isComposite) continue;
                object c;
                if (b.isComposite)
                {
                    var parts = new List<InputBinding>();
                    int j = i + 1;
                    while (j < bindingList.Count && bindingList[j].isPartOfComposite) parts.Add(bindingList[j++]);
                    i = j - 1;
                    c = InputPaths.Composite(b, parts);
                }
                else c = InputPaths.Process(InputPaths.Read(b.effectivePath), b.processors);
                if (c == null) continue;
                c = InputPaths.Process(c, processors);
                float m = InputPaths.Mag(c);
                if (m > bestMag) { best = c; bestMag = m; }
            }
            return best;
        }
        float Threshold => type == InputActionType.Button || (expectedControlType == "Button") ? 0.5f : 0.0001f;
        public bool IsPressed()
        {
            if (!enabled) return false;
            if (!hasBindings) return legacyHas && Godot.Input.IsActionPressed(name);
            return InputPaths.Mag(Evaluate()) >= (type == InputActionType.Button ? 0.5f : 0.5f);
        }
        public bool IsInProgress() => inProgress;
        int pressedFrame = -1, releasedFrame = -1, performedFrame = -1, completedFrame = -1;
        public bool WasPressedThisFrame() => enabled && (hasBindings ? pressedFrame == Time.frameCount : legacyHas && Godot.Input.IsActionJustPressed(name));
        public bool WasReleasedThisFrame() => enabled && (hasBindings ? releasedFrame == Time.frameCount : legacyHas && Godot.Input.IsActionJustReleased(name));
        public bool WasPerformedThisFrame() => enabled && (hasBindings ? performedFrame == Time.frameCount : WasPressedThisFrame());
        public bool WasCompletedThisFrame() => enabled && (hasBindings ? completedFrame == Time.frameCount : WasReleasedThisFrame());
        public bool triggered => WasPerformedThisFrame();
        public float GetTimeoutCompletionPercentage() => 0f;
        public object ReadValueAsObject()
        {
            if (!enabled) return null;
            if (hasBindings) return Evaluate();
            if (!legacyHas) return null;
            return Godot.Input.GetActionStrength(name);
        }
        public T ReadValue<T>() where T : struct
        {
            if (!enabled) return default;
            if (hasBindings) return InputPaths.Cast<T>(Evaluate());
            if (!legacyHas) return default;
            object v;
            if (typeof(T) == typeof(float)) v = Godot.Input.GetActionStrength(name);
            else if (typeof(T) == typeof(bool)) v = Godot.Input.IsActionPressed(name);
            else if (typeof(T) == typeof(Vector2))
            {
                // A 2D action without bindings reads the four directional actions "<name>_left/_right/_up/_down" when they exist.
                bool four = Godot.InputMap.HasAction(name + "_left");
                var g = four ? Godot.Input.GetVector(name + "_left", name + "_right", name + "_down", name + "_up") : Godot.Vector2.Zero;
                v = new Vector2(g.X, g.Y);
            }
            else v = default(T);
            return (T)v;
        }

        // ---- the per-frame poll ----
        bool lastActuated; object lastValue; double startTime0;
        internal void Poll()
        {
            if (!enabled || !hasBindings) return;
            var value = Evaluate();
            float mag = InputPaths.Mag(value);
            bool actuated = mag >= (type == InputActionType.Button ? 0.5f : Threshold) && mag > 0f;
            int frame = Time.frameCount;
            if (type == InputActionType.PassThrough)
            {
                if (!Equals(value, lastValue)) { phase = InputActionPhase.Performed; performedFrame = frame; Raise(performed, InputActionPhase.Performed, InputActionChange.ActionPerformed); phase = InputActionPhase.Waiting; }
                if (actuated && !lastActuated) pressedFrame = frame;
                if (!actuated && lastActuated) releasedFrame = frame;
            }
            else if (actuated && !lastActuated)
            {
                startTime0 = (double)Time.time;
                pressedFrame = frame; performedFrame = frame;
                phase = InputActionPhase.Started; Raise(started, InputActionPhase.Started, InputActionChange.ActionStarted);
                phase = InputActionPhase.Performed; Raise(performed, InputActionPhase.Performed, InputActionChange.ActionPerformed);
            }
            else if (actuated && type == InputActionType.Value && !Equals(value, lastValue))
            {
                performedFrame = frame;
                phase = InputActionPhase.Performed; Raise(performed, InputActionPhase.Performed, InputActionChange.ActionPerformed);
            }
            else if (!actuated && lastActuated)
            {
                releasedFrame = frame; completedFrame = frame;
                phase = InputActionPhase.Canceled; Raise(canceled, InputActionPhase.Canceled, InputActionChange.ActionCanceled);
                phase = InputActionPhase.Waiting;
            }
            lastActuated = actuated; lastValue = value;
        }
        void Fire(InputActionPhase p) { var ev = p == InputActionPhase.Canceled ? canceled : performed; Raise(ev, p, p == InputActionPhase.Canceled ? InputActionChange.ActionCanceled : InputActionChange.ActionPerformed); }
        void Raise(Action<CallbackContext> ev, InputActionPhase p, InputActionChange change)
        {
            var ctx = new CallbackContext { action = this, phase = p, time0 = (float)startTime0 };
            try { ev?.Invoke(ctx); } catch (Exception e) { Debug.LogException(e); }
            try { actionMap?.RaiseTriggered(ctx); } catch (Exception e) { Debug.LogException(e); }
            InputSystem.RaiseActionChange(this, change);
        }
    }

    public class InputActionMap : IDisposable, IEnumerable<InputAction>, IInputActionCollection2
    {
        public string name { get; internal set; }
        public Guid id { get; internal set; } = Guid.NewGuid();
        public InputActionAsset asset { get; internal set; }
        internal readonly List<InputAction> actionList = new List<InputAction>();
        public ReadOnlyArray<InputAction> actions => new ReadOnlyArray<InputAction>(actionList);
        public ReadOnlyArray<InputBinding> bindings => new ReadOnlyArray<InputBinding>(actionList.SelectMany(a => a.bindingList).ToList());
        IEnumerable<InputBinding> IInputActionCollection2.bindings => actionList.SelectMany(a => a.bindingList);
        public bool enabled => actionList.Count > 0 && actionList.Any(a => a.enabled);
        public InputBinding? bindingMask { get; set; }
        public ReadOnlyArray<InputDevice>? devices { get; set; }
        public ReadOnlyArray<InputControlScheme> controlSchemes => asset != null ? asset.controlSchemes : new ReadOnlyArray<InputControlScheme>(new List<InputControlScheme>());
        public event Action<InputAction.CallbackContext> actionTriggered;
        internal void RaiseTriggered(InputAction.CallbackContext c) => actionTriggered?.Invoke(c);

        public InputActionMap(string name = null) { this.name = name ?? ""; }
        public InputAction AddAction(string name, InputActionType type = InputActionType.Value, string binding = null, string interactions = null, string processors = null, string expectedControlType = null)
        {
            var a = new InputAction(name, type, binding, interactions, processors, expectedControlType) { actionMap = this };
            actionList.Add(a);
            return a;
        }
        public InputAction FindAction(string nameOrId, bool throwIfNotFound = false)
        {
            if (nameOrId == null) return null;
            int slash = nameOrId.IndexOf('/');
            if (slash > 0 && nameOrId.Substring(0, slash) == name) nameOrId = nameOrId.Substring(slash + 1);
            var a = actionList.FirstOrDefault(x => string.Equals(x.name, nameOrId, StringComparison.OrdinalIgnoreCase))
                ?? (Guid.TryParse(nameOrId, out var g) ? actionList.FirstOrDefault(x => x.id == g) : null);
            if (a == null && asset != null && asset.legacy) a = AddAction(nameOrId);
            if (a == null && throwIfNotFound) throw new ArgumentException($"Cannot find action '{nameOrId}' in {name}");
            return a;
        }
        public InputAction FindAction(Guid id) => actionList.FirstOrDefault(a => a.id == id);
        public InputAction this[string actionName] => FindAction(actionName, true);
        public bool Contains(InputAction action) => action != null && action.actionMap == this;
        public int FindBinding(InputBinding mask, out InputAction action)
        {
            foreach (var a in actionList) { int i = a.GetBindingIndex(mask); if (i >= 0) { action = a; return i; } }
            action = null; return -1;
        }
        public void Enable()
        {
            if (enabled && actionList.All(a => a.enabled)) return;
            foreach (var a in actionList) a.Enable();
            InputSystem.RaiseActionChange(this, InputActionChange.ActionMapEnabled);
        }
        public void Disable()
        {
            if (!enabled) return;
            foreach (var a in actionList) a.Disable();
            InputSystem.RaiseActionChange(this, InputActionChange.ActionMapDisabled);
        }
        public void Dispose() => Disable();
        public InputActionMap Clone()
        {
            var m = new InputActionMap(name);
            foreach (var a in actionList) { var c = a.Clone(); c.actionMap = m; c.id = a.id; m.actionList.Add(c); }
            return m;
        }
        public IEnumerator<InputAction> GetEnumerator() => actionList.GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
        public string ToJson() => InputActionAsset.MapsToJson(new[] { this }, null);
    }

    public class InputActionAsset : ScriptableObject, IInputActionCollection2
    {
        internal readonly List<InputActionMap> mapList = new List<InputActionMap>();
        readonly List<InputControlScheme> schemeList = new List<InputControlScheme>();
        // An asset that was never read from text (a ScriptableObject placeholder): maps and actions appear on demand and read
        // the Godot input action of the same name.
        internal bool legacy = true;
        public ReadOnlyArray<InputActionMap> actionMaps => new ReadOnlyArray<InputActionMap>(mapList);
        public ReadOnlyArray<InputControlScheme> controlSchemes => new ReadOnlyArray<InputControlScheme>(schemeList);
        public IEnumerable<InputAction> actions => mapList.SelectMany(m => m.actionList);
        public IEnumerable<InputBinding> bindings => actions.SelectMany(a => a.bindingList);
        public InputBinding? bindingMask { get; set; }
        public ReadOnlyArray<InputDevice>? devices { get; set; }
        public bool enabled => mapList.Any(m => m.enabled);

        public static InputActionAsset FromJson(string json) { var a = CreateInstance<InputActionAsset>(); a.LoadFromJson(json); return a; }
        public void LoadFromJson(string json)
        {
            mapList.Clear(); schemeList.Clear(); legacy = false;
            using var doc = JsonDocument.Parse(json);
            var root = doc.RootElement;
            if (root.TryGetProperty("name", out var n) && n.ValueKind == JsonValueKind.String) name = n.GetString();
            if (root.TryGetProperty("maps", out var maps))
                foreach (var me in maps.EnumerateArray())
                {
                    var map = new InputActionMap(Str(me, "name")) { asset = this };
                    if (Guid.TryParse(Str(me, "id"), out var mid)) map.id = mid;
                    if (me.TryGetProperty("actions", out var acts))
                        foreach (var ae in acts.EnumerateArray())
                        {
                            Enum.TryParse<InputActionType>(Str(ae, "type"), true, out var t);
                            var act = map.AddAction(Str(ae, "name"), t, null, NullIfEmpty(Str(ae, "interactions")), NullIfEmpty(Str(ae, "processors")), NullIfEmpty(Str(ae, "expectedControlType")));
                            if (Guid.TryParse(Str(ae, "id"), out var aid)) act.id = aid;
                        }
                    if (me.TryGetProperty("bindings", out var binds))
                        foreach (var be in binds.EnumerateArray())
                        {
                            var b = new InputBinding
                            {
                                name = Str(be, "name"), path = Str(be, "path"), interactions = NullIfEmpty(Str(be, "interactions")), processors = NullIfEmpty(Str(be, "processors")),
                                groups = NullIfEmpty(Str(be, "groups")), action = Str(be, "action"),
                                isComposite = Bool(be, "isComposite"), isPartOfComposite = Bool(be, "isPartOfComposite"),
                            };
                            b.id = Guid.TryParse(Str(be, "id"), out var bid) ? bid : Guid.NewGuid();
                            var target = map.actionList.FirstOrDefault(a => a.name == b.action);
                            if (target != null) target.bindingList.Add(b);
                        }
                    mapList.Add(map);
                }
            if (root.TryGetProperty("controlSchemes", out var schemes))
                foreach (var se in schemes.EnumerateArray())
                {
                    var reqs = new List<InputControlScheme.DeviceRequirement>();
                    if (se.TryGetProperty("devices", out var devs))
                        foreach (var de in devs.EnumerateArray())
                            reqs.Add(new InputControlScheme.DeviceRequirement { controlPath = Str(de, "devicePath"), isOptional = Bool(de, "isOptional"), isOR = Bool(de, "isOR") });
                    schemeList.Add(new InputControlScheme(Str(se, "name"), reqs, NullIfEmpty(Str(se, "bindingGroup")) ?? Str(se, "name")));
                }
        }
        static string Str(JsonElement e, string key) => e.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.String ? v.GetString() : null;
        static bool Bool(JsonElement e, string key) => e.TryGetProperty(key, out var v) && v.ValueKind == JsonValueKind.True;
        static string NullIfEmpty(string s) => string.IsNullOrEmpty(s) ? null : s;

        internal static readonly JsonSerializerOptions JsonOpts = new JsonSerializerOptions { Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping };
        public string ToJson() => MapsToJson(mapList, schemeList);
        internal static string MapsToJson(IEnumerable<InputActionMap> maps, List<InputControlScheme> schemes)
        {
            var root = new Dictionary<string, object>
            {
                ["maps"] = maps.Select(m => new Dictionary<string, object>
                {
                    ["name"] = m.name, ["id"] = m.id.ToString(),
                    ["actions"] = m.actionList.Select(a => new Dictionary<string, object> { ["name"] = a.name, ["type"] = a.type.ToString(), ["id"] = a.id.ToString(), ["expectedControlType"] = a.expectedControlType ?? "", ["processors"] = a.processors ?? "", ["interactions"] = a.interactions ?? "" }).ToList(),
                    ["bindings"] = m.actionList.SelectMany(a => a.bindingList).Select(b => new Dictionary<string, object> { ["name"] = b.name ?? "", ["id"] = b.id.ToString(), ["path"] = b.path ?? "", ["interactions"] = b.interactions ?? "", ["processors"] = b.processors ?? "", ["groups"] = b.groups ?? "", ["action"] = b.action ?? "", ["isComposite"] = b.isComposite, ["isPartOfComposite"] = b.isPartOfComposite }).ToList(),
                }).ToList(),
                ["controlSchemes"] = (schemes ?? new List<InputControlScheme>()).Select(s => new Dictionary<string, object>
                {
                    ["name"] = s.name, ["bindingGroup"] = s.bindingGroup,
                    ["devices"] = s.deviceRequirements.Select(d => new Dictionary<string, object> { ["devicePath"] = d.controlPath, ["isOptional"] = d.isOptional, ["isOR"] = d.isOR }).ToList(),
                }).ToList(),
            };
            return JsonSerializer.Serialize(root, JsonOpts);
        }

        public InputActionMap FindActionMap(string nameOrId, bool throwIfNotFound = false)
        {
            if (nameOrId == null) return null;
            var m = mapList.FirstOrDefault(x => string.Equals(x.name, nameOrId, StringComparison.OrdinalIgnoreCase))
                ?? (Guid.TryParse(nameOrId, out var g) ? mapList.FirstOrDefault(x => x.id == g) : null);
            if (m == null && legacy) { m = new InputActionMap(nameOrId) { asset = this }; mapList.Add(m); }
            if (m == null && throwIfNotFound) throw new ArgumentException($"Cannot find action map '{nameOrId}' in {name}");
            return m;
        }
        public InputActionMap FindActionMap(Guid id) => mapList.FirstOrDefault(m => m.id == id);
        public InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false)
        {
            if (actionNameOrId == null) return null;
            int slash = actionNameOrId.IndexOf('/');
            if (slash > 0)
            {
                var m = FindActionMap(actionNameOrId.Substring(0, slash), throwIfNotFound);
                return m?.FindAction(actionNameOrId.Substring(slash + 1), throwIfNotFound);
            }
            var a = actions.FirstOrDefault(x => string.Equals(x.name, actionNameOrId, StringComparison.OrdinalIgnoreCase))
                ?? (Guid.TryParse(actionNameOrId, out var g) ? actions.FirstOrDefault(x => x.id == g) : null);
            if (a == null && legacy) a = FindActionMap("").FindAction(actionNameOrId);
            if (a == null && throwIfNotFound) throw new ArgumentException($"Cannot find action '{actionNameOrId}' in {name}");
            return a;
        }
        public InputAction FindAction(Guid id) => actions.FirstOrDefault(a => a.id == id);
        public InputControlScheme? FindControlScheme(string name, bool throwIfNotFound = false)
        {
            int i = FindControlSchemeIndex(name);
            if (i >= 0) return schemeList[i];
            if (throwIfNotFound) throw new ArgumentException($"Cannot find control scheme '{name}' in {this.name}");
            return null;
        }
        public int FindControlSchemeIndex(string name) => schemeList.FindIndex(s => string.Equals(s.name, name, StringComparison.OrdinalIgnoreCase));
        public bool Contains(InputAction action) => action != null && actions.Contains(action);
        public int FindBinding(InputBinding mask, out InputAction action)
        {
            foreach (var m in mapList) { int i = m.FindBinding(mask, out action); if (i >= 0) return i; }
            action = null; return -1;
        }
        public void Enable() { foreach (var m in mapList) m.Enable(); }
        public void Disable() { foreach (var m in mapList) m.Disable(); }
        public void Dispose() => Disable();
        public InputActionAsset Clone()
        {
            var c = CreateInstance<InputActionAsset>();
            c.legacy = legacy; c.name = name;
            foreach (var m in mapList) { var mc = m.Clone(); mc.asset = c; mc.id = m.id; c.mapList.Add(mc); }
            c.schemeList.AddRange(schemeList);
            return c;
        }
        public IEnumerator<InputAction> GetEnumerator() => actions.GetEnumerator();
        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
    }

    public static partial class InputSystem
    {
        public static event Action<object, InputActionChange> onActionChange;
        public static event Action onBeforeUpdate, onAfterUpdate;
        internal static void RaiseActionChange(object obj, InputActionChange change) => onActionChange?.Invoke(obj, change);
        internal static void RaiseUpdate(bool after) { if (after) onAfterUpdate?.Invoke(); else onBeforeUpdate?.Invoke(); }
        public static void EnableDevice(InputDevice device) { if (device != null) device.enabled = true; }
        public static void DisableDevice(InputDevice device, bool keepSendingEvents = false) { if (device != null) device.enabled = false; }
        public static void RegisterInteraction(Type type, string name = null) { }
        public static void RegisterBindingComposite(Type type, string name) { }
        public static void RegisterProcessor(Type type, string name = null) { }
        public static void RegisterInteraction<T>(string name = null) { }
        public static void RegisterBindingComposite<T>(string name = null) { }
        public static void RegisterProcessor<T>(string name = null) { }
        public static void Update() { }
    }

    // Reads binding paths ("<Keyboard>/w", "<Gamepad>/leftStick") from the compat devices.
    internal static class InputPaths
    {
        // On-screen controls write here; the key is the lower-case control path.
        internal static readonly Dictionary<string, object> virtualValues = new Dictionary<string, object>();

        internal static float Mag(object v) => v is float f ? Mathf.Abs(f) : v is Vector2 v2 ? v2.magnitude : v is bool b ? (b ? 1f : 0f) : 0f;
        internal static float ToFloat(object v) => v is float f ? f : v is Vector2 v2 ? v2.magnitude : v is bool b ? (b ? 1f : 0f) : 0f;

        internal static T Cast<T>(object v)
        {
            if (v == null) return default;
            if (v is T t) return t;
            object r = default(T);
            if (typeof(T) == typeof(float)) r = ToFloat(v);
            else if (typeof(T) == typeof(bool)) r = Mag(v) >= 0.5f;
            else if (typeof(T) == typeof(int)) r = (int)ToFloat(v);
            else if (typeof(T) == typeof(Vector2) && v is float) r = default(Vector2);
            else if (typeof(T) == typeof(Vector3) && v is Vector2 q) r = new Vector3(q.x, q.y, 0f);
            return (T)r;
        }

        static bool Pressed(object v) => Mag(v) >= 0.5f;

        internal static object Read(string path)
        {
            if (string.IsNullOrEmpty(path)) return null;
            string low = path.ToLowerInvariant();
            if (virtualValues.TryGetValue(low, out var virt)) return virt;
            if (path.StartsWith("*/{"))
            {
                string usage = path.Substring(3).TrimEnd('}');
                switch (usage)
                {
                    case "Submit": return Max(Read("<Keyboard>/enter"), Read("<Gamepad>/buttonSouth"));
                    case "Cancel": return Max(Read("<Keyboard>/escape"), Read("<Gamepad>/buttonEast"));
                    case "Back": return Max(Read("<Keyboard>/escape"), Read("<Gamepad>/buttonEast"));
                    case "PrimaryAction": return Max(Read("<Mouse>/leftButton"), Read("<Gamepad>/buttonSouth"));
                    case "SecondaryAction": return Max(Read("<Mouse>/rightButton"), Read("<Gamepad>/buttonWest"));
                    case "Navigate": return Max(Read("<Gamepad>/leftStick"), Read("<Gamepad>/dpad"));
                    default: return null;
                }
            }
            string dev, rest;
            int close = path.IndexOf('>');
            if (path.StartsWith("<") && close > 0) { dev = path.Substring(1, close - 1); rest = path.Substring(close + 1); }
            else { int s = path.IndexOf('/'); if (s <= 0) return null; dev = path.Substring(0, s); rest = path.Substring(s); }
            int brace = rest.IndexOf('{');
            if (brace == 0) { int e = rest.IndexOf('}'); rest = e > 0 ? rest.Substring(e + 1) : rest; }
            rest = rest.TrimStart('/');
            var parts = rest.Split('/');
            string control = parts[0], sub = parts.Length > 1 ? parts[1] : null;
            object value = null;
            string d = dev.ToLowerInvariant();
            if (d == "keyboard") value = ReadKey(control);
            else if (d == "mouse" || d == "pointer")
            {
                var m = Mouse.current;
                switch (control)
                {
                    case "leftButton": case "press": value = m.leftButton.ReadValue(); break;
                    case "rightButton": value = m.rightButton.ReadValue(); break;
                    case "middleButton": value = m.middleButton.ReadValue(); break;
                    case "position": value = m.position.ReadValue(); break;
                    case "delta": value = m.delta.ReadValue(); break;
                    case "scroll": value = m.scroll.ReadValue(); break;
                }
            }
            else if (d.Contains("gamepad") || d.Contains("controller") || d == "joystick") value = ReadPad(control);
            if (value == null) return null;
            if (sub != null && value is Vector2 v)
            {
                switch (sub)
                {
                    case "x": return v.x;
                    case "y": return v.y;
                    case "up": return Mathf.Max(0f, v.y);
                    case "down": return Mathf.Max(0f, -v.y);
                    case "left": return Mathf.Max(0f, -v.x);
                    case "right": return Mathf.Max(0f, v.x);
                }
            }
            return value;
        }

        static object Max(object a, object b) => Mag(a) >= Mag(b) ? a : b;

        static object ReadKey(string name)
        {
            var kb = Keyboard.current;
            if (name.StartsWith("#(") && name.EndsWith(")")) name = name.Substring(2, name.Length - 3);
            switch (name.ToLowerInvariant())
            {
                case "anykey": return kb.anyKey.ReadValue();
                case "shift": return Mathf.Max(kb[Key.LeftShift].ReadValue(), kb[Key.RightShift].ReadValue());
                case "ctrl": return Mathf.Max(kb[Key.LeftCtrl].ReadValue(), kb[Key.RightCtrl].ReadValue());
                case "alt": return Mathf.Max(kb[Key.LeftAlt].ReadValue(), kb[Key.RightAlt].ReadValue());
                case "return": name = "Enter"; break;
                case "esc": name = "Escape"; break;
                case "leftcommand": name = "LeftMeta"; break;
                case "rightcommand": name = "RightMeta"; break;
            }
            if (name.Length == 1 && char.IsDigit(name[0])) name = "Digit" + name;
            if (Enum.TryParse<Key>(name, true, out var key) && key != Key.None) return kb[key].ReadValue();
            return null;
        }

        static object ReadPad(string control)
        {
            var g = Gamepad.current;
            if (g == null) return null;
            switch (control)
            {
                case "buttonSouth": case "a": case "cross": return g.buttonSouth.ReadValue();
                case "buttonEast": case "b": case "circle": return g.buttonEast.ReadValue();
                case "buttonWest": case "x": case "square": return g.buttonWest.ReadValue();
                case "buttonNorth": case "y": case "triangle": return g.buttonNorth.ReadValue();
                case "start": return g.startButton.ReadValue();
                case "select": return g.selectButton.ReadValue();
                case "leftShoulder": return g.leftShoulder.ReadValue();
                case "rightShoulder": return g.rightShoulder.ReadValue();
                case "leftTrigger": return g.leftTrigger.ReadValue();
                case "rightTrigger": return g.rightTrigger.ReadValue();
                case "leftStickPress": return g.leftStickButton.ReadValue();
                case "rightStickPress": return g.rightStickButton.ReadValue();
                case "leftStick": case "stick": return g.leftStick.ReadValue();
                case "rightStick": return g.rightStick.ReadValue();
                case "dpad": return g.dpad.ReadValue();
            }
            return null;
        }

        static Dictionary<string, string> Args(string text)
        {
            var d = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            int o = text.IndexOf('('), c = text.LastIndexOf(')');
            if (o < 0 || c < o) return d;
            foreach (var kv in text.Substring(o + 1, c - o - 1).Split(','))
            {
                var p = kv.Split('=');
                d[p[0].Trim()] = p.Length > 1 ? p[1].Trim() : "true";
            }
            return d;
        }
        static float F(Dictionary<string, string> a, string key, float def) => a.TryGetValue(key, out var s) && float.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out var f) ? f : def;

        internal static object Process(object v, string processors)
        {
            if (v == null || string.IsNullOrEmpty(processors)) return v;
            foreach (var raw in processors.Split(';'))
            {
                var p = raw.Trim();
                if (p.Length == 0) continue;
                int o = p.IndexOf('(');
                string name = (o < 0 ? p : p.Substring(0, o)).ToLowerInvariant();
                var a = Args(p);
                switch (name)
                {
                    case "stickdeadzone":
                        if (v is Vector2 s)
                        {
                            float min = F(a, "min", 0.125f), max = F(a, "max", 0.925f), m = s.magnitude;
                            v = m < min ? default(Vector2) : s.normalized * Mathf.Clamp01((m - min) / Mathf.Max(0.0001f, max - min));
                        }
                        break;
                    case "axisdeadzone":
                        if (v is float f)
                        {
                            float min = F(a, "min", 0.125f), max = F(a, "max", 0.925f), m = Mathf.Abs(f);
                            v = m < min ? 0f : Mathf.Sign(f) * Mathf.Clamp01((m - min) / Mathf.Max(0.0001f, max - min));
                        }
                        break;
                    case "invertvector2":
                        if (v is Vector2 iv) v = new Vector2(F(a, "invertX", 1f) != 0f && !(a.TryGetValue("invertX", out var ix) && ix == "false") ? -iv.x : iv.x, !(a.TryGetValue("invertY", out var iy) && iy == "false") ? -iv.y : iv.y);
                        break;
                    case "scalevector2":
                        if (v is Vector2 sv) v = new Vector2(sv.x * F(a, "x", 1f), sv.y * F(a, "y", 1f));
                        break;
                    case "normalizevector2":
                        if (v is Vector2 nv) v = nv.normalized;
                        break;
                    case "invert":
                        if (v is float inv) v = -inv;
                        break;
                    case "scale":
                        if (v is float sf) v = sf * F(a, "factor", 1f);
                        break;
                    case "clamp":
                        if (v is float cf) v = Mathf.Clamp(cf, F(a, "min", 0f), F(a, "max", 0f));
                        break;
                }
            }
            return v;
        }

        internal static object Composite(InputBinding comp, List<InputBinding> parts)
        {
            string kind = (comp.GetNameOfComposite() ?? "").ToLowerInvariant();
            var args = Args(comp.path);
            float Part(params string[] names)
            {
                float best = 0f;
                foreach (var p in parts)
                    if (names.Contains((p.name ?? "").ToLowerInvariant()))
                        best = Mathf.Max(best, Mag(Process(Read(p.effectivePath), p.processors)));
                return best;
            }
            object result;
            switch (kind)
            {
                case "2dvector": case "dpad":
                    {
                        int mode = (int)F(args, "mode", 0f);
                        float u = Part("up"), dn = Part("down"), l = Part("left"), r = Part("right");
                        if (mode != 2) { u = u >= 0.5f ? 1f : 0f; dn = dn >= 0.5f ? 1f : 0f; l = l >= 0.5f ? 1f : 0f; r = r >= 0.5f ? 1f : 0f; }
                        var vec = new Vector2(r - l, u - dn);
                        if (mode == 0 && vec.magnitude > 1f) vec = vec.normalized;
                        result = vec;
                        break;
                    }
                case "1daxis": case "axis":
                    result = Part("positive") - Part("negative");
                    break;
                case "buttonwithonemodifier": case "buttonwithtwomodifiers":
                    {
                        foreach (var p in parts)
                            if ((p.name ?? "").ToLowerInvariant().StartsWith("modifier") && Mag(Read(p.effectivePath)) < 0.5f) return 0f;
                        float best = 0f;
                        foreach (var p in parts)
                            if (!(p.name ?? "").ToLowerInvariant().StartsWith("modifier")) best = Mathf.Max(best, Mag(Read(p.effectivePath)));
                        result = best;
                        break;
                    }
                default:
                    {
                        float best = 0f;
                        foreach (var p in parts) best = Mathf.Max(best, Mag(Read(p.effectivePath)));
                        result = best;
                        break;
                    }
            }
            return Process(result, comp.processors);
        }
    }

    internal static class InputSystemRuntime
    {
        internal static readonly HashSet<InputAction> enabledActions = new HashSet<InputAction>();
        internal static readonly List<InputActionRebindingExtensions.RebindingOperation> rebinds = new List<InputActionRebindingExtensions.RebindingOperation>();
        internal static void Tick()
        {
            InputSystem.RaiseUpdate(false);
            if (enabledActions.Count > 0)
                foreach (var a in enabledActions.ToArray()) a.Poll();
            if (rebinds.Count > 0)
                foreach (var r in rebinds.ToArray()) r.Poll();
            InputSystem.RaiseUpdate(true);
        }
    }

    public static class InputActionRebindingExtensions
    {
        public static void ApplyBindingOverride(this InputAction action, string newPath) => action.ApplyBindingOverride(new InputBinding { overridePath = newPath });
        public static void ApplyBindingOverride(this InputAction action, int bindingIndex, string path)
        {
            if (bindingIndex < 0 || bindingIndex >= action.bindingList.Count) return;
            var b = action.bindingList[bindingIndex]; b.overridePath = path; action.bindingList[bindingIndex] = b;
        }
        public static void ApplyBindingOverride(this InputAction action, int bindingIndex, InputBinding binding)
        {
            if (bindingIndex < 0 || bindingIndex >= action.bindingList.Count) return;
            var b = action.bindingList[bindingIndex];
            b.overridePath = binding.overridePath; action.bindingList[bindingIndex] = b;
        }
        public static void ApplyBindingOverride(this InputAction action, InputBinding bindingOverride)
        {
            for (int i = 0; i < action.bindingList.Count; i++)
            {
                var b = action.bindingList[i];
                if (b.isComposite || (!string.IsNullOrEmpty(bindingOverride.groups) && !b.InGroup(bindingOverride.groups))) continue;
                if (!string.IsNullOrEmpty(bindingOverride.path) && b.path != bindingOverride.path) continue;
                b.overridePath = bindingOverride.overridePath; action.bindingList[i] = b;
                if (string.IsNullOrEmpty(bindingOverride.groups) && string.IsNullOrEmpty(bindingOverride.path)) break;
            }
        }
        public static void RemoveBindingOverride(this InputAction action, int bindingIndex) => action.ApplyBindingOverride(bindingIndex, (string)null);
        public static void RemoveBindingOverride(this InputAction action, InputBinding bindingMask)
        {
            for (int i = 0; i < action.bindingList.Count; i++) if (action.bindingList[i].Matches(bindingMask)) action.ApplyBindingOverride(i, (string)null);
        }
        public static void RemoveAllBindingOverrides(this InputAction action) { for (int i = 0; i < action.bindingList.Count; i++) action.ApplyBindingOverride(i, (string)null); }
        public static void RemoveAllBindingOverrides(this InputActionMap map) { foreach (var a in map.actionList) a.RemoveAllBindingOverrides(); }
        public static void RemoveAllBindingOverrides(this IInputActionCollection2 c) { foreach (var a in c.OfType<InputAction>()) a.RemoveAllBindingOverrides(); }
        public static string SaveBindingOverridesAsJson(this IInputActionCollection2 c)
        {
            var list = new List<Dictionary<string, object>>();
            foreach (var a in c)
                foreach (var b in a.bindingList)
                    if (b.hasOverrides) list.Add(new Dictionary<string, object> { ["action"] = (a.actionMap != null ? a.actionMap.name + "/" : "") + a.name, ["id"] = b.id.ToString(), ["path"] = b.overridePath, ["interactions"] = "", ["processors"] = "" });
            return JsonSerializer.Serialize(new Dictionary<string, object> { ["bindings"] = list }, InputActionAsset.JsonOpts);
        }
        public static string SaveBindingOverridesAsJson(this InputAction action) => ((IInputActionCollection2)action.actionMap).SaveBindingOverridesAsJson();
        public static void LoadBindingOverridesFromJson(this IInputActionCollection2 c, string json, bool removeExisting = true)
        {
            if (removeExisting) c.RemoveAllBindingOverrides();
            if (string.IsNullOrEmpty(json)) return;
            using var doc = JsonDocument.Parse(json);
            if (!doc.RootElement.TryGetProperty("bindings", out var arr)) return;
            foreach (var e in arr.EnumerateArray())
            {
                if (!Guid.TryParse(e.GetProperty("id").GetString(), out var id)) continue;
                string path = e.GetProperty("path").GetString();
                foreach (var a in c)
                    for (int i = 0; i < a.bindingList.Count; i++)
                        if (a.bindingList[i].id == id) a.ApplyBindingOverride(i, path);
            }
        }
        public static void LoadBindingOverridesFromJson(this InputAction action, string json, bool removeExisting = true) => ((IInputActionCollection2)action.actionMap).LoadBindingOverridesFromJson(json, removeExisting);
        public static string GetBindingDisplayString(this InputAction action, int bindingIndex, out string deviceLayoutName, out string controlPath, InputBinding.DisplayStringOptions options = 0)
        {
            deviceLayoutName = null; controlPath = null;
            if (bindingIndex < 0 || bindingIndex >= action.bindingList.Count) return "";
            var path = action.bindingList[bindingIndex].effectivePath ?? "";
            int close = path.IndexOf('>');
            if (path.StartsWith("<") && close > 0) { deviceLayoutName = path.Substring(1, close - 1); controlPath = path.Substring(close + 2 > path.Length ? path.Length : close + 2); }
            return InputControlPath.ToHumanReadableString(path);
        }

        public static RebindingOperation PerformInteractiveRebinding(this InputAction action, int bindingIndex = -1) => new RebindingOperation { action = action, bindingIndex = bindingIndex };

        // Waits for the next control that is actuated and applies its path as the binding override.
        public sealed class RebindingOperation : IDisposable
        {
            internal InputAction action; internal int bindingIndex;
            readonly List<string> excluded = new List<string>();
            readonly List<string> cancelPaths = new List<string>();
            string mustMatch, group;
            Action<RebindingOperation> onComplete, onCancel, onPotentialMatch;
            bool started, waitForRelease; string candidate; float startTime;
            public InputAction action_ => action;
            public bool completed { get; private set; }
            public bool canceled { get; private set; }
            public float timeout { get; private set; }
            public RebindingOperation WithControlsExcluding(string path) { excluded.Add(path); return this; }
            public RebindingOperation WithCancelingThrough(string path) { cancelPaths.Add(path); return this; }
            public RebindingOperation WithControlsHavingToMatchPath(string path) { mustMatch = path; return this; }
            public RebindingOperation WithBindingGroup(string group) { this.group = group; return this; }
            public RebindingOperation WithTargetBinding(int index) { bindingIndex = index; return this; }
            public RebindingOperation WithExpectedControlType(string t) => this;
            public RebindingOperation WithExpectedControlType<T>() => this;
            public RebindingOperation WithMatchingEventsBeingSuppressed(bool v = true) => this;
            public RebindingOperation WithMagnitudeHavingToBeGreaterThan(float m) => this;
            public RebindingOperation WithTimeout(float seconds) { timeout = seconds; return this; }
            public RebindingOperation OnComplete(Action<RebindingOperation> a) { onComplete += a; return this; }
            public RebindingOperation OnCancel(Action<RebindingOperation> a) { onCancel += a; return this; }
            public RebindingOperation OnPotentialMatch(Action<RebindingOperation> a) { onPotentialMatch += a; return this; }
            public RebindingOperation OnApplyBinding(Action<RebindingOperation, string> a) => this;
            public RebindingOperation OnMatchWaitForAnother(float seconds) { return this; }
            public RebindingOperation Start()
            {
                if (started) return this;
                started = true; startTime = Time.unscaledTime;
                if (bindingIndex < 0) bindingIndex = Math.Max(0, action.GetBindingIndex(group));
                InputSystemRuntime.rebinds.Add(this);
                return this;
            }
            public RebindingOperation Cancel() { Finish(true); return this; }
            public void Dispose() { InputSystemRuntime.rebinds.Remove(this); started = false; }
            public string selectedControlPath => candidate;
            public InputControl selectedControl => null;
            void Finish(bool cancel)
            {
                InputSystemRuntime.rebinds.Remove(this);
                started = false;
                if (cancel) { canceled = true; onCancel?.Invoke(this); }
                else
                {
                    completed = true;
                    action.ApplyBindingOverride(bindingIndex, candidate);
                    onComplete?.Invoke(this);
                }
            }
            static readonly (string, Func<float>)[] mouseControls =
            {
                ("<Mouse>/leftButton", () => Mouse.current.leftButton.ReadValue()),
                ("<Mouse>/rightButton", () => Mouse.current.rightButton.ReadValue()),
                ("<Mouse>/middleButton", () => Mouse.current.middleButton.ReadValue()),
            };
            internal void Poll()
            {
                if (!started) return;
                if (timeout > 0f && Time.unscaledTime - startTime > timeout) { Finish(true); return; }
                if (waitForRelease) { if (InputPaths.Mag(InputPaths.Read(candidate)) < 0.5f) Finish(false); return; }
                foreach (var cp in cancelPaths) if (InputPaths.Mag(InputPaths.Read(cp)) >= 0.5f) { Finish(true); return; }
                string hit = null;
                foreach (Key k in Enum.GetValues(typeof(Key)))
                {
                    if (k == Key.None) continue;
                    if (Keyboard.current[k].ReadValue() >= 0.5f) { hit = "<Keyboard>/" + char.ToLowerInvariant(k.ToString()[0]) + k.ToString().Substring(1); break; }
                }
                if (hit == null) foreach (var (p, read) in mouseControls) if (read() >= 0.5f) { hit = p; break; }
                if (hit == null)
                {
                    var g = Gamepad.current;
                    if (g != null)
                        foreach (var n in new[] { "buttonSouth", "buttonEast", "buttonWest", "buttonNorth", "start", "select", "leftShoulder", "rightShoulder", "leftTrigger", "rightTrigger" })
                            if (InputPaths.Mag(InputPaths.Read("<Gamepad>/" + n)) >= 0.5f) { hit = "<Gamepad>/" + n; break; }
                }
                if (hit == null) return;
                foreach (var ex in excluded) if (string.Equals(ex, hit, StringComparison.OrdinalIgnoreCase)) return;
                if (mustMatch != null && !InputControlPath_Matches(mustMatch, hit)) return;
                candidate = hit;
                onPotentialMatch?.Invoke(this);
                waitForRelease = true;
            }
            static bool InputControlPath_Matches(string pattern, string path)
            {
                var p = pattern.ToLowerInvariant(); var s = path.ToLowerInvariant();
                if (p.Contains("*")) { var parts = p.Split('*'); return s.StartsWith(parts[0]) && s.EndsWith(parts[parts.Length - 1]); }
                return p == s;
            }
        }
    }
}

namespace UnityEngine.InputSystem.Users
{
    public enum InputUserChange { Added, Removed, DevicePaired, DeviceUnpaired, DeviceLost, DeviceRegained, ControlSchemeChanged, ControlsChanged }
    [Flags] public enum InputUserPairingOptions { None = 0, ForceNoPlatformUserAccountSelection = 1, ForcePlatformUserAccountSelection = 2, UnpairCurrentDevicesFromUser = 8 }

    public struct InputUser : IEquatable<InputUser>
    {
        sealed class State { public int index; public bool valid = true; public List<InputDevice> devices = new List<InputDevice>(); public InputActionAsset actions; public InputControlScheme? scheme; public string schemeName; }
        static readonly List<State> users = new List<State>();
        State s;
        InputUser(State s) { this.s = s; }

        public static event Action<InputUser, InputUserChange, InputDevice> onChange;
        public static event Action<InputControl, UnityEngine.InputSystem.LowLevel.InputEventPtr> onUnpairedDeviceUsed { add { } remove { } }
        public static bool listenForUnpairedDeviceActivity { get; set; }
        public static ReadOnlyArray<InputUser> all => new ReadOnlyArray<InputUser>(users.Where(u => u.valid).Select(u => new InputUser(u)).ToList());
        public static int listenForUnpairedDeviceActivityCount => 0;

        public bool valid => s != null && s.valid;
        public int index => s?.index ?? -1;
        public ReadOnlyArray<InputDevice> pairedDevices => new ReadOnlyArray<InputDevice>(s?.devices ?? new List<InputDevice>());
        public ReadOnlyArray<InputDevice> lostDevices => new ReadOnlyArray<InputDevice>(new List<InputDevice>());
        public InputActionAsset actions => s?.actions;
        public InputControlScheme? controlScheme => s?.scheme;
        public InputUserAccountHandle? platformUserAccount => null;
        public string userName => null;
        public long id => s?.index ?? -1;

        public static InputUser CreateUserWithoutPairedDevices()
        {
            var st = new State { index = users.Count };
            users.Add(st);
            var u = new InputUser(st);
            onChange?.Invoke(u, InputUserChange.Added, null);
            return u;
        }
        public static InputUser PerformPairingWithDevice(InputDevice device, InputUser user = default, InputUserPairingOptions options = InputUserPairingOptions.None)
        {
            if (!user.valid) user = CreateUserWithoutPairedDevices();
            if (device != null && !user.s.devices.Contains(device)) { user.s.devices.Add(device); onChange?.Invoke(user, InputUserChange.DevicePaired, device); }
            return user;
        }
        public static InputUser? FindUserPairedToDevice(InputDevice device) { foreach (var u in users) if (u.valid && u.devices.Contains(device)) return new InputUser(u); return null; }
        public static ReadOnlyArray<InputDevice> GetUnpairedInputDevices() => new ReadOnlyArray<InputDevice>(InputSystem.devices.Where(d => FindUserPairedToDevice(d) == null).ToList());
        public static bool GetUnpairedInputDevices(List<InputDevice> list) { list.AddRange(GetUnpairedInputDevices()); return list.Count > 0; }
        public static void ResetGlobalState() { users.Clear(); }
        public static void RemoveAllUsers() { foreach (var u in users.ToArray()) new InputUser(u).UnpairDevicesAndRemoveUser(); }

        public void UnpairDevices() { if (valid) { foreach (var d in s.devices.ToArray()) onChange?.Invoke(this, InputUserChange.DeviceUnpaired, d); s.devices.Clear(); } }
        public void UnpairDevice(InputDevice d) { if (valid && s.devices.Remove(d)) onChange?.Invoke(this, InputUserChange.DeviceUnpaired, d); }
        public void UnpairDevicesAndRemoveUser() { if (!valid) return; UnpairDevices(); s.valid = false; onChange?.Invoke(this, InputUserChange.Removed, null); }
        public void AssociateActionsWithUser(IInputActionCollection actions) { if (valid) s.actions = actions as InputActionAsset; }
        public void ActivateControlScheme(string schemeName)
        {
            if (!valid) return;
            s.schemeName = schemeName; s.scheme = s.actions?.FindControlScheme(schemeName);
            onChange?.Invoke(this, InputUserChange.ControlSchemeChanged, null);
        }
        public void ActivateControlScheme(InputControlScheme scheme) { if (valid) { s.scheme = scheme; s.schemeName = scheme.name; onChange?.Invoke(this, InputUserChange.ControlSchemeChanged, null); } }
        public void PauseHaptics() { }
        public void ResumeHaptics() { }
        public void ResetHaptics() { }
        public bool Equals(InputUser other) => s == other.s;
        public override bool Equals(object obj) => obj is InputUser u && Equals(u);
        public override int GetHashCode() => s?.GetHashCode() ?? 0;
        public static bool operator ==(InputUser a, InputUser b) => a.s == b.s;
        public static bool operator !=(InputUser a, InputUser b) => a.s != b.s;
    }

    public struct InputUserAccountHandle { public string apiName; public string id; }
}

namespace UnityEngine.InputSystem.LowLevel
{
    public struct InputEventPtr { public bool valid => false; }
}

namespace UnityEngine.InputSystem
{
    public enum PlayerNotifications { SendMessages, BroadcastMessages, InvokeUnityEvents, InvokeCSharpEvents }

    // One player: an action asset with a current map, notified the way "Behavior" says.
    public class PlayerInput : MonoBehaviour
    {
        public static readonly List<PlayerInput> allPlayers = new List<PlayerInput>();
        public static ReadOnlyArray<PlayerInput> all => new ReadOnlyArray<PlayerInput>(allPlayers);
        public static int s_AllActivePlayersCount => allPlayers.Count;
        public static PlayerInput GetPlayerByIndex(int playerIndex) => allPlayers.FirstOrDefault(p => p.playerIndex == playerIndex);
        public static PlayerInput FindFirstPairedToDevice(InputDevice device) => allPlayers.FirstOrDefault(p => p.devices.Contains(device));

        public InputActionAsset m_Actions;
        public PlayerNotifications m_NotificationBehavior;
        public string m_DefaultActionMap;
        public string m_DefaultControlScheme;
        public bool m_NeverAutoSwitchControlSchemes;
        public Camera m_Camera;
        public int m_SplitScreenIndex = -1;

        public InputActionAsset actions { get => m_Actions; set { m_Actions = value; } }
        public PlayerNotifications notificationBehavior { get => m_NotificationBehavior; set => m_NotificationBehavior = value; }
        public string defaultActionMap { get => m_DefaultActionMap; set => m_DefaultActionMap = value; }
        public string defaultControlScheme { get => m_DefaultControlScheme; set => m_DefaultControlScheme = value; }
        public bool neverAutoSwitchControlSchemes { get => m_NeverAutoSwitchControlSchemes; set => m_NeverAutoSwitchControlSchemes = value; }
        public Camera camera { get => m_Camera; set => m_Camera = value; }
        public InputActionMap currentActionMap { get; private set; }
        public string currentControlScheme { get; private set; }
        public int playerIndex { get; private set; } = -1;
        public int splitScreenIndex => m_SplitScreenIndex;
        public bool inputIsActive { get; private set; }
        public Users.InputUser user { get; private set; }
        public ReadOnlyArray<InputDevice> devices => user.valid ? user.pairedDevices : new ReadOnlyArray<InputDevice>(new List<InputDevice>());
        public event Action<InputAction.CallbackContext> onActionTriggered;
        public event Action<PlayerInput> onControlsChanged, onDeviceLost, onDeviceRegained;
        public bool hasMissingRequiredDevices => false;
        public static event Action<PlayerInput> PlayerJoinedEvent { add { } remove { } }
        public static event Action<PlayerInput> PlayerLeftEvent { add { } remove { } }

        readonly List<(InputAction, Action<InputAction.CallbackContext>)> handlers = new List<(InputAction, Action<InputAction.CallbackContext>)>();

        void Awake()
        {
            if (m_Actions == null) return;
            // A second player works on its own copy so that both can use the same asset.
            if (allPlayers.Any(p => p.m_Actions == m_Actions)) m_Actions = m_Actions.Clone();
        }

        void OnEnable()
        {
            if (!allPlayers.Contains(this)) allPlayers.Add(this);
            playerIndex = allPlayers.IndexOf(this);
            user = Users.InputUser.CreateUserWithoutPairedDevices();
            if (m_Actions != null) user.AssociateActionsWithUser(m_Actions);
            var scheme = !string.IsNullOrEmpty(m_DefaultControlScheme) ? m_DefaultControlScheme : (m_Actions != null && m_Actions.controlSchemes.Count > 0 ? m_Actions.controlSchemes[0].name : null);
            currentControlScheme = scheme;
            if (Keyboard.current != null) Users.InputUser.PerformPairingWithDevice(Keyboard.current, user);
            if (Mouse.current != null) Users.InputUser.PerformPairingWithDevice(Mouse.current, user);
            if (scheme != null) user.ActivateControlScheme(scheme);
            ActivateInput();
            onControlsChanged?.Invoke(this);
        }

        void OnDisable()
        {
            DeactivateInput();
            allPlayers.Remove(this);
            if (user.valid) user.UnpairDevicesAndRemoveUser();
        }

        public void ActivateInput()
        {
            if (m_Actions == null || inputIsActive) return;
            inputIsActive = true;
            Hook();
            if (!string.IsNullOrEmpty(m_DefaultActionMap)) SwitchCurrentActionMap(m_DefaultActionMap);
            else if (currentActionMap != null) currentActionMap.Enable();
        }

        public void DeactivateInput()
        {
            if (!inputIsActive) return;
            inputIsActive = false;
            currentActionMap?.Disable();
            Unhook();
        }

        public void SwitchCurrentActionMap(string mapNameOrId)
        {
            var map = m_Actions?.FindActionMap(mapNameOrId, false);
            if (map == null) { Debug.LogWarning($"Cannot find action map '{mapNameOrId}' in actions of PlayerInput."); return; }
            if (currentActionMap != null && currentActionMap != map) currentActionMap.Disable();
            currentActionMap = map;
            if (inputIsActive) map.Enable();
        }

        public bool SwitchCurrentControlScheme(params InputDevice[] devices) { onControlsChanged?.Invoke(this); return true; }
        public bool SwitchCurrentControlScheme(string controlScheme, params InputDevice[] devices) { currentControlScheme = controlScheme; if (user.valid) user.ActivateControlScheme(controlScheme); onControlsChanged?.Invoke(this); return true; }
        public InputAction FindAction(string nameOrId, bool throwIfNotFound = false) => m_Actions?.FindAction(nameOrId, throwIfNotFound);
        public T GetDevice<T>() where T : InputDevice => devices.OfType<T>().FirstOrDefault();
        public static PlayerInput Instantiate(GameObject prefab, int playerIndex = -1, string controlScheme = null, int splitScreenIndex = -1, params InputDevice[] pairWithDevices)
        {
            var go = Object.Instantiate(prefab);
            return go.GetComponent<PlayerInput>();
        }

        void Hook()
        {
            Unhook();
            if (m_Actions == null) return;
            foreach (var map in m_Actions.mapList)
            {
                if (currentActionMap == null && (string.IsNullOrEmpty(m_DefaultActionMap) || map.name == m_DefaultActionMap)) currentActionMap = map;
                foreach (var action in map.actionList)
                {
                    Action<InputAction.CallbackContext> h = Notify;
                    action.started += h; action.performed += h; action.canceled += h;
                    handlers.Add((action, h));
                }
            }
        }

        void Unhook()
        {
            foreach (var (a, h) in handlers) { a.started -= h; a.performed -= h; a.canceled -= h; }
            handlers.Clear();
        }

        void Notify(InputAction.CallbackContext ctx)
        {
            // Only the current map notifies this player.
            if (ctx.action.actionMap != currentActionMap) return;
            try { onActionTriggered?.Invoke(ctx); } catch (Exception e) { Debug.LogException(e); }
            if (ctx.phase == InputActionPhase.Started) return;
            string method = "On" + ctx.action.name;
            var value = new InputValue(ctx.action);
            if (m_NotificationBehavior == PlayerNotifications.SendMessages) gameObject.SendMessage(method, value, SendMessageOptions.DontRequireReceiver);
            else if (m_NotificationBehavior == PlayerNotifications.BroadcastMessages) gameObject.BroadcastMessage(method, value, SendMessageOptions.DontRequireReceiver);
        }
    }

    public class TouchControl : InputControl
    {
        public Vector2Control position { get; } = new Vector2Control();
        public Vector2Control delta { get; } = new Vector2Control();
        public ButtonControl press { get; } = new ButtonControl();
        public AxisControl pressure { get; } = new AxisControl();
        public int touchId => 0;
        public bool isInProgress => press.isPressed;
        public TouchPhase phase => press.isPressed ? TouchPhase.Moved : TouchPhase.None;
        public override object ReadValueAsObject() => null;
    }

    public class Touchscreen : Pointer
    {
        static Touchscreen cur;
        // A touch screen exists on mobile platforms only; on a desktop code that checks "current != null" takes the mouse path.
        public static Touchscreen current => Application.isMobilePlatform ? (cur ?? (cur = new Touchscreen())) : null;
        public TouchControl primaryTouch { get; } = new TouchControl();
        public ReadOnlyArray<TouchControl> touches { get; } = new ReadOnlyArray<TouchControl>(new List<TouchControl> { new TouchControl() });
        Touchscreen()
        {
            name = displayName = "Touchscreen"; path = "/Touchscreen"; layout = "Touchscreen"; added = true;
            var p = primaryTouch;
            p.position.source = () => Input.touchCount > 0 ? new Vector2(Input.GetTouch(0).position.x, Input.GetTouch(0).position.y) : default;
            p.press.source = () => Input.touchCount > 0 ? 1f : 0f;
            position = p.position; press = p.press; delta = p.delta;
        }
    }

    public static class EnhancedTouchSupport { public static void Enable() { } public static void Disable() { } public static bool enabled => true; }
}

namespace UnityEngine.InputSystem.OnScreen
{
    using UnityEngine.EventSystems;
    // Writes into a control of a device from the screen: the value reaches every action bound to the control path.
    public abstract class OnScreenControl : MonoBehaviour
    {
        protected abstract string controlPathInternal { get; set; }
        public string controlPath { get => controlPathInternal; set => controlPathInternal = value; }
        protected void SendValueToControl<TValue>(TValue value) where TValue : struct
        {
            if (string.IsNullOrEmpty(controlPathInternal)) return;
            string key = controlPathInternal.ToLowerInvariant();
            if (value is float f && f == 0f || value is Vector2 v && v == default(Vector2)) InputPaths.virtualValues.Remove(key);
            else InputPaths.virtualValues[key] = value;
        }
        protected void InputSystemUpdate() { }
        InputControl controlCache;
        // The control this component writes to (a virtual control: its value is what SendValueToControl last stored).
        protected InputControl control
        {
            get
            {
                string key = (controlPathInternal ?? "").ToLowerInvariant();
                if (controlCache == null || controlCache.path != key)
                {
                    var c = new Vector2Control { path = controlPathInternal ?? "", name = controlPathInternal ?? "" };
                    c.source = () => InputPaths.virtualValues.TryGetValue(key, out var v) && v is Vector2 vec ? vec : default;
                    controlCache = c;
                }
                return controlCache;
            }
            set { controlCache = value; }
        }
    }

    public class OnScreenStick : OnScreenControl, IPointerDownHandler, IPointerUpHandler, IDragHandler
    {
        public enum Behaviour { RelativePositionWithStaticOrigin, ExactPositionWithStaticOrigin, ExactPositionWithDynamicOrigin }
        public string m_ControlPath;
        public float m_MovementRange = 50f;
        public float m_DragThreshold;
        public Behaviour m_Behaviour;
        public float movementRange { get => m_MovementRange; set => m_MovementRange = value; }
        public Behaviour behaviour { get => m_Behaviour; set => m_Behaviour = value; }
        protected override string controlPathInternal { get => m_ControlPath; set => m_ControlPath = value; }
        Vector2 origin, startPos;
        void Start() { var rt = GetComponent<RectTransform>(); startPos = rt != null ? rt.anchoredPosition : default; }
        public void OnPointerDown(PointerEventData eventData) { origin = eventData.position; }
        public void OnDrag(PointerEventData eventData)
        {
            var delta = (eventData.position - origin) / Mathf.Max(0.0001f, m_MovementRange);
            if (delta.magnitude > 1f) delta = delta.normalized;
            var rt = GetComponent<RectTransform>();
            if (rt != null) rt.anchoredPosition = startPos + delta * m_MovementRange;
            SendValueToControl(delta);
        }
        public void OnPointerUp(PointerEventData eventData)
        {
            var rt = GetComponent<RectTransform>();
            if (rt != null) rt.anchoredPosition = startPos;
            SendValueToControl(default(Vector2));
        }
    }

    public class OnScreenButton : OnScreenControl, IPointerDownHandler, IPointerUpHandler
    {
        public string m_ControlPath;
        public string controlPathValue { get => m_ControlPath; set => m_ControlPath = value; }
        protected override string controlPathInternal { get => m_ControlPath; set => m_ControlPath = value; }
        public void OnPointerDown(PointerEventData eventData) => SendValueToControl(1f);
        public void OnPointerUp(PointerEventData eventData) => SendValueToControl(0f);
    }
}
