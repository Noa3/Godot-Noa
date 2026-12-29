using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UIElements;

public class MyElement : VisualElement
{
    public new class UxmlFactory : UxmlFactory<MyElement, UxmlTraits> { }
    public new class UxmlTraits : VisualElement.UxmlTraits
    {
        UxmlStringAttributeDescription m_Title = new UxmlStringAttributeDescription { name = "title", defaultValue = "x" };
        UxmlIntAttributeDescription m_N = new UxmlIntAttributeDescription { name = "n", defaultValue = 1 };
        public override IEnumerable<UxmlChildElementDescription> uxmlChildElementsDescription { get { yield break; } }
        public override void Init(VisualElement ve, IUxmlAttributes bag, CreationContext cc) { base.Init(ve, bag, cc); ((MyElement)ve).title = m_Title.GetValueFromBag(bag, cc); }
    }
    public string title;
}

public class Probe
{
    Focusable f; IPanel panel; TextElement te; Label label; Button button; VisualElement ve; FocusController fc;
    Focusable Pick(Focusable x, Focusable y) => x ?? y;
    void Never()
    {
        f = ve; f.Focus(); f.Blur(); var a = f.focusable; f.focusable = true; f.tabIndex = 1; var c = f.canGrabFocus; fc = f.focusController; var fe = fc?.focusedElement; var b = fc.IsFocused(f);
        f.RegisterCallback<FocusEvent>(e => { }); f.RegisterCallback<BlurEvent>(e => { }); ve.RegisterCallback<AttachToPanelEvent>(e => { }); ve.RegisterCallback<WheelEvent>(e => { });
        ve.RegisterCallback<KeyUpEvent>(e => { var k = e.keyCode; }); ve.RegisterCallback<PointerMoveEvent>(e => { });
        panel = ve.panel; var tree = panel.visualTree;
        te = label; te = button; te.text = "x"; label.text = "y";
        ve.AddManipulator(new Clickable(() => { })); button.AddManipulator(new Clickable(e => { }));
        ve.style.backgroundImage = new StyleBackground(Texture2D.whiteTexture); ve.style.backgroundImage = Background.FromTexture2D(Texture2D.whiteTexture); ve.style.backgroundImage = StyleKeyword.None;
        ve.style.unityBackgroundImageTintColor = Color.white;
        var box = new Box(); var gb = new GroupBox("g"); var hb = new HelpBox("t", HelpBoxMessageType.Info); var fo = new Foldout { text = "f" }; fo.value = false; var rb = new RepeatButton(() => { }, 100, 50);
        IEventHandler h = ve; MouseCaptureController.CaptureMouse(h); MouseCaptureController.ReleaseMouse(h); var cap = h.HasMouseCapture();
        var p = RuntimePanelUtils.ScreenToPanel(panel, Vector2.zero);
        EventModifiers mods = EventModifiers.Shift | EventModifiers.Control; ScaleMode sm = ScaleMode.ScaleToFit;
        var prop = new CustomStyleProperty<float>("--x");
        // Inline style values can be read back.
        bool hidden = ve.style.display == DisplayStyle.None || ve.style.display.value == DisplayStyle.None; var kw = ve.style.display.keyword;
        float op = ve.style.opacity.value; var wv = ve.style.width.value.value; Color bg = ve.style.backgroundColor.value; int zi = ve.style.zIndex.value;
        if (ve.style.width != StyleKeyword.Auto) { }
    }
}
