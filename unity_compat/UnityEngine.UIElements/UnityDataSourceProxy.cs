using System;
using System.Collections;
using System.Reflection;
using System.Runtime.CompilerServices;

namespace UnityEngine.UIElements
{
    // Lets the native bindings read and write members of a plain C# object. The ui_toolkit module asks an Object for the
    // property named by the binding path; this object answers from the C# object's properties and fields by reflection.
    // A binding path like "player.items[2].name" therefore walks through C# objects, lists and arrays.
    public partial class UnityDataSourceProxy : Godot.RefCounted
    {
        static readonly ConditionalWeakTable<object, UnityDataSourceProxy> proxies = new ConditionalWeakTable<object, UnityDataSourceProxy>();
        internal object target;

        // One proxy per object, so values read twice are equal and the change check stays quiet.
        internal static UnityDataSourceProxy For(object target)
        {
            if (proxies.TryGetValue(target, out var p)) return p;
            p = new UnityDataSourceProxy { target = target };
            proxies.Add(target, p);
            return p;
        }

        internal static Godot.Variant ToVariant(object v)
        {
            switch (v)
            {
                case null: return default;
                case bool b: return Godot.Variant.From(b);
                case int i: return Godot.Variant.From((long)i);
                case long l: return Godot.Variant.From(l);
                case short s: return Godot.Variant.From((long)s);
                case byte by: return Godot.Variant.From((long)by);
                case float f: return Godot.Variant.From((double)f);
                case double d: return Godot.Variant.From(d);
                case string str: return Godot.Variant.From(str);
                case char c: return Godot.Variant.From(c.ToString());
                case Enum e: return Godot.Variant.From(System.Convert.ToInt64(e));
                case Color col: return Godot.Variant.From(new Godot.Color(col.r, col.g, col.b, col.a));
                case Vector2 v2: return Godot.Variant.From(new Godot.Vector2(v2.x, v2.y));
                case Godot.GodotObject go: return Godot.Variant.From(go);
                case IDictionary dict:
                    {
                        var d2 = new Godot.Collections.Dictionary();
                        foreach (DictionaryEntry de in dict) d2[Godot.Variant.From(de.Key.ToString())] = ToVariant(de.Value);
                        return Godot.Variant.From(d2);
                    }
                case IList list:
                    {
                        var a = new Godot.Collections.Array();
                        foreach (var item in list) a.Add(ToVariant(item));
                        return Godot.Variant.From(a);
                    }
                default: return Godot.Variant.From(For(v));
            }
        }

        static object FromVariant(Godot.Variant v, Type t)
        {
            object o = v.Obj;
            if (o == null) return t.IsValueType ? Activator.CreateInstance(t) : null;
            if (t == typeof(string)) return o.ToString();
            if (t.IsEnum) return Enum.ToObject(t, System.Convert.ToInt64(o));
            if (t == typeof(Color) && o is Godot.Color gc) return new Color(gc.R, gc.G, gc.B, gc.A);
            if (o is Godot.GodotObject) return o;
            try { return System.Convert.ChangeType(o, Nullable.GetUnderlyingType(t) ?? t, System.Globalization.CultureInfo.InvariantCulture); }
            catch (Exception) { return o; }
        }

        const BindingFlags Flags = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.FlattenHierarchy;

        public override Godot.Variant _Get(Godot.StringName property)
        {
            string name = property;
            var type = target.GetType();
            var p = type.GetProperty(name, Flags);
            if (p != null && p.CanRead && p.GetIndexParameters().Length == 0) return ToVariant(p.GetValue(target));
            var f = type.GetField(name, Flags);
            if (f != null) return ToVariant(f.GetValue(target));
            return default;
        }

        public override bool _Set(Godot.StringName property, Godot.Variant value)
        {
            string name = property;
            var type = target.GetType();
            var p = type.GetProperty(name, Flags);
            if (p != null && p.CanWrite && p.GetIndexParameters().Length == 0) { p.SetValue(target, FromVariant(value, p.PropertyType)); return true; }
            var f = type.GetField(name, Flags);
            if (f != null && !f.IsInitOnly) { f.SetValue(target, FromVariant(value, f.FieldType)); return true; }
            return false;
        }
    }
}
