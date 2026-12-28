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
        public StyleFloat(float v) { uss = v.ToString("0.####", CultureInfo.InvariantCulture); }
        public StyleFloat(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleFloat(float v) => new StyleFloat(v);
        public static implicit operator StyleFloat(StyleKeyword k) => new StyleFloat(k);
    }

    public struct StyleInt
    {
        internal string uss;
        public StyleInt(int v) { uss = v.ToString(CultureInfo.InvariantCulture); }
        public StyleInt(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleInt(int v) => new StyleInt(v);
        public static implicit operator StyleInt(StyleKeyword k) => new StyleInt(k);
    }

    public struct StyleColor
    {
        internal string uss;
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

        void Set(string property, string uss) { element.SetInlineStyle(property, uss); }
        internal void SetUss(string property, string uss) { element.SetInlineStyle(property, uss); }

        public StyleLength width { set => Set("width", value.uss); }
        public StyleLength height { set => Set("height", value.uss); }
        public StyleLength minWidth { set => Set("min-width", value.uss); }
        public StyleLength minHeight { set => Set("min-height", value.uss); }
        public StyleLength maxWidth { set => Set("max-width", value.uss); }
        public StyleLength maxHeight { set => Set("max-height", value.uss); }
        public StyleLength left { set => Set("left", value.uss); }
        public StyleLength top { set => Set("top", value.uss); }
        public StyleLength right { set => Set("right", value.uss); }
        public StyleLength bottom { set => Set("bottom", value.uss); }
        public StyleLength marginLeft { set => Set("margin-left", value.uss); }
        public StyleLength marginTop { set => Set("margin-top", value.uss); }
        public StyleLength marginRight { set => Set("margin-right", value.uss); }
        public StyleLength marginBottom { set => Set("margin-bottom", value.uss); }
        public StyleLength paddingLeft { set => Set("padding-left", value.uss); }
        public StyleLength paddingTop { set => Set("padding-top", value.uss); }
        public StyleLength paddingRight { set => Set("padding-right", value.uss); }
        public StyleLength paddingBottom { set => Set("padding-bottom", value.uss); }
        public StyleLength flexBasis { set => Set("flex-basis", value.uss); }
        public StyleFloat flexGrow { set => Set("flex-grow", value.uss); }
        public StyleFloat flexShrink { set => Set("flex-shrink", value.uss); }
        public StyleEnum<FlexDirection> flexDirection { set => Set("flex-direction", value.uss); }
        public StyleEnum<Wrap> flexWrap { set => Set("flex-wrap", value.uss); }
        public StyleEnum<Align> alignItems { set => Set("align-items", value.uss); }
        public StyleEnum<Align> alignSelf { set => Set("align-self", value.uss); }
        public StyleEnum<Justify> justifyContent { set => Set("justify-content", value.uss); }
        public StyleEnum<Position> position { set => Set("position", value.uss); }
        public StyleEnum<DisplayStyle> display { set => Set("display", value.uss); }
        public StyleEnum<Visibility> visibility { set => Set("visibility", value.uss); }
        public StyleEnum<WhiteSpace> whiteSpace { set => Set("white-space", value.uss); }
        public StyleEnum<Overflow> overflow { set => Set("overflow", value.uss); }
        public StyleFloat opacity { set => Set("opacity", value.uss); }
        public StyleInt zIndex { set => Set("z-index", value.uss); }
        public StyleColor backgroundColor { set => Set("background-color", value.uss); }
        public StyleColor color { set => Set("color", value.uss); }
        public StyleLength fontSize { set => Set("font-size", value.uss); }
        public StyleColor borderLeftColor { set => Set("border-left-color", value.uss); }
        public StyleColor borderTopColor { set => Set("border-top-color", value.uss); }
        public StyleColor borderRightColor { set => Set("border-right-color", value.uss); }
        public StyleColor borderBottomColor { set => Set("border-bottom-color", value.uss); }
        public StyleFloat borderLeftWidth { set => Set("border-left-width", value.uss); }
        public StyleFloat borderTopWidth { set => Set("border-top-width", value.uss); }
        public StyleFloat borderRightWidth { set => Set("border-right-width", value.uss); }
        public StyleFloat borderBottomWidth { set => Set("border-bottom-width", value.uss); }
        public StyleLength borderTopLeftRadius { set => Set("border-top-left-radius", value.uss); }
        public StyleLength borderTopRightRadius { set => Set("border-top-right-radius", value.uss); }
        public StyleLength borderBottomLeftRadius { set => Set("border-bottom-left-radius", value.uss); }
        public StyleLength borderBottomRightRadius { set => Set("border-bottom-right-radius", value.uss); }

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
