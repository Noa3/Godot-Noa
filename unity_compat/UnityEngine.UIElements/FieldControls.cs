using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine.UIElements
{
    // IntegerField, LongField, FloatField, DoubleField: a Godot SpinBox.
    public abstract class NumericField<T> : BaseField<T> where T : struct, IEquatable<T>
    {
        bool changeHooked;
        protected Godot.SpinBox spin => (Godot.SpinBox)control;
        protected NumericField(string type, double step) : base(MakeSpin(step), type) { }
        protected NumericField(Godot.Control c) : base(c, null) { }

        static Godot.SpinBox MakeSpin(double step) => new Godot.SpinBox { MinValue = -1e12, MaxValue = 1e12, Step = step, UpdateOnTextChanged = true };
        protected abstract T FromDouble(double d);
        protected abstract double ToDouble(T v);
        protected override T ReadControl() => FromDouble(spin.Value);
        protected override void WriteControl(T v) => spin.SetValueNoSignal(ToDouble(v));
        public bool isReadOnly { get => !spin.Editable; set => spin.Editable = !value; }
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            spin.ValueChanged += _ => UserChanged();
        }
    }

    public class IntegerField : NumericField<int>
    {
        public IntegerField() : base("IntegerField", 1) { InitLast(); }
        public IntegerField(string label) : this() { this.label = label; }
        internal IntegerField(Godot.Control c) : base(c) { InitLast(); }
        protected override int FromDouble(double d) => (int)Math.Round(d);
        protected override double ToDouble(int v) => v;
    }

    public class LongField : NumericField<long>
    {
        public LongField() : base("LongField", 1) { InitLast(); }
        public LongField(string label) : this() { this.label = label; }
        internal LongField(Godot.Control c) : base(c) { InitLast(); }
        protected override long FromDouble(double d) => (long)Math.Round(d);
        protected override double ToDouble(long v) => v;
    }

    public class FloatField : NumericField<float>
    {
        public FloatField() : base("FloatField", 0.0001) { InitLast(); }
        public FloatField(string label) : this() { this.label = label; }
        internal FloatField(Godot.Control c) : base(c) { InitLast(); }
        protected override float FromDouble(double d) => (float)d;
        protected override double ToDouble(float v) => v;
    }

    public class DoubleField : NumericField<double>
    {
        public DoubleField() : base("DoubleField", 0.0001) { InitLast(); }
        public DoubleField(string label) : this() { this.label = label; }
        internal DoubleField(Godot.Control c) : base(c) { InitLast(); }
        protected override double FromDouble(double d) => d;
        protected override double ToDouble(double v) => v;
    }

    // A dropdown over the names of an enum. From UXML the entries come from `choices`; call Init to tie it to an enum type.
    public class EnumField : BaseField<Enum>
    {
        bool changeHooked;
        Type enumType;
        Godot.OptionButton option => (Godot.OptionButton)control;
        public EnumField() : base(new Godot.OptionButton(), "EnumField") { }
        public EnumField(Enum defaultValue) : this() { Init(defaultValue); }
        public EnumField(string label, Enum defaultValue) : this(defaultValue) { this.label = label; }
        internal EnumField(Godot.Control c) : base(c, null) { InitLast(); }

        public void Init(Enum defaultValue)
        {
            enumType = defaultValue.GetType();
            option.Clear();
            foreach (var name in Enum.GetNames(enumType)) option.AddItem(name);
            WriteControl(defaultValue);
            InitLast();
        }
        public int index
        {
            get => option.Selected;
            set { if (value < 0 || value >= option.ItemCount || value == option.Selected) return; var previous = ReadControl(); option.Select(value); lastValue = ReadControl(); RaiseChange(previous, lastValue); }
        }
        public IEnumerable<string> choices => Enumerable.Range(0, option.ItemCount).Select(option.GetItemText).ToList();
        protected override Enum ReadControl() => enumType != null && option.Selected >= 0 ? (Enum)Enum.Parse(enumType, option.GetItemText(option.Selected)) : null;
        protected override void WriteControl(Enum v)
        {
            if (v == null) return;
            for (int i = 0; i < option.ItemCount; i++) if (option.GetItemText(i) == v.ToString()) { option.Select(i); return; }
        }
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            option.ItemSelected += _ => UserChanged();
        }
    }

    // Two thumbs on one track. value is (minValue, maxValue); both stay inside [lowLimit, highLimit].
    public class MinMaxSlider : BaseField<Vector2>
    {
        bool changeHooked;
        Godot.MinMaxSlider slider => (Godot.MinMaxSlider)control;
        public MinMaxSlider() : this(0f, 10f) { }
        public MinMaxSlider(float minValue, float maxValue, float minLimit = float.MinValue, float maxLimit = float.MaxValue)
            : base(new Godot.MinMaxSlider(), "MinMaxSlider")
        {
            // Unity's default limits are the whole float range, which no slider can draw; use the values as the limits then.
            slider.LowLimit = minLimit <= float.MinValue / 2 ? Math.Min(minValue, 0f) : minLimit;
            slider.HighLimit = maxLimit >= float.MaxValue / 2 ? Math.Max(maxValue, 1f) : maxLimit;
            slider.SetValueNoSignal(new Godot.Vector2(minValue, maxValue));
            InitLast();
        }
        public MinMaxSlider(string label, float minValue, float maxValue, float minLimit, float maxLimit) : this(minValue, maxValue, minLimit, maxLimit) { this.label = label; }
        internal MinMaxSlider(Godot.Control c) : base(c, null) { InitLast(); }

        public float minValue { get => slider.MinValue; set { var v = this.value; v.x = value; this.value = v; } }
        public float maxValue { get => slider.MaxValue; set { var v = this.value; v.y = value; this.value = v; } }
        public float lowLimit { get => slider.LowLimit; set => slider.LowLimit = value; }
        public float highLimit { get => slider.HighLimit; set => slider.HighLimit = value; }
        public float range => highLimit - lowLimit;
        protected override Vector2 ReadControl() => new Vector2(slider.MinValue, slider.MaxValue);
        protected override void WriteControl(Vector2 v) => slider.SetValueNoSignal(new Godot.Vector2(v.x, v.y));
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            slider.ValueChanged += _ => UserChanged();
        }
    }
}
