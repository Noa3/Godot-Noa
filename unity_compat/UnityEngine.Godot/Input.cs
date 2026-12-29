using System;
using System.Collections.Generic;

namespace UnityEngine
{
    // Numeric values follow Unity's documented KeyCode enumeration so serialized KeyCode fields keep their meaning.
    public enum KeyCode
    {
        None = 0, Backspace = 8, Tab = 9, Return = 13, Escape = 27, Space = 32,
        Alpha0 = 48, Alpha1, Alpha2, Alpha3, Alpha4, Alpha5, Alpha6, Alpha7, Alpha8, Alpha9,
        A = 97, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        Delete = 127,
        UpArrow = 273, DownArrow = 274, RightArrow = 275, LeftArrow = 276,
        F1 = 282, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
        RightShift = 303, LeftShift = 304, RightControl = 305, LeftControl = 306, RightAlt = 307, LeftAlt = 308,
        Mouse0 = 323, Mouse1 = 324, Mouse2 = 325, Mouse3 = 326, Mouse4 = 327, Mouse5 = 328, Mouse6 = 329,
        Clear = 12, Pause = 19,
        Exclaim = 33, DoubleQuote = 34, Hash = 35, Dollar = 36, Percent = 37, Ampersand = 38, Quote = 39, LeftParen = 40, RightParen = 41,
        Asterisk = 42, Plus = 43, Comma = 44, Minus = 45, Period = 46, Slash = 47,
        Colon = 58, Semicolon = 59, Less = 60, Equals = 61, Greater = 62, Question = 63, At = 64,
        LeftBracket = 91, Backslash = 92, RightBracket = 93, Caret = 94, Underscore = 95, BackQuote = 96,
        LeftCurlyBracket = 123, Pipe = 124, RightCurlyBracket = 125, Tilde = 126,
        Keypad0 = 256, Keypad1, Keypad2, Keypad3, Keypad4, Keypad5, Keypad6, Keypad7, Keypad8, Keypad9,
        KeypadPeriod = 266, KeypadDivide = 267, KeypadMultiply = 268, KeypadMinus = 269, KeypadPlus = 270, KeypadEnter = 271, KeypadEquals = 272,
        Insert = 277, Home = 278, End = 279, PageUp = 280, PageDown = 281,
        F13 = 294, F14 = 295, F15 = 296,
        Numlock = 300, CapsLock = 301, ScrollLock = 302,
        RightMeta = 309, LeftMeta = 310, RightCommand = 309, LeftCommand = 310, LeftWindows = 311, RightWindows = 312, AltGr = 313,
        Help = 315, Print = 316, SysReq = 317, Break = 318, Menu = 319,
        JoystickButton0 = 330, JoystickButton1, JoystickButton2, JoystickButton3, JoystickButton4, JoystickButton5, JoystickButton6, JoystickButton7,
        JoystickButton8, JoystickButton9, JoystickButton10, JoystickButton11, JoystickButton12, JoystickButton13, JoystickButton14, JoystickButton15,
        JoystickButton16, JoystickButton17, JoystickButton18, JoystickButton19,
    }

    public static class Input
    {
        static readonly HashSet<KeyCode> down = new HashSet<KeyCode>(), prev = new HashSet<KeyCode>();
        static readonly bool[] mouse = new bool[3], mousePrev = new bool[3];
        static Vector3 lastMouse, mouseDelta;
        static float axisH, axisV;

        // The project's own axes and buttons come from the InputManager singleton (module input_system).
        // It is looked up by name and called dynamically, so this file also builds and runs without that module.
        static Godot.GodotObject manager;
        static bool managerLooked;
        static Godot.GodotObject Manager
        {
            get
            {
                if (!managerLooked)
                {
                    managerLooked = true;
                    if (Godot.Engine.HasSingleton("InputManager")) manager = Godot.Engine.GetSingleton("InputManager");
                }
                return manager;
            }
        }
        static bool Ask(string method, Godot.Variant arg, out bool result)
        {
            var m = Manager;
            result = false;
            if (m == null) return false;
            result = m.Call(method, arg).AsBool();
            return true;
        }

        public static Vector3 mousePosition
        {
            get { var p = UnityRuntime.Tree.Root.GetMousePosition(); var h = UnityRuntime.Tree.Root.Size.Y; return new Vector3(p.X, h - p.Y, 0); }
        }
        public static bool anyKey { get { if (Manager != null) return Manager.Call("is_any_key_pressed").AsBool(); foreach (var k in down) return true; return mouse[0] || mouse[1] || mouse[2]; } }

        // Called once per frame by the runtime driver before Update.
        internal static void InternalTick(float unscaledDelta)
        {
            prev.Clear(); foreach (var k in down) prev.Add(k);
            down.Clear();
            foreach (KeyCode k in Enum.GetValues(typeof(KeyCode)))
            {
                if (k == KeyCode.None || k >= KeyCode.Mouse0) continue;
                if (ToGodot(k, out var gk) && Godot.Input.IsKeyPressed(gk)) down.Add(k);
            }
            for (int i = 0; i < 3; i++) { mousePrev[i] = mouse[i]; mouse[i] = Godot.Input.IsMouseButtonPressed((Godot.MouseButton)(i == 0 ? 1 : i == 1 ? 2 : 3)); }
            var m = mousePosition; mouseDelta = m - lastMouse; lastMouse = m;
            axisH = Smooth(axisH, GetAxisRaw("Horizontal"), unscaledDelta);
            axisV = Smooth(axisV, GetAxisRaw("Vertical"), unscaledDelta);
        }
        static float Smooth(float cur, float target, float dt) => Mathf.MoveTowards(cur, target, 3f * dt * (target == 0f ? 3f : 1f) * (Mathf.Sign(cur) != Mathf.Sign(target) && target != 0f ? 2f : 1f));

        static bool KeyQuery(string method, KeyCode k, out bool result)
        {
            result = false;
            return ToGodot(k, out var gk) && Ask(method, (long)gk, out result);
        }
        public static bool GetKey(KeyCode k)
        {
            if (k >= KeyCode.Mouse0) return k <= KeyCode.Mouse6 ? GetMouseButton((int)k - 323) : GetKey("joystick button " + ((int)k - 330));
            return KeyQuery("get_key", k, out var r) ? r : down.Contains(k);
        }
        public static bool GetKeyDown(KeyCode k)
        {
            if (k >= KeyCode.Mouse0) return k <= KeyCode.Mouse6 ? GetMouseButtonDown((int)k - 323) : GetKeyDown("joystick button " + ((int)k - 330));
            return KeyQuery("get_key_down", k, out var r) ? r : down.Contains(k) && !prev.Contains(k);
        }
        public static bool GetKeyUp(KeyCode k)
        {
            if (k >= KeyCode.Mouse0) return k <= KeyCode.Mouse6 ? GetMouseButtonUp((int)k - 323) : GetKeyUp("joystick button " + ((int)k - 330));
            return KeyQuery("get_key_up", k, out var r) ? r : !down.Contains(k) && prev.Contains(k);
        }
        // Keys by name ("space", "left shift", "mouse 1", "joystick button 0"), as Unity documents for GetKey(string).
        public static bool GetKey(string name) => Ask("get_key_by_name", name, out var r) && r;
        public static bool GetKeyDown(string name) => Ask("get_key_down_by_name", name, out var r) && r;
        public static bool GetKeyUp(string name) => Ask("get_key_up_by_name", name, out var r) && r;
        public static bool anyKeyDown
        {
            get
            {
                var m = Manager;
                if (m != null) return m.Call("is_any_key_down").AsBool();
                foreach (var k in down) if (!prev.Contains(k)) return true;
                for (int i = 0; i < 3; i++) if (mouse[i] && !mousePrev[i]) return true;
                return false;
            }
        }
        public static Vector2 mouseScrollDelta
        {
            get { var m = Manager; if (m == null) return new Vector2(0, 0); var v = m.Call("get_mouse_scroll_delta").AsVector2(); return new Vector2(v.X, v.Y); }
        }
        public static string[] GetJoystickNames()
        {
            var m = Manager;
            return m == null ? new string[0] : m.Call("get_joystick_names").AsStringArray();
        }
        public static void ResetInputAxes() { axisH = 0f; axisV = 0f; }
        public static string inputString => "";
        public static int touchCount => 0;
        public static Touch[] touches => new Touch[0];
        public static Touch GetTouch(int index) => throw new System.IndexOutOfRangeException("Index out of bounds.");
        public static Gyroscope gyro { get; } = new Gyroscope();
        public static bool multiTouchEnabled { get; set; } = true;
        public static bool mousePresent => true;
        public static bool touchSupported => false;
        public static bool GetMouseButton(int b) => Ask("get_mouse_button", b, out var r) ? r : b >= 0 && b < 3 && mouse[b];
        public static bool GetMouseButtonDown(int b) => Ask("get_mouse_button_down", b, out var r) ? r : b >= 0 && b < 3 && mouse[b] && !mousePrev[b];
        public static bool GetMouseButtonUp(int b) => Ask("get_mouse_button_up", b, out var r) ? r : b >= 0 && b < 3 && !mouse[b] && mousePrev[b];

        // Default Unity input axes (Project Settings > Input Manager defaults).
        public static float GetAxisRaw(string axis)
        {
            var m = Manager;
            if (m != null && m.Call("has_axis", axis).AsBool()) return m.Call("get_axis_raw", axis).AsSingle();
            switch (axis)
            {
                case "Horizontal": return (GetKey(KeyCode.D) || GetKey(KeyCode.RightArrow) ? 1f : 0f) - (GetKey(KeyCode.A) || GetKey(KeyCode.LeftArrow) ? 1f : 0f);
                case "Vertical": return (GetKey(KeyCode.W) || GetKey(KeyCode.UpArrow) ? 1f : 0f) - (GetKey(KeyCode.S) || GetKey(KeyCode.DownArrow) ? 1f : 0f);
                case "Mouse X": return mouseDelta.x * 0.1f;
                case "Mouse Y": return mouseDelta.y * 0.1f;
                default: return GetButton(axis) ? 1f : 0f;
            }
        }
        public static float GetAxis(string axis)
        {
            var m = Manager;
            if (m != null && m.Call("has_axis", axis).AsBool()) return m.Call("get_axis", axis).AsSingle();
            return axis == "Horizontal" ? axisH : axis == "Vertical" ? axisV : GetAxisRaw(axis);
        }

        public static bool GetButton(string name) => Ask("get_button", name, out var r) ? r : Pressed(name, false, false);
        public static bool GetButtonDown(string name) => Ask("get_button_down", name, out var r) ? r : Pressed(name, true, false);
        public static bool GetButtonUp(string name) => Ask("get_button_up", name, out var r) ? r : Pressed(name, false, true);
        static bool Pressed(string name, bool onlyDown, bool onlyUp)
        {
            KeyCode a, b;
            switch (name)
            {
                case "Jump": a = KeyCode.Space; b = KeyCode.None; break;
                case "Fire1": a = KeyCode.LeftControl; b = KeyCode.Mouse0; break;
                case "Fire2": a = KeyCode.LeftAlt; b = KeyCode.Mouse1; break;
                case "Fire3": a = KeyCode.LeftShift; b = KeyCode.Mouse2; break;
                case "Submit": a = KeyCode.Return; b = KeyCode.None; break;
                case "Cancel": a = KeyCode.Escape; b = KeyCode.None; break;
                default: return false;
            }
            Func<KeyCode, bool> f = onlyDown ? (Func<KeyCode, bool>)GetKeyDown : onlyUp ? GetKeyUp : GetKey;
            return f(a) || (b != KeyCode.None && f(b));
        }

        static bool ToGodot(KeyCode k, out Godot.Key key)
        {
            key = Godot.Key.None;
            int v = (int)k;
            if (v >= 97 && v <= 122) { key = (Godot.Key)((int)Godot.Key.A + (v - 97)); return true; }
            if (v >= 48 && v <= 57) { key = (Godot.Key)((int)Godot.Key.Key0 + (v - 48)); return true; }
            if (v >= 282 && v <= 296) { key = (Godot.Key)((int)Godot.Key.F1 + (v - 282)); return true; }
            if (v >= 256 && v <= 265) { key = (Godot.Key)((int)Godot.Key.Kp0 + (v - 256)); return true; }
            switch (k)
            {
                case KeyCode.Backspace: key = Godot.Key.Backspace; return true;
                case KeyCode.Tab: key = Godot.Key.Tab; return true;
                case KeyCode.Return: key = Godot.Key.Enter; return true;
                case KeyCode.Escape: key = Godot.Key.Escape; return true;
                case KeyCode.Space: key = Godot.Key.Space; return true;
                case KeyCode.Delete: key = Godot.Key.Delete; return true;
                case KeyCode.BackQuote: key = Godot.Key.Quoteleft; return true;
                case KeyCode.Comma: key = Godot.Key.Comma; return true;
                case KeyCode.Period: key = Godot.Key.Period; return true;
                case KeyCode.Minus: key = Godot.Key.Minus; return true;
                case KeyCode.Equals: key = Godot.Key.Equal; return true;
                case KeyCode.Slash: key = Godot.Key.Slash; return true;
                case KeyCode.Backslash: key = Godot.Key.Backslash; return true;
                case KeyCode.Semicolon: key = Godot.Key.Semicolon; return true;
                case KeyCode.Quote: key = Godot.Key.Apostrophe; return true;
                case KeyCode.LeftBracket: key = Godot.Key.Bracketleft; return true;
                case KeyCode.RightBracket: key = Godot.Key.Bracketright; return true;
                case KeyCode.KeypadEnter: key = Godot.Key.KpEnter; return true;
                case KeyCode.KeypadPeriod: key = Godot.Key.KpPeriod; return true;
                case KeyCode.KeypadDivide: key = Godot.Key.KpDivide; return true;
                case KeyCode.KeypadMultiply: key = Godot.Key.KpMultiply; return true;
                case KeyCode.KeypadMinus: key = Godot.Key.KpSubtract; return true;
                case KeyCode.KeypadPlus: key = Godot.Key.KpAdd; return true;
                case KeyCode.Insert: key = Godot.Key.Insert; return true;
                case KeyCode.Home: key = Godot.Key.Home; return true;
                case KeyCode.End: key = Godot.Key.End; return true;
                case KeyCode.PageUp: key = Godot.Key.Pageup; return true;
                case KeyCode.PageDown: key = Godot.Key.Pagedown; return true;
                case KeyCode.CapsLock: key = Godot.Key.Capslock; return true;
                case KeyCode.Numlock: key = Godot.Key.Numlock; return true;
                case KeyCode.ScrollLock: key = Godot.Key.Scrolllock; return true;
                case KeyCode.Pause: key = Godot.Key.Pause; return true;
                case KeyCode.Menu: key = Godot.Key.Menu; return true;
                case KeyCode.UpArrow: key = Godot.Key.Up; return true;
                case KeyCode.DownArrow: key = Godot.Key.Down; return true;
                case KeyCode.LeftArrow: key = Godot.Key.Left; return true;
                case KeyCode.RightArrow: key = Godot.Key.Right; return true;
                case KeyCode.LeftShift: case KeyCode.RightShift: key = Godot.Key.Shift; return true;
                case KeyCode.LeftControl: case KeyCode.RightControl: key = Godot.Key.Ctrl; return true;
                case KeyCode.LeftAlt: case KeyCode.RightAlt: key = Godot.Key.Alt; return true;
            }
            return false;
        }
    }
}
