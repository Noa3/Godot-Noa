// Input System devices: game pads (read from the Godot joypad of the same index), controls, device change events and
// control schemes. Nothing here copies Unity code; the members follow Unity's public documentation.
using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine.InputSystem.Controls
{
    public abstract class InputControl
    {
        public string name { get; internal set; } = "";
        public string displayName { get; internal set; } = "";
        public string path { get; internal set; } = "";
        public InputDevice device { get; internal set; }
        public InputControl parent { get; internal set; }
        public bool noisy { get; set; }
        public abstract object ReadValueAsObject();
        public override string ToString() => path;
    }

    public abstract class InputControl<TValue> : InputControl where TValue : struct
    {
        internal Func<TValue> source;
        public TValue ReadValue() => source != null ? source() : default;
        public TValue ReadUnprocessedValue() => ReadValue();
        public override object ReadValueAsObject() => ReadValue();
    }

    public class AxisControl : InputControl<float> { }

    public class ButtonControl : AxisControl
    {
        public float pressPoint { get; set; } = 0.5f;
        bool wasDown;
        int lastFrame = -1;
        bool pressedFrame, releasedFrame;
        void Poll()
        {
            int frame = Time.frameCount;
            if (frame == lastFrame) return;
            bool down = isPressed;
            pressedFrame = down && !wasDown;
            releasedFrame = !down && wasDown;
            wasDown = down;
            lastFrame = frame;
        }
        public bool isPressed => ReadValue() >= pressPoint;
        public bool wasPressedThisFrame { get { Poll(); return pressedFrame; } }
        public bool wasReleasedThisFrame { get { Poll(); return releasedFrame; } }
    }

    public class Vector2Control : InputControl<Vector2>
    {
        public AxisControl x { get; internal set; } = new AxisControl();
        public AxisControl y { get; internal set; } = new AxisControl();
    }

    public class StickControl : Vector2Control
    {
        public ButtonControl up { get; internal set; } = new ButtonControl();
        public ButtonControl down { get; internal set; } = new ButtonControl();
        public ButtonControl left { get; internal set; } = new ButtonControl();
        public ButtonControl right { get; internal set; } = new ButtonControl();
    }

    public class DpadControl : Vector2Control
    {
        public ButtonControl up { get; internal set; } = new ButtonControl();
        public ButtonControl down { get; internal set; } = new ButtonControl();
        public ButtonControl left { get; internal set; } = new ButtonControl();
        public ButtonControl right { get; internal set; } = new ButtonControl();
    }
}

namespace UnityEngine.InputSystem.Utilities
{
    // A read-only view of a list, as the Input System returns its device lists.
    public readonly struct ReadOnlyArray<TValue> : IReadOnlyList<TValue>
    {
        readonly IReadOnlyList<TValue> items;
        public ReadOnlyArray(IReadOnlyList<TValue> items) { this.items = items; }
        public int Count => items?.Count ?? 0;
        public TValue this[int index] => items[index];
        public IEnumerator<TValue> GetEnumerator() => (items ?? new List<TValue>()).GetEnumerator();
        System.Collections.IEnumerator System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
        public TValue[] ToArray() => items == null ? new TValue[0] : items.ToArray();
        public static implicit operator ReadOnlyArray<TValue>(TValue[] array) => new ReadOnlyArray<TValue>(array);
    }
}

namespace UnityEngine.InputSystem.Layouts
{
    public struct InputDeviceDescription
    {
        public string interfaceName { get; set; }
        public string deviceClass { get; set; }
        public string manufacturer { get; set; }
        public string product { get; set; }
        public string serial { get; set; }
        public string version { get; set; }
        public string capabilities { get; set; }
    }
}

namespace UnityEngine.InputSystem
{
    using UnityEngine.InputSystem.Controls;
    using UnityEngine.InputSystem.Layouts;
    using UnityEngine.InputSystem.Utilities;

    public enum InputDeviceChange { Added, Removed, Disconnected, Reconnected, Enabled, Disabled, UsageChanged, ConfigurationChanged, SoftReset, HardReset }

    public class InputDevice : Controls.InputControl
    {
        public int deviceId { get; internal set; }
        public bool added { get; internal set; }
        public bool enabled { get; internal set; } = true;
        public string layout { get; internal set; } = "";
        public InputDeviceDescription description { get; internal set; }
        public override object ReadValueAsObject() => null;
    }

    // A game pad. Axes and buttons read the Godot joypad of the same index.
    public class Gamepad : InputDevice
    {
        static readonly Dictionary<int, Gamepad> pads = new Dictionary<int, Gamepad>();
        static bool hooked;

        public int joypadIndex { get; }

        public ButtonControl buttonSouth { get; }
        public ButtonControl buttonEast { get; }
        public ButtonControl buttonWest { get; }
        public ButtonControl buttonNorth { get; }
        public ButtonControl aButton => buttonSouth;
        public ButtonControl bButton => buttonEast;
        public ButtonControl xButton => buttonWest;
        public ButtonControl yButton => buttonNorth;
        public ButtonControl crossButton => buttonSouth;
        public ButtonControl circleButton => buttonEast;
        public ButtonControl squareButton => buttonWest;
        public ButtonControl triangleButton => buttonNorth;
        public ButtonControl startButton { get; }
        public ButtonControl selectButton { get; }
        public ButtonControl leftShoulder { get; }
        public ButtonControl rightShoulder { get; }
        public ButtonControl leftStickButton { get; }
        public ButtonControl rightStickButton { get; }
        public ButtonControl leftTrigger { get; }
        public ButtonControl rightTrigger { get; }
        public StickControl leftStick { get; }
        public StickControl rightStick { get; }
        public DpadControl dpad { get; }

        Gamepad(int index)
        {
            joypadIndex = index;
            deviceId = index + 1;
            added = true;
            layout = "Gamepad";
            string joyName = "";
            try { joyName = Godot.Input.GetJoyName(index); } catch (Exception) { }
            name = displayName = string.IsNullOrEmpty(joyName) ? "Gamepad" : joyName;
            path = "/" + name;
            description = new InputDeviceDescription { interfaceName = "Godot", deviceClass = "Gamepad", product = joyName };

            ButtonControl Button(string n, Godot.JoyButton b) => Make(n, () => Godot.Input.IsJoyButtonPressed(index, b) ? 1f : 0f);
            ButtonControl Make(string n, Func<float> read) { var c = new ButtonControl { name = n, displayName = n, path = path + "/" + n, device = this, parent = this }; c.source = read; return c; }
            AxisControl Axis(string n, Func<float> read) { var c = new AxisControl { name = n, displayName = n, path = path + "/" + n, device = this, parent = this }; c.source = read; return c; }

            buttonSouth = Button("buttonSouth", Godot.JoyButton.A);
            buttonEast = Button("buttonEast", Godot.JoyButton.B);
            buttonWest = Button("buttonWest", Godot.JoyButton.X);
            buttonNorth = Button("buttonNorth", Godot.JoyButton.Y);
            startButton = Button("start", Godot.JoyButton.Start);
            selectButton = Button("select", Godot.JoyButton.Back);
            leftShoulder = Button("leftShoulder", Godot.JoyButton.LeftShoulder);
            rightShoulder = Button("rightShoulder", Godot.JoyButton.RightShoulder);
            leftStickButton = Button("leftStickPress", Godot.JoyButton.LeftStick);
            rightStickButton = Button("rightStickPress", Godot.JoyButton.RightStick);
            leftTrigger = Make("leftTrigger", () => Godot.Input.GetJoyAxis(index, Godot.JoyAxis.TriggerLeft));
            rightTrigger = Make("rightTrigger", () => Godot.Input.GetJoyAxis(index, Godot.JoyAxis.TriggerRight));
            leftStick = Stick("leftStick", Godot.JoyAxis.LeftX, Godot.JoyAxis.LeftY);
            rightStick = Stick("rightStick", Godot.JoyAxis.RightX, Godot.JoyAxis.RightY);
            dpad = new DpadControl { name = "dpad", displayName = "D-Pad", path = path + "/dpad", device = this, parent = this };
            dpad.up = Button("up", Godot.JoyButton.DpadUp);
            dpad.down = Button("down", Godot.JoyButton.DpadDown);
            dpad.left = Button("left", Godot.JoyButton.DpadLeft);
            dpad.right = Button("right", Godot.JoyButton.DpadRight);
            dpad.source = () => new Vector2(dpad.right.ReadValue() - dpad.left.ReadValue(), dpad.up.ReadValue() - dpad.down.ReadValue());
            dpad.x.source = () => dpad.ReadValue().x;
            dpad.y.source = () => dpad.ReadValue().y;

            StickControl Stick(string n, Godot.JoyAxis ax, Godot.JoyAxis ay)
            {
                var s = new StickControl { name = n, displayName = n, path = path + "/" + n, device = this, parent = this };
                s.source = () => new Vector2(Godot.Input.GetJoyAxis(index, ax), -Godot.Input.GetJoyAxis(index, ay));
                s.x.source = () => s.ReadValue().x;
                s.y.source = () => s.ReadValue().y;
                s.up.source = () => Mathf.Max(0f, s.ReadValue().y);
                s.down.source = () => Mathf.Max(0f, -s.ReadValue().y);
                s.left.source = () => Mathf.Max(0f, -s.ReadValue().x);
                s.right.source = () => Mathf.Max(0f, s.ReadValue().x);
                return s;
            }
        }

        static void Hook()
        {
            if (hooked) return;
            hooked = true;
            try
            {
                Godot.Input.JoyConnectionChanged += (device, connected) =>
                {
                    int index = (int)device;
                    if (connected)
                    {
                        if (!pads.ContainsKey(index)) pads[index] = new Gamepad(index);
                        InputSystem.Raise(pads[index], InputDeviceChange.Added);
                    }
                    else if (pads.TryGetValue(index, out var pad))
                    {
                        pad.added = false;
                        pads.Remove(index);
                        InputSystem.Raise(pad, InputDeviceChange.Removed);
                    }
                };
            }
            catch (Exception) { }
        }

        static void Sync()
        {
            Hook();
            Godot.Collections.Array<int> connected;
            try { connected = Godot.Input.GetConnectedJoypads(); } catch (Exception) { return; }
            foreach (int index in connected) if (!pads.ContainsKey(index)) pads[index] = new Gamepad(index);
            foreach (int index in pads.Keys.ToList()) if (!connected.Contains(index)) pads.Remove(index);
        }

        // The game pad that was used last; the first connected one here.
        public static Gamepad current { get { Sync(); return pads.Count == 0 ? null : pads.OrderBy(p => p.Key).First().Value; } }
        public static ReadOnlyArray<Gamepad> all { get { Sync(); return new ReadOnlyArray<Gamepad>(pads.OrderBy(p => p.Key).Select(p => p.Value).ToList()); } }
        internal static IEnumerable<Gamepad> Connected() { Sync(); return pads.OrderBy(p => p.Key).Select(p => p.Value); }
    }

    public struct InputControlScheme
    {
        public struct DeviceRequirement
        {
            public string controlPath { get; set; }
            public bool isOptional { get; set; }
            public bool isOR { get; set; }
        }
        public string name { get; set; }
        public string bindingGroup { get; set; }
        public IReadOnlyList<DeviceRequirement> deviceRequirements { get; set; }
        public InputControlScheme(string name, IEnumerable<DeviceRequirement> devices = null, string bindingGroup = null)
        {
            this.name = name;
            this.bindingGroup = bindingGroup ?? name;
            deviceRequirements = devices?.ToList() ?? new List<DeviceRequirement>();
        }
        public bool SupportsDevice(InputDevice device) => device != null && deviceRequirements.Any(r => r.controlPath != null && r.controlPath.Contains(device.layout));
    }

    // The Input System's static entry point, as far as projects use it to watch devices.
    public static partial class InputSystem
    {
        public static event Action<InputDevice, InputDeviceChange> onDeviceChange;
        internal static void Raise(InputDevice device, InputDeviceChange change) => onDeviceChange?.Invoke(device, change);
        public static ReadOnlyArray<InputDevice> devices => new ReadOnlyArray<InputDevice>(Gamepad.Connected().Cast<InputDevice>().ToList());
        public static InputDevice GetDevice(string nameOrLayout) => Gamepad.Connected().FirstOrDefault(g => g.name == nameOrLayout || g.layout == nameOrLayout);
        public static T GetDevice<T>() where T : InputDevice => Gamepad.Connected().OfType<T>().FirstOrDefault();
    }
}
