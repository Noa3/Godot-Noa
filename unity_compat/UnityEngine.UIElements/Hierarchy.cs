using System;
using System.Collections.Generic;
using System.Linq;

// The base types Unity code names in member signatures (Focusable, CallbackEventHandler, TextElement, IPanel, ...), the
// manipulators, Uxml factory types for custom elements and the Background types. Behaviour stays in VisualElement.
namespace UnityEngine.UIElements
{
    public interface IEventHandler
    {
        void SendEvent(EventBase e);
        void HandleEvent(EventBase e);
        bool HasTrickleDownHandlers();
        bool HasBubbleUpHandlers();
    }

    public abstract class CallbackEventHandler : IEventHandler
    {
        public abstract void RegisterCallback<T>(EventCallback<T> callback, TrickleDown useTrickleDown = TrickleDown.NoTrickleDown) where T : EventBase;
        public abstract void UnregisterCallback<T>(EventCallback<T> callback, TrickleDown useTrickleDown = TrickleDown.NoTrickleDown) where T : EventBase;
        public virtual void SendEvent(EventBase e) { }
        public virtual void HandleEvent(EventBase e) { }
        public virtual bool HasTrickleDownHandlers() => false;
        public virtual bool HasBubbleUpHandlers() => false;
    }

    public enum FocusChangeDirection { none, unspecified, next, previous, up, down, left, right }

    public class FocusController
    {
        readonly VisualElement owner;
        internal FocusController(VisualElement owner) { this.owner = owner; }
        public Focusable focusedElement
        {
            get
            {
                var c = owner?.control;
                if (c == null || !Godot.GodotObject.IsInstanceValid(c) || !c.IsInsideTree()) return null;
                var f = c.GetViewport()?.GuiGetFocusOwner();
                return f == null ? null : VisualElement.Wrap(f);
            }
        }
        public bool IsFocused(Focusable f) => focusedElement == f;
        public void IgnoreEvent(EventBase e) { }
    }

    // Unity's base of VisualElement: what can take keyboard focus.
    public abstract class Focusable : CallbackEventHandler
    {
        public abstract bool focusable { get; set; }
        public virtual int tabIndex { get; set; }
        public virtual bool delegatesFocus { get; set; }
        public virtual bool canGrabFocus => focusable;
        public virtual FocusController focusController => null;
        public virtual void Focus() { }
        public virtual void Blur() { }
    }

    public interface IPanel
    {
        VisualElement visualTree { get; }
        FocusController focusController { get; }
        VisualElement Pick(Vector2 point);
    }

    public interface IBindable { string bindingPath { get; set; } }
    public interface IPanelEvent { }
    public interface IMouseEvent { Vector2 mousePosition { get; } Vector2 localMousePosition { get; } int button { get; } }
    public interface IPointerEvent { Vector2 position { get; } Vector2 localPosition { get; } int button { get; } }
    public interface IKeyboardEvent { }
    public interface INavigationEvent { }

    public static class MouseCaptureController
    {
        static IEventHandler captured;
        public static void CaptureMouse(IEventHandler handler) { captured = handler; }
        public static void ReleaseMouse(IEventHandler handler) { if (captured == handler) captured = null; }
        public static void ReleaseMouse() { captured = null; }
        public static bool HasMouseCapture(this IEventHandler handler) => captured == handler;
        public static bool IsMouseCaptured() => captured != null;
    }

    public static class RuntimePanelUtils
    {
        public static Vector2 ScreenToPanel(IPanel panel, Vector2 screenPosition) => new Vector2(screenPosition.x, Screen.height - screenPosition.y);
        public static Vector2 PanelToScreen(IPanel panel, Vector2 panelPosition) => new Vector2(panelPosition.x, Screen.height - panelPosition.y);
        public static void ResetDynamicAtlas(IPanel panel) { }
        public static void RepaintOverlayPanels() { }
    }

    // ---- More events -------------------------------------------------------------------------------------------------

    public class KeyUpEvent : KeyDownEvent { }
    public class PointerMoveEvent : PointerDownEvent { }
    public class MouseMoveEvent : MouseDownEvent { }
    public class PointerCancelEvent : PointerDownEvent { }
    public class WheelEvent : EventBase { public Vector3 delta { get; internal set; } public Vector2 mousePosition { get; internal set; } }
    public class FocusEvent : FocusInEvent { }
    public class BlurEvent : FocusOutEvent { }
    public class AttachToPanelEvent : EventBase { }
    public class DetachFromPanelEvent : EventBase { }
    public class TransitionEndEvent : EventBase { public float elapsedTime { get; internal set; } }

    // ---- Manipulators -----------------------------------------------------------------------------------------------

    public interface IManipulator { VisualElement target { get; set; } }

    public abstract class Manipulator : IManipulator
    {
        VisualElement targetElement;
        public VisualElement target
        {
            get => targetElement;
            set { if (targetElement != null) UnregisterCallbacksFromTarget(); targetElement = value; if (targetElement != null) RegisterCallbacksOnTarget(); }
        }
        protected abstract void RegisterCallbacksOnTarget();
        protected abstract void UnregisterCallbacksFromTarget();
    }

    public abstract class PointerManipulator : Manipulator { }

    public class Clickable : PointerManipulator
    {
        public event Action clicked;
        public event Action<EventBase> clickedWithEventInfo;
        public Clickable(Action handler) { clicked += handler; }
        public Clickable(Action<EventBase> handler) { clickedWithEventInfo += handler; }
        public Clickable(Action handler, long delay, long interval) : this(handler) { }
        void OnClick(ClickEvent e) { clicked?.Invoke(); clickedWithEventInfo?.Invoke(e); }
        protected override void RegisterCallbacksOnTarget() { target.RegisterCallback<ClickEvent>(OnClick); }
        protected override void UnregisterCallbacksFromTarget() { target.UnregisterCallback<ClickEvent>(OnClick); }
    }

    public class ContextualMenuManipulator : PointerManipulator
    {
        readonly Action<EventBase> populate;
        public ContextualMenuManipulator(Action<EventBase> menuBuilder) { populate = menuBuilder; }
        protected override void RegisterCallbacksOnTarget() { }
        protected override void UnregisterCallbacksFromTarget() { }
    }

    // ---- Elements -------------------------------------------------------------------------------------------------------

    // Base of Label and Button.
    public class TextElement : VisualElement
    {
        public TextElement() : base(new Godot.Label { MouseFilter = Godot.Control.MouseFilterEnum.Ignore }, "TextElement") { }
        internal TextElement(Godot.Control c, string type) : base(c, type) { }
        public virtual string text
        {
            get => control is Godot.Label l ? l.Text : control is Godot.Button b ? b.Text : "";
            set { if (control is Godot.Label l) l.Text = value ?? ""; else if (control is Godot.Button b) b.Text = value ?? ""; control.UpdateMinimumSize(); }
        }
        public bool displayTooltipWhenElided { get; set; } = true;
        public bool isElided => false;
        public bool enableRichText { get; set; } = true;
        public bool parseEscapeSequences { get; set; }
    }

    public class Box : VisualElement
    {
        public static readonly string ussClassName = "unity-box";
        public Box() : base(new Godot.VisualElement(), "Box") { AddToClassList(ussClassName); }
    }

    public class GroupBox : VisualElement
    {
        readonly Label label = new Label();
        public GroupBox() : base(new Godot.VisualElement(), "GroupBox") { }
        public GroupBox(string text) : this() { this.text = text; }
        public string text
        {
            get => label.text;
            set { label.text = value; if (label.parent == null) Insert(0, label); }
        }
    }

    public enum HelpBoxMessageType { None, Info, Warning, Error }

    public class HelpBox : VisualElement
    {
        readonly Label label = new Label();
        public HelpBox() : base(new Godot.VisualElement(), "HelpBox") { Add(label); }
        public HelpBox(string text, HelpBoxMessageType messageType) : this() { this.text = text; this.messageType = messageType; }
        public string text { get => label.text; set => label.text = value; }
        public HelpBoxMessageType messageType { get; set; }
    }

    public class RepeatButton : Button
    {
        public RepeatButton() { }
        public RepeatButton(Action clickEvent, long delay, long interval) : base(clickEvent) { }
        public void SetAction(Action clickEvent, long delay, long interval) { clicked += clickEvent; }
    }

    public class Foldout : VisualElement, INotifyValueChanged<bool>
    {
        readonly Toggle toggle = new Toggle();
        readonly VisualElement content = new VisualElement();
        bool open = true;
        public Foldout() : base(new Godot.VisualElement(), "Foldout") { base.Add(toggle); base.Add(content); toggle.RegisterValueChangedCallback(e => Apply(e.newValue)); toggle.SetValueWithoutNotify(true); }
        public string text { get => toggle.label; set => toggle.label = value; }
        public bool value { get => open; set { if (open == value) return; var old = open; Apply(value); toggle.SetValueWithoutNotify(value); } }
        public void SetValueWithoutNotify(bool newValue) { Apply(newValue); toggle.SetValueWithoutNotify(newValue); }
        void Apply(bool v) { open = v; content.style.display = v ? DisplayStyle.Flex : DisplayStyle.None; }
        public override VisualElement contentContainer => content;
    }

    // ---- Uxml factory types of custom elements ---------------------------------------------------------------------------

    public interface IUxmlAttributes { bool TryGetAttributeValue(string attributeName, out string value); }
    public struct CreationContext { public VisualTreeAsset visualTreeAsset; }
    public enum UxmlAttributeDescriptionUse { Optional, Required, Prohibited }

    public abstract class UxmlAttributeDescription
    {
        public string name { get; set; }
        public UxmlAttributeDescriptionUse use { get; set; }
        public string[] obsoleteNames { get; set; }
    }

    public abstract class TypedUxmlAttributeDescription<T> : UxmlAttributeDescription
    {
        public T defaultValue { get; set; }
        public virtual T GetValueFromBag(IUxmlAttributes bag, CreationContext cc) => defaultValue;
    }

    public class UxmlStringAttributeDescription : TypedUxmlAttributeDescription<string>
    {
        public override string GetValueFromBag(IUxmlAttributes bag, CreationContext cc) => bag != null && bag.TryGetAttributeValue(name, out var v) ? v : defaultValue;
    }
    public class UxmlIntAttributeDescription : TypedUxmlAttributeDescription<int>
    {
        public override int GetValueFromBag(IUxmlAttributes bag, CreationContext cc) => bag != null && bag.TryGetAttributeValue(name, out var v) && int.TryParse(v, out var i) ? i : defaultValue;
    }
    public class UxmlFloatAttributeDescription : TypedUxmlAttributeDescription<float>
    {
        public override float GetValueFromBag(IUxmlAttributes bag, CreationContext cc) => bag != null && bag.TryGetAttributeValue(name, out var v) && float.TryParse(v, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var f) ? f : defaultValue;
    }
    public class UxmlBoolAttributeDescription : TypedUxmlAttributeDescription<bool>
    {
        public override bool GetValueFromBag(IUxmlAttributes bag, CreationContext cc) => bag != null && bag.TryGetAttributeValue(name, out var v) && bool.TryParse(v, out var b) ? b : defaultValue;
    }
    public class UxmlColorAttributeDescription : TypedUxmlAttributeDescription<Color> { }
    public class UxmlEnumAttributeDescription<T> : TypedUxmlAttributeDescription<T> where T : struct, Enum
    {
        public override T GetValueFromBag(IUxmlAttributes bag, CreationContext cc) => bag != null && bag.TryGetAttributeValue(name, out var v) && Enum.TryParse<T>(v, true, out var e) ? e : defaultValue;
    }

    public struct UxmlChildElementDescription { public Type elementType; public UxmlChildElementDescription(Type t) { elementType = t; } }

    public class UxmlTraits
    {
        public virtual IEnumerable<UxmlAttributeDescription> uxmlAttributesDescription => Enumerable.Empty<UxmlAttributeDescription>();
        public virtual IEnumerable<UxmlChildElementDescription> uxmlChildElementsDescription => Enumerable.Empty<UxmlChildElementDescription>();
        public bool canHaveAnyAttribute { get; protected set; } = true;
        public virtual void Init(VisualElement ve, IUxmlAttributes bag, CreationContext cc) { }
    }

    public interface IUxmlFactory { string uxmlName { get; } string uxmlNamespace { get; } string uxmlQualifiedName { get; } }

    public class UxmlFactory<TCreatedType, TTraits> : IUxmlFactory where TCreatedType : VisualElement, new() where TTraits : UxmlTraits, new()
    {
        public virtual string uxmlName => typeof(TCreatedType).Name;
        public virtual string uxmlNamespace => typeof(TCreatedType).Namespace ?? "";
        public virtual string uxmlQualifiedName => uxmlNamespace + "." + uxmlName;
        public virtual VisualElement Create(IUxmlAttributes bag, CreationContext cc) { var e = new TCreatedType(); new TTraits().Init(e, bag, cc); return e; }
    }

    public class UxmlFactory<TCreatedType> : UxmlFactory<TCreatedType, UxmlTraits> where TCreatedType : VisualElement, new() { }

    // ---- Custom style properties -----------------------------------------------------------------------------------------

    public interface ICustomStyle { bool TryGetValue(CustomStyleProperty<float> property, out float value); bool TryGetValue(CustomStyleProperty<int> property, out int value); bool TryGetValue(CustomStyleProperty<bool> property, out bool value); bool TryGetValue(CustomStyleProperty<Color> property, out Color value); bool TryGetValue(CustomStyleProperty<string> property, out string value); }

    public struct CustomStyleProperty<T>
    {
        public string name { get; }
        public CustomStyleProperty(string propertyName) { name = propertyName; }
    }

    // ---- Backgrounds -----------------------------------------------------------------------------------------------------

    public struct Background : IEquatable<Background>
    {
        public Texture2D texture { get; set; }
        public Sprite sprite { get; set; }
        public RenderTexture renderTexture { get; set; }
        public static Background FromTexture2D(Texture2D t) => new Background { texture = t };
        public static Background FromSprite(Sprite s) => new Background { sprite = s };
        public static Background FromRenderTexture(RenderTexture r) => new Background { renderTexture = r };
        public bool Equals(Background other) => texture == other.texture && sprite == other.sprite && renderTexture == other.renderTexture;
        public override bool Equals(object obj) => obj is Background b && Equals(b);
        public override int GetHashCode() => (texture?.GetHashCode() ?? 0) ^ (sprite?.GetHashCode() ?? 0);
        public static implicit operator Background(Texture2D t) => FromTexture2D(t);
        internal string Path => texture?.native?.ResourcePath ?? sprite?.native?.ResourcePath ?? "";
    }

    public struct StyleBackground
    {
        public Background value { get; set; }
        public StyleKeyword keyword { get; set; }
        public StyleBackground(Background v) { value = v; keyword = StyleKeyword.Undefined; }
        public StyleBackground(Texture2D v) : this(Background.FromTexture2D(v)) { }
        public StyleBackground(Sprite v) : this(Background.FromSprite(v)) { }
        public StyleBackground(StyleKeyword k) { value = default; keyword = k; }
        public static implicit operator StyleBackground(Background v) => new StyleBackground(v);
        public static implicit operator StyleBackground(Texture2D v) => new StyleBackground(v);
        public static implicit operator StyleBackground(Sprite v) => new StyleBackground(v);
        public static implicit operator StyleBackground(StyleKeyword k) => new StyleBackground(k);
        internal string uss => keyword != StyleKeyword.Undefined ? InlineStyle.Keyword(keyword) : (value.Path.Length == 0 ? "none" : "url(\"" + value.Path + "\")");
    }

    public partial class InlineStyle
    {
        StyleBackground backgroundImageValue;
        public StyleBackground backgroundImage { get => backgroundImageValue; set { backgroundImageValue = value; SetUss("background-image", value.uss); } }
        public StyleColor unityBackgroundImageTintColor { set => SetUss("-unity-background-image-tint-color", value.uss); }
    }
}
