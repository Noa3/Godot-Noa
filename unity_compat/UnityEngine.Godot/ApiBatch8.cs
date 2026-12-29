// More public Unity API surface found missing in real projects: RenderSettings, touch and gyroscope state, TextMeshPro
// font styles, Input System keyboard and mouse devices, non-allocating physics queries, Mathf.PerlinNoise.
// Members follow Unity's public documentation; nothing is copied from Unity.
using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public enum CameraClearFlags { Skybox = 1, Color = 2, SolidColor = 2, Depth = 3, Nothing = 4 }
    public enum TouchPhase { Began, Moved, Stationary, Ended, Canceled }
    public enum TouchType { Direct, Indirect, Stylus }

    public struct Touch
    {
        public int fingerId;
        public Vector2 position, rawPosition, deltaPosition;
        public float deltaTime, pressure, maximumPossiblePressure, radius, radiusVariance, altitudeAngle, azimuthAngle;
        public int tapCount;
        public TouchPhase phase;
        public TouchType type;
    }

    public class Gyroscope
    {
        public bool enabled { get; set; }
        public float updateInterval { get; set; } = 0.02f;
        public Vector3 rotationRate => Vector3.zero;
        public Vector3 rotationRateUnbiased => Vector3.zero;
        public Vector3 gravity => Vector3.zero;
        public Vector3 userAcceleration => Vector3.zero;
        public Quaternion attitude => Quaternion.identity;
    }

    public enum FogMode { Linear = 1, Exponential = 2, ExponentialSquared = 3 }

    public static class RenderSettings
    {
        public static UnityEngine.Rendering.AmbientMode ambientMode { get; set; } = UnityEngine.Rendering.AmbientMode.Skybox;
        public static Color ambientLight { get; set; } = new Color(0.2f, 0.2f, 0.2f, 1f);
        public static Color ambientSkyColor { get; set; } = new Color(0.2f, 0.2f, 0.2f, 1f);
        public static Color ambientEquatorColor { get; set; } = new Color(0.2f, 0.2f, 0.2f, 1f);
        public static Color ambientGroundColor { get; set; } = new Color(0.2f, 0.2f, 0.2f, 1f);
        public static float ambientIntensity { get; set; } = 1f;
        public static bool fog { get; set; }
        public static Color fogColor { get; set; } = new Color(0.5f, 0.5f, 0.5f, 1f);
        public static float fogDensity { get; set; } = 0.01f;
        public static float fogStartDistance { get; set; }
        public static float fogEndDistance { get; set; } = 300f;
        public static FogMode fogMode { get; set; } = FogMode.ExponentialSquared;
        public static Material skybox { get; set; }
        public static Light sun { get; set; }
        public static float reflectionIntensity { get; set; } = 1f;
        public static int reflectionBounces { get; set; } = 1;
        public static UnityEngine.Rendering.DefaultReflectionMode defaultReflectionMode { get; set; }
        public static float haloStrength { get; set; } = 0.5f;
        public static float flareStrength { get; set; } = 1f;
        public static float flareFadeSpeed { get; set; } = 3f;
        public static Color subtractiveShadowColor { get; set; } = new Color(0.42f, 0.478f, 0.627f, 1f);
        public static Texture customReflectionTexture { get; set; }
    }
}

namespace UnityEngine.Rendering
{
    public enum AmbientMode { Skybox, Trilight, Flat = 3, Custom = 4 }
    public enum DefaultReflectionMode { Skybox, Custom }
}

namespace TMPro
{
    [Flags]
    public enum FontStyles
    {
        Normal = 0, Bold = 1, Italic = 2, Underline = 4, LowerCase = 8, UpperCase = 16, SmallCaps = 32,
        Strikethrough = 64, Superscript = 128, Subscript = 256, Highlight = 512,
    }
}

namespace UnityEngine.InputSystem
{
    using UnityEngine.InputSystem.Controls;

    // Keys of the Input System's Keyboard device (names follow the public Key enum).
    public enum Key
    {
        None = 0, Space = 1, Enter = 2, Tab = 3, Backquote = 4, Quote = 5, Semicolon = 6, Comma = 7, Period = 8, Slash = 9,
        Backslash = 10, LeftBracket = 11, RightBracket = 12, Minus = 13, Equals = 14,
        A = 15, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        Digit1 = 41, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9, Digit0,
        LeftShift = 51, RightShift = 52, LeftAlt = 53, RightAlt = 54, LeftCtrl = 55, RightCtrl = 56, LeftMeta = 57, RightMeta = 58,
        ContextMenu = 59, Escape = 60, LeftArrow = 61, RightArrow = 62, UpArrow = 63, DownArrow = 64, Backspace = 65,
        PageDown = 66, PageUp = 67, Home = 68, End = 69, Insert = 70, Delete = 71,
        CapsLock = 72, NumLock = 73, PrintScreen = 74, ScrollLock = 75, Pause = 76,
        NumpadEnter = 77, NumpadDivide = 78, NumpadMultiply = 79, NumpadPlus = 80, NumpadMinus = 81, NumpadPeriod = 82, NumpadEquals = 83,
        Numpad0 = 84, Numpad1, Numpad2, Numpad3, Numpad4, Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
        F1 = 94, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    }

    public class KeyControl : ButtonControl
    {
        public Key keyCode { get; internal set; }
    }

    public class Keyboard : InputDevice
    {
        static Keyboard cur;
        static readonly Dictionary<Key, KeyControl> keys = new Dictionary<Key, KeyControl>();
        public static Keyboard current => cur ?? (cur = new Keyboard { name = "Keyboard", displayName = "Keyboard", path = "/Keyboard", layout = "Keyboard", added = true });

        static Godot.Key ToGodot(Key k)
        {
            if (k >= Key.A && k <= Key.Z) return Godot.Key.A + (k - Key.A);
            if (k >= Key.Digit1 && k <= Key.Digit9) return Godot.Key.Key1 + (k - Key.Digit1);
            if (k == Key.Digit0) return Godot.Key.Key0;
            if (k >= Key.Numpad0 && k <= Key.Numpad9) return Godot.Key.Kp0 + (k - Key.Numpad0);
            if (k >= Key.F1 && k <= Key.F12) return Godot.Key.F1 + (k - Key.F1);
            switch (k)
            {
                case Key.Space: return Godot.Key.Space; case Key.Enter: return Godot.Key.Enter; case Key.Tab: return Godot.Key.Tab;
                case Key.Backquote: return Godot.Key.Quoteleft; case Key.Quote: return Godot.Key.Apostrophe;
                case Key.Semicolon: return Godot.Key.Semicolon; case Key.Comma: return Godot.Key.Comma;
                case Key.Period: return Godot.Key.Period; case Key.Slash: return Godot.Key.Slash;
                case Key.Backslash: return Godot.Key.Backslash; case Key.LeftBracket: return Godot.Key.Bracketleft;
                case Key.RightBracket: return Godot.Key.Bracketright; case Key.Minus: return Godot.Key.Minus; case Key.Equals: return Godot.Key.Equal;
                case Key.LeftShift: case Key.RightShift: return Godot.Key.Shift;
                case Key.LeftAlt: case Key.RightAlt: return Godot.Key.Alt;
                case Key.LeftCtrl: case Key.RightCtrl: return Godot.Key.Ctrl;
                case Key.LeftMeta: case Key.RightMeta: return Godot.Key.Meta;
                case Key.ContextMenu: return Godot.Key.Menu; case Key.Escape: return Godot.Key.Escape;
                case Key.LeftArrow: return Godot.Key.Left; case Key.RightArrow: return Godot.Key.Right;
                case Key.UpArrow: return Godot.Key.Up; case Key.DownArrow: return Godot.Key.Down;
                case Key.Backspace: return Godot.Key.Backspace; case Key.PageDown: return Godot.Key.Pagedown; case Key.PageUp: return Godot.Key.Pageup;
                case Key.Home: return Godot.Key.Home; case Key.End: return Godot.Key.End; case Key.Insert: return Godot.Key.Insert; case Key.Delete: return Godot.Key.Delete;
                case Key.CapsLock: return Godot.Key.Capslock; case Key.NumLock: return Godot.Key.Numlock; case Key.PrintScreen: return Godot.Key.Print;
                case Key.ScrollLock: return Godot.Key.Scrolllock; case Key.Pause: return Godot.Key.Pause;
                case Key.NumpadEnter: return Godot.Key.KpEnter; case Key.NumpadDivide: return Godot.Key.KpDivide;
                case Key.NumpadMultiply: return Godot.Key.KpMultiply; case Key.NumpadPlus: return Godot.Key.KpAdd;
                case Key.NumpadMinus: return Godot.Key.KpSubtract; case Key.NumpadPeriod: return Godot.Key.KpPeriod;
                default: return Godot.Key.None;
            }
        }

        public KeyControl this[Key key]
        {
            get
            {
                if (!keys.TryGetValue(key, out var c))
                {
                    var gk = ToGodot(key);
                    c = new KeyControl { keyCode = key, name = key.ToString(), displayName = key.ToString(), path = "/Keyboard/" + key.ToString().ToLowerInvariant(), device = this, parent = this };
                    c.source = () => gk != Godot.Key.None && Godot.Input.IsKeyPressed(gk) ? 1f : 0f;
                    keys[key] = c;
                }
                return c;
            }
        }

        public ButtonControl anyKey { get; } = new ButtonControl { name = "anyKey", source = () => Input.anyKey ? 1f : 0f };
        public KeyControl spaceKey => this[Key.Space];
        public KeyControl enterKey => this[Key.Enter];
        public KeyControl tabKey => this[Key.Tab];
        public KeyControl escapeKey => this[Key.Escape];
        public KeyControl backspaceKey => this[Key.Backspace];
        public KeyControl deleteKey => this[Key.Delete];
        public KeyControl leftArrowKey => this[Key.LeftArrow];
        public KeyControl rightArrowKey => this[Key.RightArrow];
        public KeyControl upArrowKey => this[Key.UpArrow];
        public KeyControl downArrowKey => this[Key.DownArrow];
        public KeyControl leftShiftKey => this[Key.LeftShift];
        public KeyControl rightShiftKey => this[Key.RightShift];
        public KeyControl leftCtrlKey => this[Key.LeftCtrl];
        public KeyControl rightCtrlKey => this[Key.RightCtrl];
        public KeyControl leftAltKey => this[Key.LeftAlt];
        public KeyControl rightAltKey => this[Key.RightAlt];
        public KeyControl aKey => this[Key.A];
        public KeyControl dKey => this[Key.D];
        public KeyControl sKey => this[Key.S];
        public KeyControl wKey => this[Key.W];
        public KeyControl eKey => this[Key.E];
        public KeyControl fKey => this[Key.F];
        public KeyControl qKey => this[Key.Q];
        public KeyControl rKey => this[Key.R];
        public KeyControl pKey => this[Key.P];
        public KeyControl mKey => this[Key.M];
        public KeyControl f1Key => this[Key.F1];
        public KeyControl f11Key => this[Key.F11];
        public KeyControl numpadEnterKey => this[Key.NumpadEnter];
        public KeyControl digit1Key => this[Key.Digit1];
        public KeyControl digit2Key => this[Key.Digit2];
        public KeyControl digit3Key => this[Key.Digit3];
        public KeyControl digit4Key => this[Key.Digit4];
        public KeyControl digit5Key => this[Key.Digit5];
        public KeyControl shiftKey => this[Key.LeftShift];
        public KeyControl ctrlKey => this[Key.LeftCtrl];
        public KeyControl altKey => this[Key.LeftAlt];
        public event Action<char> onTextInput { add { } remove { } }
    }

    public class Pointer : InputDevice
    {
        public Vector2Control position { get; protected set; }
        public Vector2Control delta { get; protected set; }
        public ButtonControl press { get; protected set; }
    }

    public class Mouse : Pointer
    {
        static Mouse cur;
        public static Mouse current => cur ?? (cur = new Mouse());
        public ButtonControl leftButton { get; }
        public ButtonControl rightButton { get; }
        public ButtonControl middleButton { get; }
        public Vector2Control scroll { get; }
        Vector2 lastPos, frameDelta;
        int lastFrame = -1;

        Mouse()
        {
            name = "Mouse"; displayName = "Mouse"; path = "/Mouse"; layout = "Mouse"; added = true;
            leftButton = new ButtonControl { name = "leftButton", source = () => Input.GetMouseButton(0) ? 1f : 0f };
            rightButton = new ButtonControl { name = "rightButton", source = () => Input.GetMouseButton(1) ? 1f : 0f };
            middleButton = new ButtonControl { name = "middleButton", source = () => Input.GetMouseButton(2) ? 1f : 0f };
            press = leftButton;
            position = new Vector2Control { name = "position", source = () => { var p = Input.mousePosition; return new Vector2(p.x, p.y); } };
            delta = new Vector2Control { name = "delta", source = () => { var d = Input.mousePosition; var p = new Vector2(d.x, d.y); if (Time.frameCount != lastFrame) { frameDelta = p - lastPos; lastPos = p; lastFrame = Time.frameCount; } return frameDelta; } };
            scroll = new Vector2Control { name = "scroll", source = () => Input.mouseScrollDelta };
        }
    }

    public static class InputControlPath
    {
        public static string ToHumanReadableString(string path)
        {
            if (string.IsNullOrEmpty(path)) return "";
            var parts = path.Split('/');
            var last = parts[parts.Length - 1].Trim('<', '>');
            return last.Length == 0 ? path : char.ToUpperInvariant(last[0]) + last.Substring(1);
        }
        public static string ToHumanReadableString(string path, object options, InputControl control = null) => ToHumanReadableString(path);
        public static bool Matches(string expected, InputControl control) => control != null && string.Equals(expected, control.path, StringComparison.OrdinalIgnoreCase);
        public static string Combine(InputControl parent, string path) => (parent?.path ?? "") + "/" + path;
    }
}
