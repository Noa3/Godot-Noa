using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;

namespace UnityEngine
{
    public struct Rect
    {
        public float x, y, width, height;
        public Rect(float x, float y, float width, float height) { this.x = x; this.y = y; this.width = width; this.height = height; }
        public static Rect MinMaxRect(float xmin, float ymin, float xmax, float ymax) => new Rect(xmin, ymin, xmax - xmin, ymax - ymin);
        public bool Overlaps(Rect o) => o.xMax > xMin && o.xMin < xMax && o.yMax > yMin && o.yMin < yMax;
        public void Set(float x, float y, float width, float height) { this.x = x; this.y = y; this.width = width; this.height = height; }
        public Vector2 size => new Vector2(width, height);
        public Vector2 position => new Vector2(x, y);
        public Vector2 center => new Vector2(x + width / 2f, y + height / 2f);
        public Vector2 min => new Vector2(x, y);
        public Vector2 max => new Vector2(x + width, y + height);
        public float xMin { get => x; set { float r = xMax; x = value; width = r - value; } }
        public float yMin { get => y; set { float b = yMax; y = value; height = b - value; } }
        public float xMax { get => x + width; set => width = value - x; }
        public float yMax { get => y + height; set => height = value - y; }
        public bool Contains(Vector2 p) => p.x >= x && p.x < x + width && p.y >= y && p.y < y + height;
    }

    // The Control of a uGUI object. Values follow Unity's rules (y up); Godot stores anchors and offsets with y down.
    public partial class RectTransform : Transform
    {
        Godot.Control detached;
        Godot.Control C => gameObject.node as Godot.Control ?? (detached ??= new Godot.Control());
        Vector2 Pivot01 => new Vector2(C.PivotOffsetRatio.X, 1f - C.PivotOffsetRatio.Y);

        public Vector2 anchorMin
        {
            get => new Vector2(C.AnchorLeft, 1f - C.AnchorBottom);
            set { C.SetAnchor(Godot.Side.Left, value.x, true); C.SetAnchor(Godot.Side.Bottom, 1f - value.y, true); }
        }
        public Vector2 anchorMax
        {
            get => new Vector2(C.AnchorRight, 1f - C.AnchorTop);
            set { C.SetAnchor(Godot.Side.Right, value.x, true); C.SetAnchor(Godot.Side.Top, 1f - value.y, true); }
        }
        public Vector2 offsetMin
        {
            get => new Vector2(C.OffsetLeft, -C.OffsetBottom);
            set { C.OffsetLeft = value.x; C.OffsetBottom = -value.y; }
        }
        public Vector2 offsetMax
        {
            get => new Vector2(C.OffsetRight, -C.OffsetTop);
            set { C.OffsetRight = value.x; C.OffsetTop = -value.y; }
        }
        public Vector2 pivot
        {
            get => Pivot01;
            set { C.PivotOffsetRatio = new Godot.Vector2(value.x, 1f - value.y); }
        }
        public Vector2 sizeDelta
        {
            get => offsetMax - offsetMin;
            set { var ap = anchoredPosition; var p = Pivot01; offsetMin = ap - Vector2.Scale(value, p); offsetMax = ap + Vector2.Scale(value, Vector2.one - p); }
        }
        public Vector2 anchoredPosition
        {
            get => offsetMin + Vector2.Scale(sizeDelta, Pivot01);
            set { var d = value - anchoredPosition; offsetMin += d; offsetMax += d; }
        }
        public Rect rect => new Rect(-Pivot01.x * C.Size.X, -Pivot01.y * C.Size.Y, C.Size.X, C.Size.Y);
        public enum Axis { Horizontal, Vertical }
        public void SetSizeWithCurrentAnchors(Axis axis, float size)
        {
            var current = axis == Axis.Horizontal ? C.Size.X : C.Size.Y;
            var sd = sizeDelta;
            if (axis == Axis.Horizontal) sd.x += size - current; else sd.y += size - current;
            sizeDelta = sd;
        }

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(RectTransform), go => go.node is Godot.Control ? new RectTransform() : null);
    }

    public enum RenderMode { ScreenSpaceOverlay, ScreenSpaceCamera, WorldSpace }

    public partial class Canvas : Component
    {
        Godot.CanvasLayer L => gameObject.node as Godot.CanvasLayer;
        public bool enabled { get => L?.Visible ?? false; set { if (L != null) L.Visible = value; } }
        public int sortingOrder { get => L?.Layer ?? 0; set { if (L != null) L.Layer = value; } }
        public RenderMode renderMode { get; set; }
        public float scaleFactor { get; set; } = 1f;
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(Canvas), go => go.node is Godot.CanvasLayer ? new Canvas() : null);
    }

    public class CanvasGroup : Component
    {
        Godot.Control C => gameObject.node as Godot.Control;
        public float alpha { get => C?.Modulate.A ?? 1f; set { if (C != null) { var m = C.Modulate; m.A = value; C.Modulate = m; } } }
        public bool interactable { get; set; } = true;
        public bool blocksRaycasts
        {
            get => C != null && C.MouseFilter != Godot.Control.MouseFilterEnum.Ignore;
            set { if (C != null) C.MouseFilter = value ? Godot.Control.MouseFilterEnum.Stop : Godot.Control.MouseFilterEnum.Ignore; }
        }
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(CanvasGroup), go => go.node is Godot.Control ? new CanvasGroup() : null);
    }
}

namespace UnityEngine.Events
{
    public delegate void UnityAction();
    public delegate void UnityAction<T0>(T0 a);

    public class UnityEvent
    {
        readonly List<UnityAction> listeners = new List<UnityAction>();
        internal Action persistent;
        public void AddListener(UnityAction call) { listeners.Add(call); }
        public void RemoveListener(UnityAction call) { listeners.Remove(call); }
        public void RemoveAllListeners() { listeners.Clear(); }
        public int GetPersistentEventCount() => 0;
        public void Invoke() { persistent?.Invoke(); foreach (var l in listeners.ToArray()) l(); }
    }

    public class UnityEvent<T0>
    {
        readonly List<UnityAction<T0>> listeners = new List<UnityAction<T0>>();
        internal Action<T0> persistent;
        public void AddListener(UnityAction<T0> call) { listeners.Add(call); }
        public void RemoveListener(UnityAction<T0> call) { listeners.Remove(call); }
        public void RemoveAllListeners() { listeners.Clear(); }
        public void Invoke(T0 a) { persistent?.Invoke(a); foreach (var l in listeners.ToArray()) l(a); }
    }

    public delegate void UnityAction<T0, T1>(T0 a, T1 b);
    public delegate void UnityAction<T0, T1, T2>(T0 a, T1 b, T2 c);
    public delegate void UnityAction<T0, T1, T2, T3>(T0 a, T1 b, T2 c, T3 d);

    public class UnityEvent<T0, T1>
    {
        readonly List<UnityAction<T0, T1>> listeners = new List<UnityAction<T0, T1>>();
        public void AddListener(UnityAction<T0, T1> call) { listeners.Add(call); }
        public void RemoveListener(UnityAction<T0, T1> call) { listeners.Remove(call); }
        public void RemoveAllListeners() { listeners.Clear(); }
        public void Invoke(T0 a, T1 b) { foreach (var l in listeners.ToArray()) l(a, b); }
    }

    public class UnityEvent<T0, T1, T2>
    {
        readonly List<UnityAction<T0, T1, T2>> listeners = new List<UnityAction<T0, T1, T2>>();
        public void AddListener(UnityAction<T0, T1, T2> call) { listeners.Add(call); }
        public void RemoveListener(UnityAction<T0, T1, T2> call) { listeners.Remove(call); }
        public void RemoveAllListeners() { listeners.Clear(); }
        public void Invoke(T0 a, T1 b, T2 c) { foreach (var l in listeners.ToArray()) l(a, b, c); }
    }

    public class UnityEvent<T0, T1, T2, T3>
    {
        readonly List<UnityAction<T0, T1, T2, T3>> listeners = new List<UnityAction<T0, T1, T2, T3>>();
        public void AddListener(UnityAction<T0, T1, T2, T3> call) { listeners.Add(call); }
        public void RemoveListener(UnityAction<T0, T1, T2, T3> call) { listeners.Remove(call); }
        public void RemoveAllListeners() { listeners.Clear(); }
        public void Invoke(T0 a, T1 b, T2 c, T3 d) { foreach (var l in listeners.ToArray()) l(a, b, c, d); }
    }
}

namespace UnityEngine.EventSystems
{
    public class PointerEventData : BaseEventData
    {
        public PointerEventData() { }
        public PointerEventData(EventSystem eventSystem) { }
        public enum InputButton { Left, Right, Middle }
        public Vector2 position { get; internal set; }
        public InputButton button { get; internal set; }
        public int clickCount { get; internal set; }
        public GameObject pointerEnter { get; internal set; }
        public GameObject pointerDrag { get; internal set; }
        public GameObject pointerPress { get; internal set; }
        public Vector2 delta { get; internal set; }
        public Vector2 pressPosition { get; internal set; }
        public Vector2 scrollDelta { get; internal set; }
        public bool dragging { get; internal set; }
        public int pointerId { get; internal set; }
        public bool IsPointerMoving() => delta.sqrMagnitude > 0f;
    }
    public interface IPointerClickHandler : IEventSystemHandler { void OnPointerClick(PointerEventData eventData); }
    public interface IPointerDownHandler : IEventSystemHandler { void OnPointerDown(PointerEventData eventData); }
    public interface IPointerUpHandler : IEventSystemHandler { void OnPointerUp(PointerEventData eventData); }
    public interface IPointerEnterHandler : IEventSystemHandler { void OnPointerEnter(PointerEventData eventData); }
    public interface IPointerExitHandler : IEventSystemHandler { void OnPointerExit(PointerEventData eventData); }

    public partial class EventSystem : MonoBehaviour
    {
        static readonly EventSystem instance = new EventSystem();
        public static EventSystem current => instance;
        public bool IsPointerOverGameObject()
        {
            var vp = UnityRuntime.Tree?.Root;
            var hovered = vp?.GuiGetHoveredControl();
            return hovered != null && hovered.MouseFilter == Godot.Control.MouseFilterEnum.Stop;
        }
        public GameObject currentSelectedGameObject => null;
        public void SetSelectedGameObject(GameObject go) { }
    }
}

namespace UnityEngine.UI
{
    using UnityEngine.Events;
    using UnityEngine.EventSystems;

    // Base of Image, Text, ...: a Control that draws.
    public abstract class Graphic : Behaviour
    {
        protected Godot.Control C => gameObject.node as Godot.Control;
        public virtual Color color { get; set; } = Color.white;
        public virtual Material material { get => C?.Material != null ? new Material { native = C.Material, name = C.Material.ResourceName } : null; set { if (C != null) C.Material = value?.native; } }
        public virtual Material materialForRendering => material;
        public bool raycastTarget
        {
            get => C != null && C.MouseFilter == Godot.Control.MouseFilterEnum.Stop;
            set { if (C != null) C.MouseFilter = value ? Godot.Control.MouseFilterEnum.Stop : Godot.Control.MouseFilterEnum.Ignore; }
        }
        public RectTransform rectTransform => gameObject.RectTransformOrDetached();
        protected static Godot.Color G(Color c) => new Godot.Color(c.r, c.g, c.b, c.a);
        protected static Color U(Godot.Color c) => new Color(c.R, c.G, c.B, c.A);
    }

    public class Image : Graphic
    {
        public enum Type { Simple, Sliced, Tiled, Filled }
        public enum FillMethod { Horizontal, Vertical, Radial90, Radial180, Radial360 }
        float fill = 1f;
        public override Color color
        {
            get => C is Godot.ColorRect cr ? U(cr.Color) : (C != null ? U(C.SelfModulate) : Color.white);
            set
            {
                if (C is Godot.ColorRect cr) cr.Color = G(value);
                else if (C is Godot.Button) { foreach (var s in new[] { "normal", "hover", "pressed", "hover_pressed", "disabled" }) Tint(C.GetThemeStylebox(s), value); }
                else if (C != null) C.SelfModulate = G(value);
            }
        }
        static void Tint(Godot.StyleBox sb, Color c) { if (sb is Godot.StyleBoxFlat f) f.BgColor = G(c); else if (sb is Godot.StyleBoxTexture t) t.ModulateColor = G(c); }
        public Sprite sprite
        {
            get => (C as Godot.TextureRect)?.Texture != null ? new Sprite { native = ((Godot.TextureRect)C).Texture } : (C as Godot.NinePatchRect)?.Texture != null ? new Sprite { native = ((Godot.NinePatchRect)C).Texture } : null;
            set
            {
                if (C is Godot.TextureRect tr) tr.Texture = value?.native;
                else if (C is Godot.NinePatchRect np) np.Texture = value?.native;
            }
        }
        public Type type { get; set; }
        public bool preserveAspect
        {
            get => (C as Godot.TextureRect)?.StretchMode == Godot.TextureRect.StretchModeEnum.KeepAspectCentered;
            set { if (C is Godot.TextureRect tr) tr.StretchMode = value ? Godot.TextureRect.StretchModeEnum.KeepAspectCentered : Godot.TextureRect.StretchModeEnum.Scale; }
        }
        public FillMethod fillMethod { get; set; }
        public int fillOrigin { get; set; }
        public float fillAmount
        {
            get => fill;
            set { fill = Mathf.Clamp01(value); if (C?.Material is Godot.ShaderMaterial sm) sm.SetShaderParameter("fill", fill); }
        }
    }

    public class RawImage : Graphic
    {
        public override Color color { get => C != null ? U(C.SelfModulate) : Color.white; set { if (C != null) C.SelfModulate = G(value); } }
        public Texture texture
        {
            get => (C as Godot.TextureRect)?.Texture != null ? new Texture2D { native = ((Godot.TextureRect)C).Texture } : null;
            set
            {
                if (C is Godot.TextureRect tr)
                {
                    if (value is RenderTexture rt) rt.Show(tr); else tr.Texture = value?.native;
                }
            }
        }
    }


    // Text and TextMeshPro share what scripts use most: text, color, font size, alignment.
    public abstract class TextBase : Graphic
    {
        public string text
        {
            get => C is Godot.Label l ? l.Text : (C as Godot.RichTextLabel)?.Text ?? "";
            set
            {
                if (UnityTrace.Text) UnityTrace.TextSet(this, value, C?.GetClass() ?? "no node");
                if (C is Godot.Label l) l.Text = value; else if (C is Godot.RichTextLabel r) r.Text = UnityUI.RichText(value);
            }
        }
        public int fontSizeInt
        {
            get => C is Godot.Label l ? l.GetThemeFontSize("font_size") : (C as Godot.RichTextLabel)?.GetThemeFontSize("normal_font_size") ?? 14;
            set { if (C is Godot.Label l) l.AddThemeFontSizeOverride("font_size", value); else if (C is Godot.RichTextLabel r) r.AddThemeFontSizeOverride("normal_font_size", value); }
        }
        public override Color color
        {
            get => C is Godot.Label l ? U(l.GetThemeColor("font_color")) : (C is Godot.RichTextLabel r ? U(r.GetThemeColor("default_color")) : Color.white);
            set { if (C is Godot.Label l) l.AddThemeColorOverride("font_color", G(value)); else if (C is Godot.RichTextLabel r) r.AddThemeColorOverride("default_color", G(value)); }
        }
        protected void SetAlignment(int h, int v)
        {
            var ha = h == 1 ? Godot.HorizontalAlignment.Center : h == 2 ? Godot.HorizontalAlignment.Right : h == 3 ? Godot.HorizontalAlignment.Fill : Godot.HorizontalAlignment.Left;
            var va = v == 1 ? Godot.VerticalAlignment.Center : v == 2 ? Godot.VerticalAlignment.Bottom : Godot.VerticalAlignment.Top;
            if (C is Godot.Label l) { l.HorizontalAlignment = ha; l.VerticalAlignment = va; }
            else if (C is Godot.RichTextLabel r) { r.HorizontalAlignment = ha; r.VerticalAlignment = va; }
        }
        public bool wordWrap
        {
            get => C is Godot.Label l ? l.AutowrapMode != Godot.TextServer.AutowrapMode.Off : (C as Godot.RichTextLabel)?.AutowrapMode != Godot.TextServer.AutowrapMode.Off;
            set
            {
                var m = value ? Godot.TextServer.AutowrapMode.WordSmart : Godot.TextServer.AutowrapMode.Off;
                if (C is Godot.Label l) l.AutowrapMode = m; else if (C is Godot.RichTextLabel r) r.AutowrapMode = m;
            }
        }
    }

    public class Text : TextBase
    {
        public int fontSize { get => fontSizeInt; set => fontSizeInt = value; }
        public TextAnchor alignment { set => SetAlignment((int)value % 3, (int)value / 3); }
        public bool supportRichText { get; set; } = true;
    }

    public class Selectable : Behaviour
    {
        protected Godot.Control C => gameObject.node as Godot.Control;
        public bool interactable
        {
            get => !(C is Godot.BaseButton b && b.Disabled) && !(C is Godot.Slider sl && !sl.Editable) && !(C is Godot.LineEdit le && !le.Editable);
            set
            {
                if (C is Godot.BaseButton b) b.Disabled = !value;
                else if (C is Godot.Slider sl) sl.Editable = value;
                else if (C is Godot.LineEdit le) le.Editable = value;
            }
        }
        public Graphic targetGraphic => gameObject.GetComponent<Image>();
    }

    public class Button : Selectable
    {
        public class ButtonClickedEvent : UnityEvent { }
        public ButtonClickedEvent onClick { get; } = new ButtonClickedEvent();
        internal void Click() => onClick.Invoke();
    }

    public class Toggle : Selectable
    {
        public class ToggleEvent : UnityEvent<bool> { }
        public ToggleEvent onValueChanged { get; } = new ToggleEvent();
        Godot.Button B => (Godot.Button)C;
        public bool isOn
        {
            get => B.ButtonPressed;
            set { if (B.ButtonPressed == value) return; B.ButtonPressed = value; }
        }
        public void SetIsOnWithoutNotify(bool v) { B.SetPressedNoSignal(v); UnityUI.UpdateToggleGraphic(B); }
    }

    public class Slider : Selectable
    {
        public class SliderEvent : UnityEvent<float> { }
        public SliderEvent onValueChanged { get; } = new SliderEvent();
        Godot.Range R => (Godot.Range)C;
        public float value { get => (float)R.Value; set { R.Value = value; } }
        public void SetValueWithoutNotify(float v) { R.SetValueNoSignal(v); UnityUI.UpdateSliderGraphics(R); }
        public float minValue { get => (float)R.MinValue; set { R.MinValue = value; UnityUI.UpdateSliderGraphics(R); } }
        public float maxValue { get => (float)R.MaxValue; set { R.MaxValue = value; UnityUI.UpdateSliderGraphics(R); } }
        public bool wholeNumbers { get => R.Step >= 1.0; set => R.Step = value ? 1.0 : 0.0; }
        public float normalizedValue
        {
            get => maxValue > minValue ? (value - minValue) / (maxValue - minValue) : 0f;
            set => this.value = Mathf.Lerp(minValue, maxValue, value);
        }
    }

    public class InputField : Selectable
    {
        public class SubmitEvent : UnityEvent<string> { }
        public class OnChangeEvent : UnityEvent<string> { }
        public OnChangeEvent onValueChanged { get; } = new OnChangeEvent();
        public SubmitEvent onEndEdit { get; } = new SubmitEvent();
        Godot.LineEdit L => (Godot.LineEdit)C;
        public string text { get => L.Text; set => L.Text = value; }
        public int characterLimit { get => L.MaxLength; set => L.MaxLength = value; }
        public void ActivateInputField() { L.GrabFocus(); }
        public void DeactivateInputField() { L.ReleaseFocus(); }
    }

    public class Mask : Behaviour { }
    public class CanvasScaler : Behaviour { }
    public partial class GraphicRaycaster : Behaviour { }
}

namespace TMPro
{
    using UnityEngine;
    using UnityEngine.UI;

    public enum TextAlignmentOptions { TopLeft = 257, Top = 258, TopRight = 260, TopJustified = 264, Left = 513, Center = 514, Right = 516, Justified = 520, BottomLeft = 1025, Bottom = 1026, BottomRight = 1028 }

    public class TMP_Text : TextBase
    {
        public float fontSize { get => fontSizeInt; set => fontSizeInt = (int)value; }
        public TMPro.TextWrappingModes textWrappingMode { get => wordWrap ? TMPro.TextWrappingModes.Normal : TMPro.TextWrappingModes.NoWrap; set => wordWrap = value == TMPro.TextWrappingModes.Normal || value == TMPro.TextWrappingModes.PreserveWhitespace; }
        public TMPro.TextOverflowModes overflowMode { get; set; }
        public TMPro.TMP_FontAsset font { get; set; }
        public bool enableWordWrapping { get => wordWrap; set => wordWrap = value; }
        public TextAlignmentOptions alignment
        {
            set
            {
                int v = (int)value;
                int h = (v & 2) != 0 ? 1 : (v & 4) != 0 ? 2 : (v & 8) != 0 ? 3 : 0;
                int vv = (v & 512) != 0 ? 1 : (v & 1024) != 0 ? 2 : 0;
                SetAlignment(h, vv);
            }
        }
        public FontStyles fontStyle { get; set; }
        public void SetText(string s) { text = s; }
        public void SetText(string s, float a) { text = string.Format(s.Replace("{0}", a.ToString())); }
        public void SetText(string s, float a, float b) { text = string.Format(s.Replace("{0}", a.ToString()).Replace("{1}", b.ToString())); }
        public void SetText(System.Text.StringBuilder sb) { text = sb?.ToString() ?? ""; }
        public void SetText(System.Text.StringBuilder sb, int start, int length) { text = sb == null ? "" : sb.ToString(start, length); }
        public void SetCharArray(char[] chars) { text = chars == null ? "" : new string(chars); }
        public void SetCharArray(char[] chars, int start, int length) { text = chars == null ? "" : new string(chars, start, length); }
        public bool richText { get; set; } = true;
        public bool enableAutoSizing { get; set; }
        public float fontSizeMin { get; set; } = 18f;
        public float fontSizeMax { get; set; } = 72f;
        public bool autoSizeTextContainer { get; set; }
        public float characterSpacing { get; set; }
        public float lineSpacing { get; set; }
        public float wordSpacing { get; set; }
        public float paragraphSpacing { get; set; }
        public bool parseCtrlCharacters { get; set; } = true;
        public bool isTextTruncated => false;
        public bool havePropertiesChanged { get; set; }
        public bool isTextOverflowing => false;
        public bool raycastTarget { get; set; } = true;
        public Vector4 margin { get; set; }
        public int maxVisibleLines { get; set; } = 99999;
        public int maxVisibleWords { get; set; } = 99999;
        // Typewriter effects reveal the text by raising this; -1 / a large number shows everything.
        int maxVisible = 99999;
        public int maxVisibleCharacters
        {
            get => maxVisible;
            set
            {
                if (UnityTrace.Text && value != maxVisible) UnityTrace.Log($"maxVisibleCharacters at {UnityTrace.PathOf(this)} = {value}");
                maxVisible = value;
                int shown = value >= 99999 || value < 0 ? -1 : value;
                if (C is Godot.Label l) l.VisibleCharacters = shown; else if (C is Godot.RichTextLabel r) r.VisibleCharacters = shown;
            }
        }
        public string GetParsedText() => System.Text.RegularExpressions.Regex.Replace(text ?? "", "<[^>]*>", "");
        public float preferredWidth => C?.GetCombinedMinimumSize().X ?? 0f;
        public float preferredHeight => C?.GetCombinedMinimumSize().Y ?? 0f;
        public void ForceMeshUpdate() { }
        public void ForceMeshUpdate(bool ignoreActiveState, bool forceTextReparsing = false) { }
        public void SetAllDirty() { }
        public void SetVerticesDirty() { }
        public void SetLayoutDirty() { }
        public void UpdateMeshPadding() { }
        public TMPro.TMP_TextInfo textInfo => new TMPro.TMP_TextInfo(GetParsedText());
        public TMPro.TMP_TextInfo GetTextInfo(string t) => new TMPro.TMP_TextInfo(System.Text.RegularExpressions.Regex.Replace(t ?? "", "<[^>]*>", ""));
    }
    public class TextMeshProUGUI : TMP_Text { }
    public class TextMeshPro : TMP_Text { }

    public class TMP_InputField : Selectable
    {
        public class OnChangeEvent : UnityEngine.Events.UnityEvent<string> { }
        public OnChangeEvent onValueChanged { get; } = new OnChangeEvent();
        public OnChangeEvent onEndEdit { get; } = new OnChangeEvent();
        Godot.LineEdit L => (Godot.LineEdit)C;
        public string text { get => L.Text; set => L.Text = value; }
        public int characterLimit { get => L.MaxLength; set => L.MaxLength = value; }
    }
}

namespace UnityEngine
{
    using UnityEngine.UI;

    // Wires the Godot Controls of imported uGUI objects to Unity's events: onClick, onValueChanged, pointer handlers.
    internal static class UnityUI
    {
        public static string RichText(string unity)
        {
            var t = unity.Replace("<b>", "[b]").Replace("</b>", "[/b]").Replace("<i>", "[i]").Replace("</i>", "[/i]")
                         .Replace("</color>", "[/color]").Replace("</size>", "[/font_size]").Replace("<color=", "[color=").Replace("<size=", "[font_size=");
            return System.Text.RegularExpressions.Regex.Replace(t, @"(\[(?:color|font_size)=[^>\]]*)>", "$1]");
        }

        // Registers the factories for the components that wrap a particular kind of Control.
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register()
        {
            GameObject.RegisterBuiltin(typeof(Image), go => go.node is Godot.ColorRect || go.node is Godot.TextureRect || go.node is Godot.NinePatchRect || (go.node is Godot.Button && go.node.HasMeta("unity_ui")) ? new Image() : null);
            GameObject.RegisterBuiltin(typeof(RawImage), go => go.node is Godot.TextureRect ? new RawImage() : null);
            GameObject.RegisterBuiltin(typeof(Text), go => go.node is Godot.Label || go.node is Godot.RichTextLabel ? new Text() : null);
            GameObject.RegisterBuiltin(typeof(TMPro.TMP_Text), go => go.node is Godot.Label || go.node is Godot.RichTextLabel ? new TMPro.TextMeshProUGUI() : null);
            GameObject.RegisterBuiltin(typeof(Selectable), go => go.node is Godot.BaseButton || go.node is Godot.Range || go.node is Godot.LineEdit || UnityScroll.Has(go.node, "Scrollbar") ? Wrapper(go) : null);
            GameObject.RegisterBuiltin(typeof(Button), go => go.node is Godot.Button b && !b.ToggleMode && !(b is Godot.OptionButton) ? new Button() : null);
            GameObject.RegisterBuiltin(typeof(Toggle), go => go.node is Godot.Button b && b.ToggleMode ? new Toggle() : null);
            GameObject.RegisterBuiltin(typeof(Slider), go => go.node is Godot.Range ? new Slider() : null);
            GameObject.RegisterBuiltin(typeof(InputField), go => go.node is Godot.LineEdit ? new InputField() : null);
            GameObject.RegisterBuiltin(typeof(TMPro.TMP_InputField), go => go.node is Godot.LineEdit ? new TMPro.TMP_InputField() : null);
        }

        static Component Wrapper(GameObject go) =>
            go.node is Godot.OptionButton ? go.GetComponent<Dropdown>()
            : go.node is Godot.Button b ? (b.ToggleMode ? (Component)go.GetComponent<Toggle>() : go.GetComponent<Button>())
            : go.node is Godot.Range ? go.GetComponent<Slider>() : go.node is Godot.LineEdit ? go.GetComponent<InputField>() : go.GetComponent<Scrollbar>();

        // Called for every node that enters the tree with the meta "unity_ui" or scripts on a Control.
        internal static void Wire(Godot.Node node)
        {
            if (node.HasMeta("_unity_ui_wired")) return;
            node.SetMeta("_unity_ui_wired", true);
            var ui = node.HasMeta("unity_ui") ? (Godot.Collections.Dictionary)node.GetMeta("unity_ui") : null;
            var go = GameObject.FromNode(node);
            if (go == null) return;
            if (node is Godot.Button button && ui != null && ui.ContainsKey("Button"))
            {
                var comp = go.GetComponent<Button>();
                var calls = Calls(ui["Button"].AsGodotDictionary());
                button.Pressed += () => { if (UnityScroll.DragPastThreshold()) return; Invoke(calls, node, null); comp.Click(); };
            }
            else if (node is Godot.Button toggleButton && ui != null && ui.ContainsKey("Toggle"))
            {
                var comp = go.GetComponent<Toggle>();
                var info = ui["Toggle"].AsGodotDictionary();
                var calls = Calls(info);
                UpdateToggleGraphic(toggleButton);
                toggleButton.Toggled += on => { if (UnityScroll.DragPastThreshold()) { toggleButton.SetPressedNoSignal(!on); return; } UpdateToggleGraphic(toggleButton); Invoke(calls, node, on); comp.onValueChanged.Invoke(on); };
            }
            else if (node is Godot.Range range && ui != null && ui.ContainsKey("Slider"))
            {
                var comp = go.GetComponent<Slider>();
                var calls = Calls(ui["Slider"].AsGodotDictionary());
                UpdateSliderGraphics(range);
                range.ValueChanged += v => { UpdateSliderGraphics(range); Invoke(calls, node, (float)v); comp.onValueChanged.Invoke((float)v); };
            }
            else if (node is Godot.LineEdit edit && ui != null && ui.ContainsKey("InputField"))
            {
                var calls = Calls(ui["InputField"].AsGodotDictionary());
                var a = go.GetComponent<InputField>();
                var b = go.GetComponent<TMPro.TMP_InputField>();
                edit.TextChanged += t => { Invoke(calls, node, t); a.onValueChanged.Invoke(t); b.onValueChanged.Invoke(t); };
                edit.TextSubmitted += t => { a.onEndEdit.Invoke(t); b.onEndEdit.Invoke(t); };
            }
            if (node is Godot.Control scrollNode && ui != null && (ui.ContainsKey("Scroll") || ui.ContainsKey("Scrollbar") || ui.ContainsKey("Dropdown"))) UnityScroll.Wire(scrollNode, go);
            if (node is Godot.Control layoutNode && ui != null && (ui.ContainsKey("Layout") || ui.ContainsKey("Fitter"))) UnityLayoutEngine.Register(layoutNode);
            if (node is Godot.CanvasLayer layer && node.HasMeta("unity_canvas_scaler")) WireScaler(layer);
        }

        static Godot.Collections.Array Calls(Godot.Collections.Dictionary info) => info.ContainsKey("calls") ? info["calls"].AsGodotArray() : new Godot.Collections.Array();

        // Persistent calls set in the Inspector: {target, method, mode, arguments}.
        internal static void Invoke(Godot.Collections.Array calls, Godot.Node node, object value)
        {
            foreach (var entry in calls)
            {
                try
                {
                    var call = entry.AsGodotDictionary();
                    var target = UnityScripts.ResolveReference(call["target"].AsGodotDictionary(), typeof(Object), node);
                    var method = (string)call["method"];
                    if (target == null || method == "") continue;
                    var args = call["arguments"].AsGodotDictionary();
                    int mode = (int)(long)call["mode"];
                    object arg = null;
                    switch (mode)
                    {
                        case 3: arg = (int)System.Convert.ToDouble(args.ContainsKey("m_IntArgument") ? args["m_IntArgument"].Obj : 0); break;
                        case 4: arg = System.Convert.ToSingle(args.ContainsKey("m_FloatArgument") ? args["m_FloatArgument"].Obj : 0); break;
                        case 5: arg = args.ContainsKey("m_StringArgument") ? args["m_StringArgument"].Obj?.ToString() ?? "" : ""; break;
                        case 6: arg = args.ContainsKey("m_BoolArgument") && System.Convert.ToDouble(args["m_BoolArgument"].Obj) != 0.0; break;
                    }
                    // Dynamic calls ("Dynamic float" in the Inspector) hand over the event's value.
                    if (mode == 0 && value != null) arg = value;
                    var targets = new List<object> { target };
                    if (target is GameObject tgo && !method.StartsWith("SetActive")) targets.AddRange(tgo.AllComponents());
                    foreach (var t in targets)
                    {
                        var m = t.GetType().GetMethods(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic)
                                 .FirstOrDefault(x => x.Name == method && x.GetParameters().Length == (mode == 1 || (mode == 0 && value == null) ? 0 : 1));
                        if (m == null) continue;
                        m.Invoke(t, m.GetParameters().Length == 0 ? null : new[] { System.Convert.ChangeType(arg, m.GetParameters()[0].ParameterType) });
                        break;
                    }
                }
                catch (Exception e) { Debug.LogError("UnityEvent call failed: " + (e.InnerException ?? e)); }
            }
        }

        static Godot.Node Resolve(Godot.Node from, string path) => string.IsNullOrEmpty(path) ? null : from.GetNodeOrNull(path);

        internal static void UpdateToggleGraphic(Godot.Button b)
        {
            if (!b.HasMeta("unity_ui")) return;
            var ui = (Godot.Collections.Dictionary)b.GetMeta("unity_ui");
            if (!ui.ContainsKey("Toggle")) return;
            var graphic = Resolve(b, (string)ui["Toggle"].AsGodotDictionary()["graphic"]);
            if (graphic is Godot.CanvasItem ci) ci.Visible = b.ButtonPressed;
        }

        // Unity moves the fill and the handle with the value (left to right and bottom to top; reversed directions are mirrored).
        internal static void UpdateSliderGraphics(Godot.Range r)
        {
            if (!r.HasMeta("unity_ui")) return;
            var ui = (Godot.Collections.Dictionary)r.GetMeta("unity_ui");
            if (!ui.ContainsKey("Slider")) return;
            var info = ui["Slider"].AsGodotDictionary();
            float n = r.MaxValue > r.MinValue ? (float)((r.Value - r.MinValue) / (r.MaxValue - r.MinValue)) : 0f;
            int dir = (int)(long)info["direction"];
            bool reversed = dir == 1 || dir == 3;
            bool vertical = dir >= 2;
            float lo = reversed ? 1f - n : 0f, hi = reversed ? 1f : n;
            if (Resolve(r, (string)info["fill_rect"]) is Godot.Control fill)
            {
                if (vertical) { fill.AnchorTop = 1f - hi; fill.AnchorBottom = 1f - lo; }
                else { fill.AnchorLeft = lo; fill.AnchorRight = hi; }
                fill.OffsetLeft = fill.OffsetRight = fill.OffsetTop = fill.OffsetBottom = 0; // Unity keeps the offsets of the fill rect.
            }
            if (Resolve(r, (string)info["handle_rect"]) is Godot.Control handle)
            {
                float p = reversed ? 1f - n : n;
                if (vertical) { handle.AnchorTop = handle.AnchorBottom = 1f - p; }
                else { handle.AnchorLeft = handle.AnchorRight = p; }
            }
        }

        // Unity's Canvas Scaler: the layer is scaled and its direct children get the rect of the scaled (virtual) screen.
        static void WireScaler(Godot.CanvasLayer layer)
        {
            if (!layer.IsInsideTree()) { layer.TreeEntered += () => WireScaler(layer); return; }
            if (layer.HasMeta("_unity_scaler_wired")) return;
            layer.SetMeta("_unity_scaler_wired", true);
            var s = (Godot.Collections.Dictionary)layer.GetMeta("unity_canvas_scaler");
            int mode = (int)(long)s["mode"];
            if (mode == 2) return; // Constant physical size: not converted.
            var reference = s["reference_resolution"].AsVector2();
            float match = System.Convert.ToSingle(s["match"].Obj), constant = System.Convert.ToSingle(s["scale_factor"].Obj);
            int matchMode = (int)(long)s["screen_match_mode"];
            void Apply()
            {
                var vp = layer.GetViewport();
                if (vp == null) return;
                var size = vp.GetVisibleRect().Size;
                // The visible rect already reflects a previous scale only through the layer, so use the window size.
                var window = layer.GetWindow();
                if (window != null) size = new Godot.Vector2(window.Size.X / window.ContentScaleFactor, window.Size.Y / window.ContentScaleFactor);
                float f = 1f;
                if (mode == 0) f = constant;
                else if (matchMode == 1) f = Math.Min(size.X / reference.X, size.Y / reference.Y);
                else if (matchMode == 2) f = Math.Max(size.X / reference.X, size.Y / reference.Y);
                else f = (float)Math.Pow(2.0, Mathf.Lerp((float)Math.Log(size.X / reference.X, 2.0), (float)Math.Log(size.Y / reference.Y, 2.0), match));
                if (f <= 0.0001f || float.IsNaN(f)) f = 1f;
                layer.Scale = new Godot.Vector2(f, f);
                layer.SetMeta("_unity_scaler_factor", f);
                var virtualSize = size / f;
                if (UnityTrace.Scaler) UnityTrace.Log($"canvas scaler {layer.GetPath()}: mode {mode}, reference {reference}, match {match}, matchMode {matchMode}, constant {constant}; window {size}, factor {f}, virtual canvas {virtualSize}, viewport {layer.GetViewport().GetVisibleRect().Size}, content scale {window?.ContentScaleFactor}");
                foreach (var child in layer.GetChildren())
                {
                    if (!(child is Godot.Control c)) continue;
                    if (!c.HasMeta("_unity_orig_rect"))
                        c.SetMeta("_unity_orig_rect", new Godot.Collections.Array { c.AnchorLeft, c.AnchorTop, c.AnchorRight, c.AnchorBottom, c.OffsetLeft, c.OffsetTop, c.OffsetRight, c.OffsetBottom });
                    var o = (Godot.Collections.Array)c.GetMeta("_unity_orig_rect");
                    float F(int i) => System.Convert.ToSingle(o[i].Obj);
                    float left = virtualSize.X * F(0) + F(4), top = virtualSize.Y * F(1) + F(5), right = virtualSize.X * F(2) + F(6), bottom = virtualSize.Y * F(3) + F(7);
                    c.AnchorLeft = c.AnchorTop = c.AnchorRight = c.AnchorBottom = 0;
                    c.OffsetLeft = left; c.OffsetTop = top; c.OffsetRight = right; c.OffsetBottom = bottom;
                }
            }
            Apply();
            layer.GetViewport().SizeChanged += Apply;
            layer.ChildEnteredTree += _ => Godot.Callable.From(Apply).CallDeferred();
        }

        // Called after the scripts of the nodes were created: only then it is known which pointer handlers an object has.
        internal static void WirePointerLate(Godot.Node node)
        {
            if (!(node is Godot.Control control) || node.HasMeta("_unity_ptr_wired")) return;
            var go = GameObject.FromNode(node);
            if (go == null) return;
            node.SetMeta("_unity_ptr_wired", true);
            WirePointer(control, go);
            if (IsInteractive(control) || HasPointerHandlers(go)) PassClicksUp(control);
        }

        static bool IsInteractive(Godot.Control c) => c is Godot.BaseButton || c is Godot.Range || c is Godot.ScrollContainer || c is Godot.LineEdit || c is Godot.TextEdit;

        static bool HasPointerHandlers(GameObject go)
        {
            bool Has<T>() => go.AllComponents().Any(c => c is T);
            return Has<EventSystems.IPointerClickHandler>() || Has<EventSystems.IPointerDownHandler>() || Has<EventSystems.IPointerUpHandler>() || Has<EventSystems.IPointerEnterHandler>() || Has<EventSystems.IPointerExitHandler>()
                  || Has<EventSystems.IBeginDragHandler>() || Has<EventSystems.IDragHandler>() || Has<EventSystems.IEndDragHandler>() || Has<EventSystems.IDropHandler>() || Has<EventSystems.IScrollHandler>()
                  || Has<EventSystems.ISelectHandler>() || Has<EventSystems.IDeselectHandler>() || Has<EventSystems.ISubmitHandler>();
        }

        // Unity gives a click to the nearest object with a click handler above the graphic that was hit. The graphics below a button
        // (an arrow overlay, a label's image) have Raycast Target on and would swallow the click in Godot: they pass it on to the
        // parent. Graphics without a handler above them keep blocking what lies behind them.
        internal static void PassClicksUp(Godot.Control root)
        {
            foreach (var child in root.GetChildren())
            {
                if (!(child is Godot.Control c)) continue;
                var cgo = GameObject.FromNode(c);
                if (IsInteractive(c) || (cgo != null && HasPointerHandlers(cgo))) continue; // Handles its own clicks.
                if (c.MouseFilter == Godot.Control.MouseFilterEnum.Stop) c.MouseFilter = Godot.Control.MouseFilterEnum.Pass;
                PassClicksUp(c);
            }
        }

        static void WirePointer(Godot.Control control, GameObject go)
        {
            bool Has<T>() => go.AllComponents().Any(c => c is T);
            if (!HasPointerHandlers(go)) return;
            if (control.MouseFilter == Godot.Control.MouseFilterEnum.Ignore) control.MouseFilter = Godot.Control.MouseFilterEnum.Stop;
            Vector2 ToUnityScreen(Godot.Vector2 p) => new Vector2(p.X, control.GetViewportRect().Size.Y - p.Y);
            EventSystems.PointerEventData Data(Godot.InputEventMouse e, int clicks = 1) => new EventSystems.PointerEventData
            {
                position = ToUnityScreen(e.GlobalPosition),
                button = e is Godot.InputEventMouseButton mb ? (mb.ButtonIndex == Godot.MouseButton.Right ? EventSystems.PointerEventData.InputButton.Right : mb.ButtonIndex == Godot.MouseButton.Middle ? EventSystems.PointerEventData.InputButton.Middle : EventSystems.PointerEventData.InputButton.Left) : EventSystems.PointerEventData.InputButton.Left,
                clickCount = clicks, pointerEnter = go,
            };
            void Each<T>(Action<T> a) { foreach (var c in go.AllComponents()) if (c is T t && (c as Behaviour)?.enabled != false) a(t); }
            // Drag state: Unity starts a drag after the pointer moved pixelDragThreshold (10) pixels with the button down.
            EventSystems.PointerEventData press = null;
            bool dragging = false;
            control.GuiInput += ev =>
            {
                if (ev is Godot.InputEventMouseButton mb && (mb.ButtonIndex == Godot.MouseButton.WheelUp || mb.ButtonIndex == Godot.MouseButton.WheelDown) && mb.Pressed)
                {
                    var sd = Data(mb); sd.scrollDelta = new Vector2(0f, mb.ButtonIndex == Godot.MouseButton.WheelUp ? 1f : -1f);
                    Each<EventSystems.IScrollHandler>(h => h.OnScroll(sd));
                }
                else if (ev is Godot.InputEventMouseButton mb2 && (mb2.ButtonIndex == Godot.MouseButton.Left || mb2.ButtonIndex == Godot.MouseButton.Right || mb2.ButtonIndex == Godot.MouseButton.Middle))
                {
                    var d = Data(mb2, mb2.DoubleClick ? 2 : 1);
                    if (mb2.Pressed)
                    {
                        d.pressPosition = d.position; d.pointerPress = go; press = d; dragging = false;
                        Each<EventSystems.IInitializePotentialDragHandler>(h => h.OnInitializePotentialDrag(d));
                        Each<EventSystems.IPointerDownHandler>(h => h.OnPointerDown(d));
                    }
                    else
                    {
                        Each<EventSystems.IPointerUpHandler>(h => h.OnPointerUp(d));
                        if (dragging)
                        {
                            d.dragging = true; d.pointerDrag = go; d.pressPosition = press?.pressPosition ?? d.position;
                            Each<EventSystems.IEndDragHandler>(h => h.OnEndDrag(d));
                            // The drop goes to whatever is under the pointer.
                            var under = control.GetViewport().Call("gui_get_hovered_control").Obj as Godot.Control;
                            var target = under != null ? GameObject.FromNode(under) : null;
                            if (target != null && target != go) foreach (var c in target.AllComponents()) if (c is EventSystems.IDropHandler dh) dh.OnDrop(d);
                        }
                        else Each<EventSystems.IPointerClickHandler>(h => h.OnPointerClick(d));
                        press = null; dragging = false;
                    }
                }
                else if (ev is Godot.InputEventMouseMotion mm && press != null)
                {
                    var d = Data(mm);
                    d.delta = new Vector2(mm.Relative.X, -mm.Relative.Y); d.pressPosition = press.pressPosition; d.pointerDrag = go; d.dragging = true;
                    if (!dragging && (d.position - press.pressPosition).magnitude >= 10f)
                    {
                        dragging = true;
                        Each<EventSystems.IBeginDragHandler>(h => h.OnBeginDrag(d));
                    }
                    if (dragging) Each<EventSystems.IDragHandler>(h => h.OnDrag(d));
                }
                else if (ev.IsActionPressed("ui_accept") && control.HasFocus())
                    Each<EventSystems.ISubmitHandler>(h => h.OnSubmit(new EventSystems.BaseEventData()));
            };
            control.MouseEntered += () => { var d = new EventSystems.PointerEventData { pointerEnter = go }; Each<EventSystems.IPointerEnterHandler>(h => h.OnPointerEnter(d)); };
            control.MouseExited += () => { var d = new EventSystems.PointerEventData { pointerEnter = go }; Each<EventSystems.IPointerExitHandler>(h => h.OnPointerExit(d)); };
            if (Has<EventSystems.ISelectHandler>() || Has<EventSystems.IDeselectHandler>() || Has<EventSystems.ISubmitHandler>())
            {
                if (control.FocusMode == Godot.Control.FocusModeEnum.None) control.FocusMode = Godot.Control.FocusModeEnum.All;
                control.FocusEntered += () => Each<EventSystems.ISelectHandler>(h => h.OnSelect(new EventSystems.BaseEventData()));
                control.FocusExited += () => Each<EventSystems.IDeselectHandler>(h => h.OnDeselect(new EventSystems.BaseEventData()));
            }
        }
    }
}
