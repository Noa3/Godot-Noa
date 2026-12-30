using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;

namespace UnityEngine.UIElements
{
    public enum StyleKeyword { Undefined, Null, Auto, None, Initial }
    public enum LengthUnit { Pixel, Percent }
    public enum DisplayStyle { Flex, None }
    public enum Visibility { Visible, Hidden }
    public enum FlexDirection { Column, ColumnReverse, Row, RowReverse }
    public enum Wrap { NoWrap, Wrap, WrapReverse }
    public enum Align { Auto, FlexStart, Center, FlexEnd, Stretch }
    public enum Justify { FlexStart, Center, FlexEnd, SpaceBetween, SpaceAround, SpaceEvenly }
    public enum Position { Relative, Absolute }
    public enum WhiteSpace { Normal, NoWrap }
    public enum Overflow { Visible, Hidden }

    public struct Length
    {
        public float value;
        public LengthUnit unit;
        public bool isAuto;
        public Length(float value, LengthUnit unit = LengthUnit.Pixel) { this.value = value; this.unit = unit; isAuto = false; }
        public static Length Percent(float value) => new Length(value, LengthUnit.Percent);
        public static Length Auto() => new Length { isAuto = true };
        public static implicit operator Length(float v) => new Length(v);
        internal string ToUss() => isAuto ? "auto" : value.ToString("0.####", CultureInfo.InvariantCulture) + (unit == LengthUnit.Percent ? "%" : "px");
    }

    // The Style* structs hold either a value or a keyword. They convert implicitly from plain values, so
    // `element.style.width = 100;` and `element.style.display = DisplayStyle.None;` work as in Unity.
    public struct StyleLength
    {
        internal string uss;
        public StyleKeyword keyword => string.IsNullOrEmpty(uss) ? StyleKeyword.Null : uss == "auto" ? StyleKeyword.Auto : uss == "none" ? StyleKeyword.None : uss == "initial" ? StyleKeyword.Initial : StyleKeyword.Undefined;
        public Length value => InlineStyle.IsKeyword(uss) ? default : InlineStyle.ParseLength(uss);
        public override bool Equals(object o) => o is StyleLength other && other.uss == uss;
        public override int GetHashCode() => uss?.GetHashCode() ?? 0;
        public static bool operator ==(StyleLength a, StyleLength b) => a.uss == b.uss;
        public static bool operator !=(StyleLength a, StyleLength b) => a.uss != b.uss;
        public StyleLength(float v) { uss = new Length(v).ToUss(); }
        public StyleLength(Length v) { uss = v.ToUss(); }
        public StyleLength(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleLength(float v) => new StyleLength(v);
        public static implicit operator StyleLength(Length v) => new StyleLength(v);
        public static implicit operator StyleLength(StyleKeyword k) => new StyleLength(k);
    }

    public struct StyleFloat
    {
        internal string uss;
        public StyleKeyword keyword => string.IsNullOrEmpty(uss) ? StyleKeyword.Null : uss == "auto" ? StyleKeyword.Auto : uss == "none" ? StyleKeyword.None : uss == "initial" ? StyleKeyword.Initial : StyleKeyword.Undefined;
        public float value => InlineStyle.IsKeyword(uss) ? default : InlineStyle.ParseFloat(uss);
        public override bool Equals(object o) => o is StyleFloat other && other.uss == uss;
        public override int GetHashCode() => uss?.GetHashCode() ?? 0;
        public static bool operator ==(StyleFloat a, StyleFloat b) => a.uss == b.uss;
        public static bool operator !=(StyleFloat a, StyleFloat b) => a.uss != b.uss;
        public StyleFloat(float v) { uss = v.ToString("0.####", CultureInfo.InvariantCulture); }
        public StyleFloat(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleFloat(float v) => new StyleFloat(v);
        public static implicit operator StyleFloat(StyleKeyword k) => new StyleFloat(k);
    }

    public struct StyleInt
    {
        internal string uss;
        public StyleKeyword keyword => string.IsNullOrEmpty(uss) ? StyleKeyword.Null : uss == "auto" ? StyleKeyword.Auto : uss == "none" ? StyleKeyword.None : uss == "initial" ? StyleKeyword.Initial : StyleKeyword.Undefined;
        public int value => InlineStyle.IsKeyword(uss) ? default : (int)InlineStyle.ParseFloat(uss);
        public override bool Equals(object o) => o is StyleInt other && other.uss == uss;
        public override int GetHashCode() => uss?.GetHashCode() ?? 0;
        public static bool operator ==(StyleInt a, StyleInt b) => a.uss == b.uss;
        public static bool operator !=(StyleInt a, StyleInt b) => a.uss != b.uss;
        public StyleInt(int v) { uss = v.ToString(CultureInfo.InvariantCulture); }
        public StyleInt(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleInt(int v) => new StyleInt(v);
        public static implicit operator StyleInt(StyleKeyword k) => new StyleInt(k);
    }

    public struct StyleColor
    {
        internal string uss;
        public StyleKeyword keyword => string.IsNullOrEmpty(uss) ? StyleKeyword.Null : uss == "auto" ? StyleKeyword.Auto : uss == "none" ? StyleKeyword.None : uss == "initial" ? StyleKeyword.Initial : StyleKeyword.Undefined;
        public Color value => InlineStyle.IsKeyword(uss) ? default : InlineStyle.ParseColor(uss);
        public override bool Equals(object o) => o is StyleColor other && other.uss == uss;
        public override int GetHashCode() => uss?.GetHashCode() ?? 0;
        public static bool operator ==(StyleColor a, StyleColor b) => a.uss == b.uss;
        public static bool operator !=(StyleColor a, StyleColor b) => a.uss != b.uss;
        public StyleColor(Color c)
        {
            uss = string.Format(CultureInfo.InvariantCulture, "rgba({0}, {1}, {2}, {3})",
                Mathf.RoundToInt(c.r * 255f), Mathf.RoundToInt(c.g * 255f), Mathf.RoundToInt(c.b * 255f), c.a.ToString("0.###", CultureInfo.InvariantCulture));
        }
        public StyleColor(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleColor(Color c) => new StyleColor(c);
        public static implicit operator StyleColor(StyleKeyword k) => new StyleColor(k);
    }

    public struct StyleEnum<T> where T : struct, Enum
    {
        internal string uss;
        public StyleKeyword keyword => string.IsNullOrEmpty(uss) ? StyleKeyword.Null : uss == "auto" ? StyleKeyword.Auto : uss == "none" && !Enum.IsDefined(typeof(T), "None") ? StyleKeyword.None : uss == "initial" ? StyleKeyword.Initial : StyleKeyword.Undefined;
        public T value => InlineStyle.ParseEnum<T>(uss);
        public override bool Equals(object o) => o is StyleEnum<T> other && other.uss == uss;
        public override int GetHashCode() => uss?.GetHashCode() ?? 0;
        public static bool operator ==(StyleEnum<T> a, StyleEnum<T> b) => a.uss == b.uss;
        public static bool operator !=(StyleEnum<T> a, StyleEnum<T> b) => a.uss != b.uss;
        public StyleEnum(T v) { uss = InlineStyle.Kebab(v.ToString()); }
        public StyleEnum(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleEnum<T>(T v) => new StyleEnum<T>(v);
        public static implicit operator StyleEnum<T>(StyleKeyword k) => new StyleEnum<T>(k);
    }

    // `element.style`: writes inline USS declarations on the element.
    public partial class InlineStyle
    {
        readonly VisualElement element;
        internal InlineStyle(VisualElement element) { this.element = element; }

        internal static string Keyword(StyleKeyword k)
        {
            switch (k)
            {
                case StyleKeyword.Auto: return "auto";
                case StyleKeyword.None: return "none";
                case StyleKeyword.Initial: return "initial";
                default: return "";
            }
        }

        internal static string Kebab(string pascal)
        {
            if (pascal == "NoWrap") return "nowrap";
            var sb = new StringBuilder();
            for (int i = 0; i < pascal.Length; i++)
            {
                char c = pascal[i];
                if (char.IsUpper(c)) { if (i > 0) sb.Append('-'); sb.Append(char.ToLowerInvariant(c)); }
                else sb.Append(c);
            }
            return sb.ToString();
        }

        internal static bool IsKeyword(string uss) => string.IsNullOrEmpty(uss) || uss == "auto" || uss == "none" || uss == "initial";
        internal static float ParseFloat(string uss)
        {
            if (string.IsNullOrEmpty(uss)) return 0f;
            var t = uss.EndsWith("px") ? uss.Substring(0, uss.Length - 2) : uss;
            return float.TryParse(t, NumberStyles.Float, CultureInfo.InvariantCulture, out var f) ? f : 0f;
        }
        internal static Length ParseLength(string uss)
        {
            if (string.IsNullOrEmpty(uss)) return default;
            if (uss == "auto") return Length.Auto();
            if (uss.EndsWith("%")) return Length.Percent(ParseFloat(uss.Substring(0, uss.Length - 1)));
            return new Length(ParseFloat(uss));
        }
        internal static Color ParseColor(string uss)
        {
            if (string.IsNullOrEmpty(uss)) return default;
            if (uss.StartsWith("#")) { var c = Godot.Color.FromHtml(uss); return new Color(c.R, c.G, c.B, c.A); }
            int o = uss.IndexOf('('), e = uss.LastIndexOf(')');
            if (o > 0 && e > o)
            {
                var p = uss.Substring(o + 1, e - o - 1).Split(',');
                float F(int i, float def) => i < p.Length && float.TryParse(p[i].Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out var f) ? f : def;
                return new Color(F(0, 0) / 255f, F(1, 0) / 255f, F(2, 0) / 255f, F(3, 1f));
            }
            return default;
        }
        internal static T ParseEnum<T>(string uss) where T : struct, Enum
            => !string.IsNullOrEmpty(uss) && Enum.TryParse<T>(uss.Replace("-", ""), true, out var v) ? v : default;

        // The inline declaration text of the element ("property: value; ..."); the value of one property or null.
        string Read(string property)
        {
            var c = element.control;
            if (!c.HasMeta("_uitk_inline")) return null;
            foreach (var piece in ((string)c.GetMeta("_uitk_inline")).Split(';'))
            {
                int colon = piece.IndexOf(':');
                if (colon > 0 && piece.Substring(0, colon).Trim() == property) return piece.Substring(colon + 1).Trim();
            }
            return null;
        }

        void Set(string property, string uss) { element.SetInlineStyle(property, uss); }
        internal void SetUss(string property, string uss) { element.SetInlineStyle(property, uss); }

        public StyleLength width { get => new StyleLength { uss = Read("width") }; set => Set("width", value.uss); }
        public StyleLength height { get => new StyleLength { uss = Read("height") }; set => Set("height", value.uss); }
        public StyleLength minWidth { get => new StyleLength { uss = Read("min-width") }; set => Set("min-width", value.uss); }
        public StyleLength minHeight { get => new StyleLength { uss = Read("min-height") }; set => Set("min-height", value.uss); }
        public StyleLength maxWidth { get => new StyleLength { uss = Read("max-width") }; set => Set("max-width", value.uss); }
        public StyleLength maxHeight { get => new StyleLength { uss = Read("max-height") }; set => Set("max-height", value.uss); }
        public StyleLength left { get => new StyleLength { uss = Read("left") }; set => Set("left", value.uss); }
        public StyleLength top { get => new StyleLength { uss = Read("top") }; set => Set("top", value.uss); }
        public StyleLength right { get => new StyleLength { uss = Read("right") }; set => Set("right", value.uss); }
        public StyleLength bottom { get => new StyleLength { uss = Read("bottom") }; set => Set("bottom", value.uss); }
        public StyleLength marginLeft { get => new StyleLength { uss = Read("margin-left") }; set => Set("margin-left", value.uss); }
        public StyleLength marginTop { get => new StyleLength { uss = Read("margin-top") }; set => Set("margin-top", value.uss); }
        public StyleLength marginRight { get => new StyleLength { uss = Read("margin-right") }; set => Set("margin-right", value.uss); }
        public StyleLength marginBottom { get => new StyleLength { uss = Read("margin-bottom") }; set => Set("margin-bottom", value.uss); }
        public StyleLength paddingLeft { get => new StyleLength { uss = Read("padding-left") }; set => Set("padding-left", value.uss); }
        public StyleLength paddingTop { get => new StyleLength { uss = Read("padding-top") }; set => Set("padding-top", value.uss); }
        public StyleLength paddingRight { get => new StyleLength { uss = Read("padding-right") }; set => Set("padding-right", value.uss); }
        public StyleLength paddingBottom { get => new StyleLength { uss = Read("padding-bottom") }; set => Set("padding-bottom", value.uss); }
        public StyleLength flexBasis { get => new StyleLength { uss = Read("flex-basis") }; set => Set("flex-basis", value.uss); }
        public StyleFloat flexGrow { get => new StyleFloat { uss = Read("flex-grow") }; set => Set("flex-grow", value.uss); }
        public StyleFloat flexShrink { get => new StyleFloat { uss = Read("flex-shrink") }; set => Set("flex-shrink", value.uss); }
        public StyleEnum<FlexDirection> flexDirection { get => new StyleEnum<FlexDirection> { uss = Read("flex-direction") }; set => Set("flex-direction", value.uss); }
        public StyleEnum<Wrap> flexWrap { get => new StyleEnum<Wrap> { uss = Read("flex-wrap") }; set => Set("flex-wrap", value.uss); }
        public StyleEnum<Align> alignItems { get => new StyleEnum<Align> { uss = Read("align-items") }; set => Set("align-items", value.uss); }
        public StyleEnum<Align> alignSelf { get => new StyleEnum<Align> { uss = Read("align-self") }; set => Set("align-self", value.uss); }
        public StyleEnum<Justify> justifyContent { get => new StyleEnum<Justify> { uss = Read("justify-content") }; set => Set("justify-content", value.uss); }
        public StyleEnum<Position> position { get => new StyleEnum<Position> { uss = Read("position") }; set => Set("position", value.uss); }
        public StyleEnum<DisplayStyle> display { get => new StyleEnum<DisplayStyle> { uss = Read("display") }; set => Set("display", value.uss); }
        public StyleEnum<Visibility> visibility { get => new StyleEnum<Visibility> { uss = Read("visibility") }; set => Set("visibility", value.uss); }
        public StyleEnum<WhiteSpace> whiteSpace { get => new StyleEnum<WhiteSpace> { uss = Read("white-space") }; set => Set("white-space", value.uss); }
        public StyleEnum<Overflow> overflow { get => new StyleEnum<Overflow> { uss = Read("overflow") }; set => Set("overflow", value.uss); }
        public StyleFloat opacity { get => new StyleFloat { uss = Read("opacity") }; set => Set("opacity", value.uss); }
        public StyleInt zIndex { get => new StyleInt { uss = Read("z-index") }; set => Set("z-index", value.uss); }
        public StyleColor backgroundColor { get => new StyleColor { uss = Read("background-color") }; set => Set("background-color", value.uss); }
        public StyleColor color { get => new StyleColor { uss = Read("color") }; set => Set("color", value.uss); }
        public StyleLength fontSize { get => new StyleLength { uss = Read("font-size") }; set => Set("font-size", value.uss); }
        public StyleColor borderLeftColor { get => new StyleColor { uss = Read("border-left-color") }; set => Set("border-left-color", value.uss); }
        public StyleColor borderTopColor { get => new StyleColor { uss = Read("border-top-color") }; set => Set("border-top-color", value.uss); }
        public StyleColor borderRightColor { get => new StyleColor { uss = Read("border-right-color") }; set => Set("border-right-color", value.uss); }
        public StyleColor borderBottomColor { get => new StyleColor { uss = Read("border-bottom-color") }; set => Set("border-bottom-color", value.uss); }
        public StyleFloat borderLeftWidth { get => new StyleFloat { uss = Read("border-left-width") }; set => Set("border-left-width", value.uss); }
        public StyleFloat borderTopWidth { get => new StyleFloat { uss = Read("border-top-width") }; set => Set("border-top-width", value.uss); }
        public StyleFloat borderRightWidth { get => new StyleFloat { uss = Read("border-right-width") }; set => Set("border-right-width", value.uss); }
        public StyleFloat borderBottomWidth { get => new StyleFloat { uss = Read("border-bottom-width") }; set => Set("border-bottom-width", value.uss); }
        public StyleLength borderTopLeftRadius { get => new StyleLength { uss = Read("border-top-left-radius") }; set => Set("border-top-left-radius", value.uss); }
        public StyleLength borderTopRightRadius { get => new StyleLength { uss = Read("border-top-right-radius") }; set => Set("border-top-right-radius", value.uss); }
        public StyleLength borderBottomLeftRadius { get => new StyleLength { uss = Read("border-bottom-left-radius") }; set => Set("border-bottom-left-radius", value.uss); }
        public StyleLength borderBottomRightRadius { get => new StyleLength { uss = Read("border-bottom-right-radius") }; set => Set("border-bottom-right-radius", value.uss); }

        // Anything the typed properties above do not cover (USS name and value as text).
        public void SetProperty(string ussProperty, string ussValue) { Set(ussProperty, ussValue); }
    }

    // `element.resolvedStyle`: values measured from the Godot control.
    public class ResolvedStyle
    {
        readonly VisualElement element;
        internal ResolvedStyle(VisualElement element) { this.element = element; }
        public float width => element.control.Size.X;
        public float height => element.control.Size.Y;
        public float left => element.control.Position.X;
        public float top => element.control.Position.Y;
        public float opacity => element.control.Modulate.A;
        public Color backgroundColor => new Color(0, 0, 0, 0);
        public DisplayStyle display => element.control.Visible ? DisplayStyle.Flex : DisplayStyle.None;
    }
}

namespace UnityEngine.UIElements
{
    // Panel coordinates are plain pixels with y pointing down, the same in Godot and in UI Toolkit (no axis flip as in the 3D scenes).
    static class Px
    {
        public static Vector2 ToUnity(Godot.Vector2 v) => new Vector2(v.X, v.Y);
        public static Godot.Vector2 ToGodot(Vector2 v) => new Godot.Vector2(v.x, v.y);
    }
}
