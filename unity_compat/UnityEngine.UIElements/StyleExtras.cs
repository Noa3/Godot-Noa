using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace UnityEngine.UIElements
{
    // Style values added with transitions, transforms, text effects and background size/position/repeat.
    // Like the other Style* structs they hold USS text and convert implicitly from the plain values.

    public enum AngleUnit { Degree, Gradian, Radian, Turn }
    public struct Angle
    {
        public float value; public AngleUnit unit;
        public Angle(float value, AngleUnit unit = AngleUnit.Degree) { this.value = value; this.unit = unit; }
        public static Angle Degrees(float v) => new Angle(v, AngleUnit.Degree);
        public static Angle Radians(float v) => new Angle(v, AngleUnit.Radian);
        public static Angle Turns(float v) => new Angle(v, AngleUnit.Turn);
        public static implicit operator Angle(float degrees) => Degrees(degrees);
        internal string ToUss() => value.ToString("0.####", CultureInfo.InvariantCulture) + (unit == AngleUnit.Degree ? "deg" : unit == AngleUnit.Radian ? "rad" : unit == AngleUnit.Turn ? "turn" : "grad");
    }

    public struct Translate { public Length x, y; public Translate(Length x, Length y) { this.x = x; this.y = y; } }
    public struct Rotate { public Angle angle; public Rotate(Angle angle) { this.angle = angle; } }
    public struct Scale { public Vector2 scale; public Scale(Vector2 scale) { this.scale = scale; } }
    public struct TransformOrigin { public Length x, y; public TransformOrigin(Length x, Length y) { this.x = x; this.y = y; } }

    public struct StyleTranslate
    {
        internal string uss;
        public StyleTranslate(Translate v) { uss = v.x.ToUss() + " " + v.y.ToUss(); }
        public StyleTranslate(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleTranslate(Translate v) => new StyleTranslate(v);
        public static implicit operator StyleTranslate(StyleKeyword k) => new StyleTranslate(k);
    }
    public struct StyleRotate
    {
        internal string uss;
        public StyleRotate(Rotate v) { uss = v.angle.ToUss(); }
        public StyleRotate(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleRotate(Rotate v) => new StyleRotate(v);
        public static implicit operator StyleRotate(StyleKeyword k) => new StyleRotate(k);
    }
    public struct StyleScale
    {
        internal string uss;
        public StyleScale(Scale v) { uss = v.scale.x.ToString("0.####", CultureInfo.InvariantCulture) + " " + v.scale.y.ToString("0.####", CultureInfo.InvariantCulture); }
        public StyleScale(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleScale(Scale v) => new StyleScale(v);
        public static implicit operator StyleScale(StyleKeyword k) => new StyleScale(k);
    }
    public struct StyleTransformOrigin
    {
        internal string uss;
        public StyleTransformOrigin(TransformOrigin v) { uss = v.x.ToUss() + " " + v.y.ToUss(); }
        public StyleTransformOrigin(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleTransformOrigin(TransformOrigin v) => new StyleTransformOrigin(v);
        public static implicit operator StyleTransformOrigin(StyleKeyword k) => new StyleTransformOrigin(k);
    }

    // transition-property / -duration / -delay / -timing-function
    public enum TimeUnit { Second, Millisecond }
    public struct TimeValue
    {
        public float value; public TimeUnit unit;
        public TimeValue(float value, TimeUnit unit = TimeUnit.Second) { this.value = value; this.unit = unit; }
        public static implicit operator TimeValue(float seconds) => new TimeValue(seconds);
        internal string ToUss() => value.ToString("0.####", CultureInfo.InvariantCulture) + (unit == TimeUnit.Second ? "s" : "ms");
    }
    public struct StylePropertyName
    {
        public string name;
        public StylePropertyName(string name) { this.name = name; }
        public static implicit operator StylePropertyName(string name) => new StylePropertyName(name);
    }
    public enum EasingMode { Ease, EaseIn, EaseOut, EaseInOut, Linear, EaseInSine, EaseOutSine, EaseInOutSine, EaseInCubic, EaseOutCubic, EaseInOutCubic, EaseInBack, EaseOutBack, EaseInOutBack, EaseInBounce, EaseOutBounce, EaseInOutBounce, EaseInElastic, EaseOutElastic, EaseInOutElastic }
    public struct EasingFunction
    {
        public EasingMode mode;
        public EasingFunction(EasingMode mode) { this.mode = mode; }
        public static implicit operator EasingFunction(EasingMode mode) => new EasingFunction(mode);
    }
    public struct StyleList<T>
    {
        internal string uss;
        public StyleList(List<T> values) { uss = values == null ? "" : string.Join(", ", values.Select(Format)); }
        public StyleList(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleList<T>(List<T> values) => new StyleList<T>(values);
        public static implicit operator StyleList<T>(StyleKeyword k) => new StyleList<T>(k);
        static string Format(T v)
        {
            if (v is TimeValue t) return t.ToUss();
            if (v is StylePropertyName p) return p.name;
            if (v is EasingFunction e) return InlineStyle.Kebab(e.mode.ToString());
            return v?.ToString() ?? "";
        }
    }

    // text-shadow, -unity-text-outline-*, text-overflow
    public struct TextShadow { public Vector2 offset; public float blurRadius; public Color color; }
    public struct StyleTextShadow
    {
        internal string uss;
        public StyleTextShadow(TextShadow v)
        {
            uss = string.Format(CultureInfo.InvariantCulture, "{0}px {1}px {2}px ", v.offset.x, v.offset.y, v.blurRadius) + new StyleColor(v.color).uss;
        }
        public StyleTextShadow(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleTextShadow(TextShadow v) => new StyleTextShadow(v);
        public static implicit operator StyleTextShadow(StyleKeyword k) => new StyleTextShadow(k);
    }
    public enum TextOverflow { Clip, Ellipsis }

    // background-size, background-position, background-repeat
    public enum BackgroundSizeType { Length, Contain, Cover }
    public struct BackgroundSize
    {
        public Length x, y; public BackgroundSizeType sizeType;
        public BackgroundSize(Length sizeX, Length sizeY) { x = sizeX; y = sizeY; sizeType = BackgroundSizeType.Length; }
        public BackgroundSize(BackgroundSizeType sizeType) { x = default; y = default; this.sizeType = sizeType; }
    }
    public struct StyleBackgroundSize
    {
        internal string uss;
        public StyleBackgroundSize(BackgroundSize v)
        {
            uss = v.sizeType == BackgroundSizeType.Contain ? "contain" : v.sizeType == BackgroundSizeType.Cover ? "cover" : v.x.ToUss() + " " + v.y.ToUss();
        }
        public StyleBackgroundSize(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleBackgroundSize(BackgroundSize v) => new StyleBackgroundSize(v);
        public static implicit operator StyleBackgroundSize(StyleKeyword k) => new StyleBackgroundSize(k);
    }

    public enum BackgroundPositionKeyword { Center, Top, Bottom, Left, Right }
    public struct BackgroundPosition
    {
        public BackgroundPositionKeyword keyword; public Length offset;
        public BackgroundPosition(BackgroundPositionKeyword keyword, Length offset = default) { this.keyword = keyword; this.offset = offset; }
        internal string ToUss()
        {
            bool zero = offset.value == 0 && !offset.isAuto;
            switch (keyword)
            {
                case BackgroundPositionKeyword.Left: case BackgroundPositionKeyword.Top: return zero ? "0%" : offset.ToUss();
                case BackgroundPositionKeyword.Right: case BackgroundPositionKeyword.Bottom:
                    if (!zero) Debug.LogWarning("background-position: an offset from the right or bottom edge is not supported; the offset is ignored.");
                    return "100%";
                default: return "50%";
            }
        }
    }
    public struct StyleBackgroundPosition
    {
        internal string uss;
        public StyleBackgroundPosition(BackgroundPosition v) { uss = v.ToUss(); }
        public StyleBackgroundPosition(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleBackgroundPosition(BackgroundPosition v) => new StyleBackgroundPosition(v);
        public static implicit operator StyleBackgroundPosition(StyleKeyword k) => new StyleBackgroundPosition(k);
    }

    public enum Repeat { NoRepeat, Repeat, Space, Round }
    public struct BackgroundRepeat
    {
        public Repeat x, y;
        public BackgroundRepeat(Repeat repeatX, Repeat repeatY) { x = repeatX; y = repeatY; }
        internal string ToUss() => (x == Repeat.NoRepeat ? "no-repeat" : "repeat") + " " + (y == Repeat.NoRepeat ? "no-repeat" : "repeat"); // Space and Round tile like Repeat
    }
    public struct StyleBackgroundRepeat
    {
        internal string uss;
        public StyleBackgroundRepeat(BackgroundRepeat v) { uss = v.ToUss(); }
        public StyleBackgroundRepeat(StyleKeyword k) { uss = InlineStyle.Keyword(k); }
        public static implicit operator StyleBackgroundRepeat(BackgroundRepeat v) => new StyleBackgroundRepeat(v);
        public static implicit operator StyleBackgroundRepeat(StyleKeyword k) => new StyleBackgroundRepeat(k);
    }

    public partial class InlineStyle
    {
        public StyleTranslate translate { set => SetUss("translate", value.uss); }
        public StyleRotate rotate { set => SetUss("rotate", value.uss); }
        public StyleScale scale { set => SetUss("scale", value.uss); }
        public StyleTransformOrigin transformOrigin { set => SetUss("transform-origin", value.uss); }
        public StyleList<StylePropertyName> transitionProperty { set => SetUss("transition-property", value.uss); }
        public StyleList<TimeValue> transitionDuration { set => SetUss("transition-duration", value.uss); }
        public StyleList<TimeValue> transitionDelay { set => SetUss("transition-delay", value.uss); }
        public StyleList<EasingFunction> transitionTimingFunction { set => SetUss("transition-timing-function", value.uss); }
        public StyleTextShadow textShadow { set => SetUss("text-shadow", value.uss); }
        public StyleFloat unityTextOutlineWidth { set => SetUss("-unity-text-outline-width", value.uss + (value.uss.Length > 0 && char.IsDigit(value.uss[value.uss.Length - 1]) ? "px" : "")); }
        public StyleColor unityTextOutlineColor { set => SetUss("-unity-text-outline-color", value.uss); }
        public StyleEnum<FontStyle> unityFontStyleAndWeight { set => SetUss("-unity-font-style", value.uss); }
        public StyleEnum<TextAnchor> unityTextAlign { set => SetUss("-unity-text-align", value.uss); }
        public StyleEnum<TextOverflow> textOverflow { set => SetUss("text-overflow", value.uss); }
        public StyleLength letterSpacing { set => SetUss("letter-spacing", value.uss); }
        public StyleLength wordSpacing { set => SetUss("word-spacing", value.uss); }
        public StyleBackgroundSize backgroundSize { set => SetUss("background-size", value.uss); }
        public StyleBackgroundPosition backgroundPositionX { set => SetUss("background-position-x", value.uss); }
        public StyleBackgroundPosition backgroundPositionY { set => SetUss("background-position-y", value.uss); }
        public StyleBackgroundRepeat backgroundRepeat { set => SetUss("background-repeat", value.uss); }
    }
}
