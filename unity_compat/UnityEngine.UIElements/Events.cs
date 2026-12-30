using System;

// UI Toolkit events. Only the events that scripts commonly register for are supported; they are raised from the signals
// of the Godot controls behind the elements.
namespace UnityEngine.UIElements
{
    public enum TrickleDown { NoTrickleDown, TrickleDown }
    public enum PickingMode { Position, Ignore }

    public delegate void EventCallback<TEventType>(TEventType evt);
    public delegate void EventCallback<TEventType, TCallbackArgs>(TEventType evt, TCallbackArgs userArgs);

    public abstract class EventBase
    {
        public VisualElement target { get; internal set; }
        public VisualElement currentTarget { get; internal set; }
        public bool isPropagationStopped { get; private set; }
        public bool isDefaultPrevented { get; private set; }
        public void StopPropagation() { isPropagationStopped = true; }
        public void StopImmediatePropagation() { isPropagationStopped = true; }
        public void PreventDefault() { isDefaultPrevented = true; }
    }

    public class ClickEvent : EventBase
    {
        public Vector2 position { get; internal set; }
        public Vector2 localPosition { get; internal set; }
        public int button { get; internal set; }
        public int clickCount { get; internal set; } = 1;
    }

    public class MouseDownEvent : EventBase
    {
        public Vector2 mousePosition { get; internal set; }
        public Vector2 localMousePosition { get; internal set; }
        public int button { get; internal set; }
        public int clickCount { get; internal set; }
    }
    public class MouseUpEvent : MouseDownEvent { }
    public class PointerDownEvent : MouseDownEvent { public Vector2 position => mousePosition; public Vector2 localPosition => localMousePosition; }
    public class PointerUpEvent : PointerDownEvent { }
    public class MouseEnterEvent : EventBase { }
    public class MouseLeaveEvent : EventBase { }
    public class PointerEnterEvent : EventBase { }
    public class PointerLeaveEvent : EventBase { }
    public class FocusInEvent : EventBase { }
    public class FocusOutEvent : EventBase { }
    public class GeometryChangedEvent : EventBase { }

    public class KeyDownEvent : EventBase
    {
        public KeyCode keyCode { get; internal set; }
        public char character { get; internal set; }
        public bool shiftKey { get; internal set; }
        public bool ctrlKey { get; internal set; }
        public bool altKey { get; internal set; }
    }

    // Keyboard and game pad navigation (Cancel = the ui_cancel action, Submit = ui_accept, Move = the arrow actions).
    public abstract class NavigationEventBase : EventBase { }
    public class NavigationCancelEvent : NavigationEventBase { }
    public class NavigationSubmitEvent : NavigationEventBase { }
    public enum NavigationMoveEventDirection { None, Left, Up, Right, Down, Next, Previous }
    public class NavigationMoveEvent : NavigationEventBase { public NavigationMoveEventDirection direction { get; internal set; } }

    public class ChangeEvent<T> : EventBase
    {
        public T previousValue { get; internal set; }
        public T newValue { get; internal set; }
    }

    // Used by the value controls (TextField, Toggle, Slider, ...).
    public interface INotifyValueChanged<T>
    {
        T value { get; set; }
        void SetValueWithoutNotify(T newValue);
    }

    public static class NotifyValueChangedExtensions
    {
        public static bool RegisterValueChangedCallback<T>(this INotifyValueChanged<T> control, EventCallback<ChangeEvent<T>> callback)
        {
            if (!(control is VisualElement ve)) return false;
            ve.RegisterCallback(callback);
            return true;
        }
        public static bool UnregisterValueChangedCallback<T>(this INotifyValueChanged<T> control, EventCallback<ChangeEvent<T>> callback)
        {
            if (!(control is VisualElement ve)) return false;
            ve.UnregisterCallback(callback);
            return true;
        }
    }
}
